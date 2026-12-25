/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KisStudioPerf.h"

#include "KisStudioThermal.h"
#include "KisStudioTuning.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>
#include <vector>

#include <time.h>

#include <QStringList>

#ifdef Q_OS_ANDROID
#include <android/log.h>
#include <dlfcn.h>
#include <unistd.h>
#endif

namespace
{

constexpr qint64 NS_PER_MS = 1000000;
constexpr qint64 FRAME_TARGET_NS = 1000000000 / 120;
// A pen pause longer than this counts as a new burst of work.
constexpr qint64 PEN_IDLE_NS = 100 * NS_PER_MS;

/// Same clock as Android's pen event times (SystemClock.uptimeMillis).
qint64 nowNs()
{
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return qint64(ts.tv_sec) * 1000000000 + ts.tv_nsec;
}

/// Milliseconds in quarter-millisecond buckets, up to 250 ms.
class Histogram
{
public:
    void add(qint64 ns)
    {
        const qint64 bucket = std::clamp<qint64>(ns * 4 / NS_PER_MS, 0, qint64(m_buckets.size()) - 1);
        m_buckets[size_t(bucket)]++;
        m_count++;
        m_max = std::max(m_max, ns);
    }

    void clear() { *this = Histogram(); }

    quint32 count() const { return m_count; }

    /// Upper edge of the bucket that holds the given share of samples, in ms.
    qreal percentile(qreal share) const
    {
        const quint32 rank = std::max<quint32>(1, quint32(share * m_count + 0.5));
        quint32 seen = 0;
        for (size_t i = 0; i < m_buckets.size(); i++) {
            seen += m_buckets[i];
            if (seen >= rank) return std::min(qreal(i + 1) / 4, qreal(m_max) / NS_PER_MS);
        }
        return qreal(m_max) / NS_PER_MS;
    }

    QString line(const QString &name) const
    {
        if (!m_count) return QStringLiteral("%1: no samples").arg(name);
        return QStringLiteral("%1: median %2 ms, 95% %3 ms, 99% %4 ms, max %5 ms (%6 samples)")
            .arg(name)
            .arg(percentile(0.5), 0, 'f', 2)
            .arg(percentile(0.95), 0, 'f', 2)
            .arg(percentile(0.99), 0, 'f', 2)
            .arg(qreal(m_max) / NS_PER_MS, 0, 'f', 2)
            .arg(m_count);
    }

private:
    std::array<quint32, 1000> m_buckets{};
    quint32 m_count = 0;
    qint64 m_max = 0;
};

// ---------------------------------------------------------------------------
// Worker threads: who they are and how long each was busy since the last frame

constexpr int MAX_WORKERS = 64;

struct Workers {
    std::mutex mutex;                    // guards tids
    std::array<int, MAX_WORKERS> tids{}; // 0 = free slot
    std::atomic<bool> changed{false};
    std::array<std::atomic<qint64>, MAX_WORKERS> busyNs{};
};

// Never destroyed: pool threads may end after static destructors have run.
Workers &workers()
{
    static Workers *instance = new Workers;
    return *instance;
}

int currentTid()
{
#ifdef Q_OS_ANDROID
    return gettid();
#else
    static std::atomic<int> next{1};
    thread_local const int tid = next++;
    return tid;
#endif
}

/// One per worker thread; frees its slot when the thread ends.
struct WorkerSlot {
    int index = -1;

    WorkerSlot()
    {
        Workers &w = workers();
        std::lock_guard<std::mutex> lock(w.mutex);
        for (int i = 0; i < MAX_WORKERS; i++) {
            if (!w.tids[i]) {
                w.tids[i] = currentTid();
                w.busyNs[i] = 0;
                index = i;
                w.changed = true;
                break;
            }
        }
    }

    ~WorkerSlot()
    {
        if (index < 0) return;
        Workers &w = workers();
        std::lock_guard<std::mutex> lock(w.mutex);
        w.tids[index] = 0;
        w.changed = true;
    }
};

// ---------------------------------------------------------------------------
// Android performance hints, loaded at run time: Krita's minimum is Android 7,
// the API starts at Android 13 and the workload calls at Android 16.

#ifdef Q_OS_ANDROID

struct APerformanceHintManager;
struct APerformanceHintSession;

struct HintApi {
    APerformanceHintManager *manager = nullptr;
    APerformanceHintSession *(*createSession)(APerformanceHintManager *, const int32_t *, size_t, int64_t) = nullptr;
    int (*reportActual)(APerformanceHintSession *, int64_t) = nullptr;
    void (*closeSession)(APerformanceHintSession *) = nullptr;
    // may be missing
    int (*setThreads)(APerformanceHintSession *, const pid_t *, size_t) = nullptr;
    int (*notifyReset)(APerformanceHintSession *, bool, bool, const char *) = nullptr;

    bool valid() const { return manager; }

    static const HintApi &instance()
    {
        static const HintApi api = load();
        return api;
    }

private:
    static HintApi load()
    {
        HintApi api;
        void *lib = dlopen("libandroid.so", RTLD_NOW);
        if (!lib) return api;

        auto resolve = [lib](auto &function, const char *name) {
            function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(dlsym(lib, name));
        };

        APerformanceHintManager *(*getManager)() = nullptr;
        resolve(getManager, "APerformanceHint_getManager");
        resolve(api.createSession, "APerformanceHint_createSession");
        resolve(api.reportActual, "APerformanceHint_reportActualWorkDuration");
        resolve(api.closeSession, "APerformanceHint_closeSession");
        resolve(api.setThreads, "APerformanceHint_setThreads");
        resolve(api.notifyReset, "APerformanceHint_notifyWorkloadReset");

        if (getManager && api.createSession && api.reportActual && api.closeSession) {
            api.manager = getManager();
        }
        __android_log_print(ANDROID_LOG_INFO, "krita.studio", "performance hints: manager %s, setThreads %s, workload calls %s",
                            api.manager ? "yes" : "no", api.setThreads ? "yes" : "no", api.notifyReset ? "yes" : "no");
        return api;
    }
};

class HintSession
{
public:
    explicit HintSession(const char *name) : m_name(name) {}

    void setThreads(const std::vector<int32_t> &tids)
    {
        const HintApi &api = HintApi::instance();
        if (m_session && !tids.empty() && api.setThreads
            && api.setThreads(m_session, tids.data(), tids.size()) == 0) {
            return;
        }
        close();
        if (!tids.empty()) {
            m_session = api.createSession(api.manager, tids.data(), tids.size(), FRAME_TARGET_NS);
            if (!m_session && !m_warned) {
                m_warned = true;
                __android_log_print(ANDROID_LOG_WARN, "krita.studio", "no performance hint session for %s", m_name);
            }
        }
    }

    void report(qint64 ns)
    {
        if (m_session && ns > 0) HintApi::instance().reportActual(m_session, ns);
    }

    void workloadStarts()
    {
        const HintApi &api = HintApi::instance();
        if (m_session && api.notifyReset) api.notifyReset(m_session, true, true, m_name);
    }

    void close()
    {
        if (m_session) HintApi::instance().closeSession(m_session);
        m_session = nullptr;
    }

    bool isOpen() const { return m_session; }

private:
    const char *m_name;
    APerformanceHintSession *m_session = nullptr;
    bool m_warned = false;
};

#endif // Q_OS_ANDROID

// ---------------------------------------------------------------------------
// Everything below is used from the GUI thread only.

struct GuiState {
    Histogram paint;        // time to draw one canvas frame
    Histogram interval;     // time between frames while drawing
    Histogram queue;        // pen reading -> Krita receives it
    Histogram penToFrame;   // oldest unshown pen reading -> frame handed over
    Histogram strokeWork;   // busiest worker thread between two frames
    quint32 longFrames = 0; // intervals over 1.5 x 8.3 ms

    qint64 lastFrameEnd = 0;
    qint64 oldestUnshownPen = 0;
    qint64 lastPenEvent = 0;
    bool drawing = false;

#ifdef Q_OS_ANDROID
    HintSession renderHints{"canvas"};
    HintSession strokeHints{"strokes"};
#endif
};

GuiState &gui()
{
    static GuiState *instance = new GuiState;
    return *instance;
}

/// Takes and clears the workers' busy times; returns the largest.
qint64 takeBusiestWorker()
{
    qint64 busiest = 0;
    for (std::atomic<qint64> &busy : workers().busyNs) {
        if (busy.load(std::memory_order_relaxed)) {
            busiest = std::max(busiest, busy.exchange(0, std::memory_order_relaxed));
        }
    }
    return busiest;
}

void updateHints(qint64 paintNs, qint64 strokeNs)
{
#ifdef Q_OS_ANDROID
    GuiState &g = gui();

    if (!KisStudioTuning::isEnabled(KisStudioTuning::PerformanceHints)) {
        g.renderHints.close();
        if (g.strokeHints.isOpen()) {
            g.strokeHints.close();
            workers().changed = true; // reopen when switched on again
        }
        return;
    }
    if (!HintApi::instance().valid()) return;

    static bool renderTried = false;
    if (!g.renderHints.isOpen() && !renderTried) {
        g.renderHints.setThreads({int32_t(gettid())});
        renderTried = !g.renderHints.isOpen();
    }
    g.renderHints.report(paintNs);

    if (workers().changed.exchange(false)) {
        // Threads can only leave under the lock, so none of these is gone yet.
        std::lock_guard<std::mutex> lock(workers().mutex);
        std::vector<int32_t> tids;
        std::copy_if(workers().tids.begin(), workers().tids.end(), std::back_inserter(tids),
                     [](int tid) { return tid != 0; });
        g.strokeHints.setThreads(tids);
    }
    g.strokeHints.report(strokeNs);
#else
    Q_UNUSED(paintNs);
    Q_UNUSED(strokeNs);
#endif
}

} // namespace

namespace KisStudioPerf
{

FrameTimer::FrameTimer()
    : m_start(nowNs())
{
}

FrameTimer::~FrameTimer()
{
    const qint64 end = nowNs();
    const qint64 strokeNs = takeBusiestWorker();
    GuiState &g = gui();

    g.paint.add(end - m_start);
    if (strokeNs) {
        g.strokeWork.add(strokeNs);
    }

    if (g.drawing) {
        if (g.lastFrameEnd) {
            const qint64 interval = end - g.lastFrameEnd;
            g.interval.add(interval);
            if (interval > FRAME_TARGET_NS * 3 / 2) g.longFrames++;
        }
        g.lastFrameEnd = end;
    }
    if (g.oldestUnshownPen) {
        g.penToFrame.add(end - g.oldestUnshownPen);
        g.oldestUnshownPen = 0;
    }

    updateHints(end - m_start, strokeNs);
}

JobTimer::JobTimer()
    : m_start(nowNs())
{
}

JobTimer::~JobTimer()
{
    thread_local WorkerSlot slot;
    if (slot.index >= 0) {
        workers().busyNs[slot.index].fetch_add(nowNs() - m_start, std::memory_order_relaxed);
    }
}

void penEvent(quint64 timestampMs, bool drawing)
{
    GuiState &g = gui();
    const qint64 now = nowNs();
    const qint64 eventNs = qint64(timestampMs) * NS_PER_MS;

#ifdef Q_OS_ANDROID
    // The pen reaches the screen's hover range before it touches, which gives
    // the processor time to speed up before the stroke.
    if (now - g.lastPenEvent > PEN_IDLE_NS && KisStudioTuning::isEnabled(KisStudioTuning::PerformanceHints)) {
        g.renderHints.workloadStarts();
        g.strokeHints.workloadStarts();
    }
#endif
    g.lastPenEvent = now;

    if (drawing && !g.drawing) {
        g.lastFrameEnd = 0; // don't count the pause between strokes
    }
    g.drawing = drawing;

    // Ignore timestamps from another clock (other platforms, synthetic events).
    if (drawing && eventNs <= now && now - eventNs < 1000 * NS_PER_MS) {
        g.queue.add(now - eventNs);
        if (!g.oldestUnshownPen) g.oldestUnshownPen = eventNs;
    }
}

void penReleased()
{
    gui().drawing = false;
    gui().oldestUnshownPen = 0;
}

QString report()
{
    const GuiState &g = gui();
    QStringList lines;
    lines << g.penToFrame.line(QStringLiteral("Pen to next frame"));
    lines << g.queue.line(QStringLiteral("Pen waiting for Krita"));
    lines << g.interval.line(QStringLiteral("Between frames while drawing"));
    lines << QStringLiteral("Late frames while drawing: %1 of %2").arg(g.longFrames).arg(g.interval.count());
    lines << g.paint.line(QStringLiteral("Drawing one frame"));
    lines << g.strokeWork.line(QStringLiteral("Stroke calculation per frame"));
#ifdef Q_OS_ANDROID
    lines << QStringLiteral("Performance hints: %1")
                 .arg(!HintApi::instance().valid() ? QStringLiteral("not offered by this tablet")
                          : g.renderHints.isOpen() ? QStringLiteral("active") : QStringLiteral("not active"));
#endif
    lines << KisStudioThermal::report();
    QStringList on;
    Q_FOREACH (const KisStudioTuning::SwitchInfo &info, KisStudioTuning::switches()) {
        if (KisStudioTuning::isEnabled(info.id)) on << info.configName;
    }
    lines << QStringLiteral("Switches on: %1").arg(on.isEmpty() ? QStringLiteral("none") : on.join(QStringLiteral(", ")));
    return lines.join(QLatin1Char('\n'));
}

void resetReport()
{
    GuiState &g = gui();
    g.paint.clear();
    g.interval.clear();
    g.queue.clear();
    g.penToFrame.clear();
    g.strokeWork.clear();
    g.longFrames = 0;
    g.lastFrameEnd = 0;
}

} // namespace KisStudioPerf

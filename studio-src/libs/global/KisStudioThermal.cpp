/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KisStudioThermal.h"

#include "KisStudioTuning.h"

#include <atomic>
#include <cmath>
#include <limits>

#include <QCoreApplication>
#include <QTimer>

#ifdef Q_OS_ANDROID
#include <android/log.h>
#include <dlfcn.h>
#endif

namespace
{

using namespace KisStudioThermal;

// Android answers "unknown" when asked more often than every 10 seconds.
constexpr int POLL_SECONDS = 15;

// From Android's guidance: 0.85 may mean light, 0.95 moderate throttling.
constexpr float WARM_AT = 0.85f;
constexpr float HOT_AT = 0.95f;
// A level ends this far below where it began, so it doesn't flicker.
constexpr float HYSTERESIS = 0.05f;

constexpr float UNKNOWN = std::numeric_limits<float>::quiet_NaN();

std::atomic<int> s_level{Normal};

// GUI thread only
struct Readings {
    int status = -1;
    float headroom = UNKNOWN;
    float highest = UNKNOWN;
    bool headroomWorks = true;
    QTimer *timer = nullptr;
};

Readings &readings()
{
    static Readings *instance = new Readings;
    return *instance;
}

#ifdef Q_OS_ANDROID

/// Loaded at run time: Krita's minimum is Android 7, these need 11 and 12.
struct ThermalApi {
    void *manager = nullptr;
    int (*status)(void *) = nullptr;
    float (*headroom)(void *, int) = nullptr;

    static const ThermalApi &instance()
    {
        static const ThermalApi api = load();
        return api;
    }

private:
    static ThermalApi load()
    {
        ThermalApi api;
        void *lib = dlopen("libandroid.so", RTLD_NOW);
        if (!lib) return api;
        const auto acquire = reinterpret_cast<void *(*)()>(dlsym(lib, "AThermal_acquireManager"));
        api.status = reinterpret_cast<int (*)(void *)>(dlsym(lib, "AThermal_getCurrentThermalStatus"));
        api.headroom = reinterpret_cast<float (*)(void *, int)>(dlsym(lib, "AThermal_getThermalHeadroom"));
        if (acquire && api.status) api.manager = acquire();
        return api;
    }
};

void poll()
{
    const ThermalApi &api = ThermalApi::instance();
    Readings &r = readings();

    r.status = api.status(api.manager);

    if (r.headroomWorks && api.headroom) {
        const bool first = std::isnan(r.highest);
        const float headroom = api.headroom(api.manager, POLL_SECONDS);
        if (headroom > 0) {
            r.headroom = headroom;
        } else if (first) {
            // Android: 0 or "unknown" at the first call means not supported.
            r.headroomWorks = false;
        } // else keep the last value
        r.highest = std::fmax(r.highest, r.headroom);
    }

    const Level before = level();
    const Level now = nextLevel(before, r.status, r.headroom);
    if (now != before) {
        s_level.store(now, std::memory_order_relaxed);
        __android_log_print(ANDROID_LOG_INFO, "krita.studio", "heat: level %d -> %d (status %d, headroom %.2f)",
                            int(before), int(now), r.status, double(r.headroom));
    }
}

#endif // Q_OS_ANDROID

} // namespace

namespace KisStudioThermal
{

Level level()
{
    return Level(s_level.load(std::memory_order_relaxed));
}

int previewDelayMs()
{
    switch (level()) {
    case Warm:
        return 2000;
    case Hot:
        return 10000;
    case Normal:
        break;
    }
    return 0;
}

Level nextLevel(Level current, int status, float headroom)
{
    const float warmAt = current >= Warm ? WARM_AT - HYSTERESIS : WARM_AT;
    const float hotAt = current >= Hot ? HOT_AT - HYSTERESIS : HOT_AT;

    // Comparisons with NaN are false, which leaves the status to decide.
    if (status >= 2 || headroom >= hotAt) return Hot;
    if (status >= 1 || headroom >= warmAt) return Warm;
    return Normal;
}

void applySwitches()
{
#ifdef Q_OS_ANDROID
    Readings &r = readings();
    if (!KisStudioTuning::isEnabled(KisStudioTuning::SaveHeat) || !ThermalApi::instance().manager) {
        delete r.timer;
        r.timer = nullptr;
        s_level.store(Normal, std::memory_order_relaxed);
        return;
    }
    if (!r.timer) {
        r.timer = new QTimer(qApp);
        r.timer->setInterval(POLL_SECONDS * 1000);
        QObject::connect(r.timer, &QTimer::timeout, r.timer, &poll);
        r.timer->start();
    }
#endif
}

QString report()
{
    const Readings &r = readings();
    if (!r.timer) return QStringLiteral("Heat: not watched");
    if (r.status < 0) return QStringLiteral("Heat: no reading yet");

    static const char *const names[] = {"normal", "warm", "hot"};
    const QString headroom = std::isnan(r.highest)
        ? QStringLiteral("no forecast from this tablet")
        : QStringLiteral("%1 now, highest %2, slowdown at 1.00")
              .arg(double(r.headroom), 0, 'f', 2)
              .arg(double(r.highest), 0, 'f', 2);
    return QStringLiteral("Heat: %1 (%2; Android status %3)")
        .arg(QLatin1String(names[level()]), headroom)
        .arg(r.status);
}

void resetReport()
{
    // Not to "unknown": that marks the first call ever.
    readings().highest = readings().headroom;
}

} // namespace KisStudioThermal

/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KisStudioPen.h"

#include "KisStudioTuning.h"

#include <atomic>

#include <kis_debug.h>

#ifdef Q_OS_ANDROID
#include <QAndroidJniEnvironment>
#include <QAndroidJniObject>
#include <KisAndroidUtils.h>
#endif

namespace
{

struct Offset {
    float x;
    float y;
};

// Written on Android's UI thread, read on Qt's.
std::atomic<Offset> s_predicted{Offset{0, 0}};

#ifdef Q_OS_ANDROID

constexpr const char *BRIDGE = "org/krita/android/StudioBridge";

void JNICALL penPredicted(JNIEnv *, jclass, jfloat dx, jfloat dy)
{
    s_predicted.store({dx, dy}, std::memory_order_relaxed);
}

bool registerNatives()
{
    QAndroidJniEnvironment env;
    jclass bridge = env.findClass(BRIDGE);
    const JNINativeMethod methods[] = {{"penPredicted", "(FF)V", reinterpret_cast<void *>(penPredicted)}};
    const bool ok = bridge && env->RegisterNatives(bridge, methods, 1) == JNI_OK;
    KisAndroidUtils::clearJniException(QStringLiteral("registering StudioBridge"));
    if (!ok) warnKrita << "Krita Studio: pen prediction is not available";
    return ok;
}

#endif // Q_OS_ANDROID

} // namespace

namespace KisStudioPen
{

void applySwitches()
{
    s_predicted.store({0, 0}, std::memory_order_relaxed);
#ifdef Q_OS_ANDROID
    static const bool canPredict = registerNatives();
    QAndroidJniObject::callStaticMethod<void>(
        BRIDGE, "configure", "(ZZZ)V",
        jboolean(KisStudioTuning::isEnabled(KisStudioTuning::HighRefreshDisplay)),
        jboolean(KisStudioTuning::isEnabled(KisStudioTuning::UnbufferedPen)),
        jboolean(canPredict && KisStudioTuning::isEnabled(KisStudioTuning::PredictedOutline)));
    KisAndroidUtils::clearJniException(QStringLiteral("configuring StudioBridge"));
#endif
}

QPointF predictedOffset()
{
    if (!KisStudioTuning::isEnabled(KisStudioTuning::PredictedOutline)) return QPointF();
    const Offset offset = s_predicted.load(std::memory_order_relaxed);
    return QPointF(offset.x, offset.y);
}

} // namespace KisStudioPen

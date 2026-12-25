/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "StudioInputMode.h"

#include <QGuiApplication>
#include <QStringList>
#include <QTimer>

#include <kconfiggroup.h>
#include <klocalizedstring.h>
#include <ksharedconfig.h>

#ifdef Q_OS_ANDROID
#include <QAndroidJniEnvironment>
#include <QAndroidJniObject>
#include <QtAndroid>
#endif

namespace {
KConfigGroup config()
{
    return KSharedConfig::openConfig()->group("StudioTouch");
}
}

StudioInputMode::StudioInputMode(QObject *parent)
    : QObject(parent)
{
    m_autoSwitch = config().readEntry("autoSwitch", true);
    m_override = Override(qBound(0, config().readEntry("override", 0), 2));
    m_hardware = queryHardware();

    // The override belongs to the hardware it was chosen with.
    if (m_autoSwitch && m_override != Automatic
        && config().readEntry("overrideHardware", 0) != m_hardware) {
        m_override = Automatic;
    }

    m_timer = new QTimer(this);
    m_timer->setInterval(2000);
    connect(m_timer, &QTimer::timeout, this, &StudioInputMode::poll);
#ifdef Q_OS_ANDROID
    m_timer->start();
#endif
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive) {
            poll();
        }
    });
}

bool StudioInputMode::touchLayout() const
{
    if (m_override != Automatic) {
        return m_override == ForceTouch;
    }
#ifndef Q_OS_ANDROID
    // A desktop build always has a keyboard; touch is on request there.
    return qEnvironmentVariableIsSet("STUDIO_TOUCH");
#else
    return !m_autoSwitch || m_hardware == 0;
#endif
}

void StudioInputMode::setOverride(Override value)
{
    KConfigGroup cfg = config();
    cfg.writeEntry("override", int(value));
    cfg.writeEntry("overrideHardware", m_hardware);
    config().sync(); // Android may end the app at any time
    if (m_override == value) {
        return;
    }
    m_override = value;
    Q_EMIT changed();
}

void StudioInputMode::setAutoSwitch(bool value)
{
    if (m_autoSwitch == value) {
        return;
    }
    m_autoSwitch = value;
    config().writeEntry("autoSwitch", value);
    config().sync();
    Q_EMIT changed();
}

QString StudioInputMode::hardwareText() const
{
    QStringList parts;
    if (m_hardware & Keyboard) parts << i18n("keyboard");
    if (m_hardware & Mouse) parts << i18n("mouse");
    if (m_hardware & DesktopMode) parts << i18n("DeX");
    if (m_hardware & ExternalDisplay) parts << i18n("external display");
    return parts.isEmpty() ? i18n("Nothing connected") : i18n("Connected: %1", parts.join(", "));
}

void StudioInputMode::poll()
{
    const int hardware = queryHardware();
    if (hardware == m_hardware) {
        return;
    }
    m_hardware = hardware;
    if (m_autoSwitch) {
        m_override = Automatic;
        config().writeEntry("override", int(Automatic));
        config().sync();
    }
    Q_EMIT changed();
}

int StudioInputMode::queryHardware() const
{
#ifdef Q_OS_ANDROID
    const QAndroidJniObject activity = QtAndroid::androidActivity();
    if (!activity.isValid()) {
        return m_hardware;
    }
    const jint flags = QAndroidJniObject::callStaticMethod<jint>(
        "org/krita/android/StudioInputDevices", "query", "(Landroid/app/Activity;)I", activity.object());
    QAndroidJniEnvironment env;
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        return m_hardware;
    }
    return flags;
#else
    return 0;
#endif
}

/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef STUDIO_INPUT_MODE_H
#define STUDIO_INPUT_MODE_H

#include <QObject>

class QTimer;

/**
 * Chooses the touch or the desktop layout from the connected hardware
 * (design section 10.2): a keyboard, a mouse, DeX or a second screen means
 * desktop, a bare tablet means touch.
 *
 * A manual choice wins until the hardware changes; then automatic takes over
 * again, so choosing "desktop" once on the sofa does not disable the switching.
 */
class StudioInputMode : public QObject
{
    Q_OBJECT
public:
    enum Override { Automatic = 0, ForceTouch = 1, ForceDesktop = 2 };

    // Keep in sync with StudioInputDevices.java
    enum Hardware { Keyboard = 1, Mouse = 2, DesktopMode = 4, ExternalDisplay = 8 };

    explicit StudioInputMode(QObject *parent = nullptr);

    bool touchLayout() const;

    Override override() const { return m_override; }
    void setOverride(Override value);

    bool autoSwitch() const { return m_autoSwitch; }
    void setAutoSwitch(bool value);

    /// Plain words for the settings panel, e.g. "Keyboard connected"
    QString hardwareText() const;

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void poll();

private:
    int queryHardware() const;

    QTimer *m_timer {nullptr};
    int m_hardware {0};
    Override m_override {Automatic};
    bool m_autoSwitch {true};
};

#endif

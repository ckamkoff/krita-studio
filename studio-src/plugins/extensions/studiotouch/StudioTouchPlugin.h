/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 *  Krita Studio: touch interface plugin.
 */
#ifndef STUDIO_TOUCH_PLUGIN_H
#define STUDIO_TOUCH_PLUGIN_H

#include <QAction>
#include <QPointer>
#include <QScopedPointer>
#include <QVariant>

#include <KisActionPlugin.h>

class KisAction;
class KisMainWindow;
class StudioBridge;
class StudioDialogStyler;
class StudioInputMode;
class StudioOverlay;
class StudioRadialFilter;

/**
 * Decides which of the two layouts is on screen.
 *
 * The touch layout is Krita's own canvas-only mode plus our panels on top.
 * Canvas-only does all the hiding and restoring of menus, toolbars and dockers,
 * so nothing is removed and the desktop interface comes back exactly as it was.
 *
 *  - wantTouch():  what the user or the connected hardware asks for
 *  - canvas-only:  toggled by us, or by the user (four-finger tap, Tab key).
 *                  Leaving it by hand shows the desktop interface until it is
 *                  toggled back; our panels simply follow.
 */
class StudioTouchPlugin : public KisActionPlugin
{
    Q_OBJECT
public:
    StudioTouchPlugin(QObject *parent, const QVariantList &);
    ~StudioTouchPlugin() override;

private Q_SLOTS:
    void init();
    void slotToggled(bool on);
    void slotModeChanged();
    void slotViewChanged();
    void slotCanvasOnlyToggled(bool on);

private:
    bool eventFilter(QObject *watched, QEvent *event) override;
    bool layoutSettled() const;
    void setTabsHidden(bool hidden);
    void fitPages();
    bool wantTouch() const;
    void apply();
    void setCanvasOnly(bool on);
    KisMainWindow *window() const;

    KisAction *m_toggle {nullptr};
    QPointer<QAction> m_canvasOnly;
    StudioInputMode *m_inputMode {nullptr};
    StudioDialogStyler *m_styler {nullptr};
    StudioRadialFilter *m_radialFilter {nullptr};
    StudioBridge *m_bridge {nullptr};
    QPointer<StudioOverlay> m_overlay;
    bool m_applying {false};
    int m_retries {0};
    /// The tab bar's own style while we hide it; invalid otherwise.
    QVariant m_tabStyle;
};

#endif

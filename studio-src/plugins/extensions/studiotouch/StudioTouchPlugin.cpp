/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "StudioTouchPlugin.h"
#include "StudioBridge.h"
#include "StudioDialogStyler.h"
#include "StudioInputMode.h"
#include "StudioOverlay.h"
#include "StudioRadialFilter.h"

#include <QMenu>
#include <QMenuBar>
#include <QTimer>
#include <QToolButton>

#include <klocalizedstring.h>
#include <kpluginfactory.h>
#include <kactioncollection.h>

#include <KisMainWindow.h>
#include <KisViewManager.h>
#include <kis_action.h>

K_PLUGIN_FACTORY_WITH_JSON(StudioTouchPluginFactory, "kritastudiotouch.json", registerPlugin<StudioTouchPlugin>();)

StudioTouchPlugin::StudioTouchPlugin(QObject *parent, const QVariantList &)
    : KisActionPlugin(parent)
{
    m_toggle = createAction("studio_touch_toggle");
    m_toggle->setCheckable(true);

    // The main window is still being built while view plugins load.
    QTimer::singleShot(0, this, SLOT(init()));
}

StudioTouchPlugin::~StudioTouchPlugin()
{
    delete m_overlay;
}

KisMainWindow *StudioTouchPlugin::window() const
{
    return viewManager() ? viewManager()->mainWindow() : nullptr;
}

void StudioTouchPlugin::init()
{
    KisMainWindow *w = window();
    if (!w) {
        return;
    }

    m_inputMode = new StudioInputMode(this);
    m_styler = new StudioDialogStyler(this);
    m_bridge = new StudioBridge(viewManager(), m_inputMode, this);
    m_radialFilter = new StudioRadialFilter(viewManager(), this);

    connect(m_inputMode, &StudioInputMode::changed, this, &StudioTouchPlugin::slotModeChanged);
    connect(m_toggle, &QAction::triggered, this, &StudioTouchPlugin::slotToggled);
    connect(m_bridge, &StudioBridge::desktopRequested, this, [this] { slotToggled(false); });
    connect(viewManager(), &KisViewManager::viewChanged, this, &StudioTouchPlugin::slotViewChanged);
    connect(w, &KisMainWindow::activeViewChanged, this, &StudioTouchPlugin::slotViewChanged, Qt::QueuedConnection);

    m_canvasOnly = viewManager()->actionCollection()->action("view_show_canvas_only");
    if (m_canvasOnly) {
        connect(m_canvasOnly, &QAction::toggled, this, &StudioTouchPlugin::slotCanvasOnlyToggled, Qt::QueuedConnection);
    }

    // Added here and not through krita5.xmlgui, because a user who has ever
    // customised a toolbar gets a private copy of that file that would not
    // have our entry.
    if (QMenu *settings = w->menuBar()->findChild<QMenu *>("settings")) {
        QAction *first = settings->actions().isEmpty() ? nullptr : settings->actions().first();
        settings->insertAction(first, m_toggle);
        settings->insertSeparator(first);
    }

    // The way back from the desktop interface, always in the same corner.
    QToolButton *back = new QToolButton(w->menuBar());
    back->setText(i18n("Touch interface"));
    back->setAutoRaise(true);
    back->setFocusPolicy(Qt::NoFocus);
    connect(back, &QToolButton::clicked, this, [this] { slotToggled(true); });
    w->menuBar()->setCornerWidget(back, Qt::TopRightCorner);
    back->show();

    slotModeChanged();
}

bool StudioTouchPlugin::wantTouch() const
{
    return m_inputMode && m_inputMode->touchLayout();
}

void StudioTouchPlugin::slotToggled(bool on)
{
    m_inputMode->setOverride(on ? StudioInputMode::ForceTouch : StudioInputMode::ForceDesktop);
    // Also covers the peek state, where the wanted mode does not change.
    apply();
}

void StudioTouchPlugin::slotModeChanged()
{
    apply();
}

void StudioTouchPlugin::slotViewChanged()
{
    // Krita leaves canvas-only when the welcome page shows, and a new document
    // opens in the desktop interface; put the wanted layout back.
    QTimer::singleShot(0, this, [this] { apply(); });
}

void StudioTouchPlugin::setCanvasOnly(bool on)
{
    if (!m_canvasOnly || m_canvasOnly->isChecked() == on) {
        return;
    }
    // Krita's "Going into Canvas-Only mode, press Tab" message names a key
    // the tablet does not have.
    viewManager()->setShowFloatingMessage(false);
    m_canvasOnly->setChecked(on);
    viewManager()->setShowFloatingMessage(true);
}

void StudioTouchPlugin::apply()
{
    KisMainWindow *w = window();
    if (!w || m_applying || !m_bridge) {
        return;
    }
    m_applying = true;

    const bool touch = wantTouch();
    const bool haveView = w->activeView() && viewManager()->canvasBase();
    m_toggle->setChecked(touch);
    m_styler->setEnabled(touch);

    if (touch && haveView) {
        setCanvasOnly(true);
        if (!m_overlay) {
            m_overlay = new StudioOverlay(w, m_bridge);
            m_radialFilter->setOverlay(m_overlay);
        }
        m_bridge->attachToView();
        m_overlay->setActive(true);
        m_radialFilter->setActive(true);
    } else {
        if (m_overlay) {
            m_overlay->setActive(false);
        }
        m_radialFilter->setActive(false);
        if (haveView && !touch) {
            setCanvasOnly(false);
        }
    }
    m_applying = false;
}

void StudioTouchPlugin::slotCanvasOnlyToggled(bool on)
{
    if (!m_overlay || !wantTouch()) {
        return;
    }
    const bool show = on && window() && window()->activeView();
    m_overlay->setActive(show);
    m_radialFilter->setActive(show);
}

#include "StudioTouchPlugin.moc"

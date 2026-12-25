/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "StudioTouchPlugin.h"
#include "StudioBridge.h"
#include "StudioDialogStyler.h"
#include "StudioInputMode.h"
#include "StudioOverlay.h"
#include "StudioRadialFilter.h"

#include <QCoreApplication>
#include <QMenu>
#include <QMdiArea>
#include <QMdiSubWindow>
#include <QMenuBar>
#include <QResizeEvent>
#include <QStackedWidget>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>

#include <klocalizedstring.h>
#include <kpluginfactory.h>
#include <kactioncollection.h>

#include <KisMainWindow.h>
#include <KisViewManager.h>
#include <kis_action.h>
#include <kis_config.h>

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

    // Krita puts its saved window layout back when the window first shows and
    // when the welcome page makes way for a document. Hiding everything before
    // that would be undone again, so apply() waits for both.
    w->installEventFilter(this);
    if (QStackedWidget *pages = qobject_cast<QStackedWidget *>(w->centralWidget())) {
        connect(pages, &QStackedWidget::currentChanged, this, &StudioTouchPlugin::slotViewChanged);
    }
    if (QMdiArea *area = w->findChild<QMdiArea *>()) {
        area->viewport()->installEventFilter(this);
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

bool StudioTouchPlugin::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Show && watched == window()) {
        slotViewChanged();
#ifdef Q_OS_ANDROID
        // After opening a document Krita hides and shows its window. On Android
        // QWidget::show() means showMaximized(), which ends the full screen of
        // canvas-only mode and brings back Android's own bars.
        QTimer::singleShot(200, this, [this] {
            KisMainWindow *w = window();
            if (w && w->isVisible() && !w->isFullScreen() && m_canvasOnly && m_canvasOnly->isChecked()
                && KisConfig(true).hideTitlebarFullscreen()) {
                w->setWindowState(w->windowState() | Qt::WindowFullScreen);
            }
        });
#endif
    }
    if (event->type() == QEvent::Resize && watched != window()) {
        QTimer::singleShot(0, this, [this] { fitPages(); });
    }
    return KisActionPlugin::eventFilter(watched, event);
}

bool StudioTouchPlugin::layoutSettled() const
{
    const KisMainWindow *w = window();
    const QStackedWidget *pages = w ? qobject_cast<QStackedWidget *>(w->centralWidget()) : nullptr;
    return w && w->isVisible() && (!pages || pages->currentIndex() != 0);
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

void StudioTouchPlugin::setTabsHidden(bool hidden)
{
    // One file at a time fills the tablet; the name in the corner lists the
    // others. QMdiArea reserves the tab bar's height even while it is hidden,
    // so the tabs are made zero high instead.
    QMdiArea *area = window() ? window()->findChild<QMdiArea *>() : nullptr;
    QTabBar *tabs = area ? area->findChild<QTabBar *>() : nullptr;
    if (!tabs || hidden == m_tabStyle.isValid()) {
        return;
    }
    if (hidden) {
        m_tabStyle = tabs->styleSheet();
        tabs->setStyleSheet(QStringLiteral(
            "QTabBar { max-height: 0px; } QTabBar::tab { height: 0px; margin: 0px; padding: 0px; border: 0px; }"));
    } else {
        tabs->setStyleSheet(m_tabStyle.toString());
        m_tabStyle = QVariant();
    }
    // Makes QMdiArea measure its tab bar again.
    QResizeEvent resize(area->size(), area->size());
    QCoreApplication::sendEvent(area, &resize);
    QTimer::singleShot(0, this, [this] { fitPages(); });
}

void StudioTouchPlugin::fitPages()
{
    // With the bars going away while the window is still being set up, a
    // maximized page can miss the last change of size and leave an empty strip
    // where the status bar was.
    QMdiArea *area = window() ? window()->findChild<QMdiArea *>() : nullptr;
    if (!area || !m_tabStyle.isValid()) {
        return;
    }
    const QList<QMdiSubWindow *> pages = area->subWindowList();
    for (QMdiSubWindow *page : pages) {
        if (page->isMaximized() && page->geometry() != area->viewport()->rect()) {
            page->setGeometry(area->viewport()->rect());
        }
    }
}

void StudioTouchPlugin::apply()
{
    KisMainWindow *w = window();
    if (!w || m_applying || !m_bridge) {
        return;
    }
    m_applying = true;

    const bool touch = wantTouch();
    const bool haveView = layoutSettled() && w->activeView() && viewManager()->canvasBase();
    m_toggle->setChecked(touch);
    m_styler->setEnabled(touch);

    if (touch && haveView) {
        setCanvasOnly(true);
        if (m_canvasOnly && !m_canvasOnly->isChecked() && m_retries < 3) {
            // On Android, Krita only closes an open toolbar extension the
            // first time and does not switch.
            ++m_retries;
            m_applying = false;
            slotViewChanged();
            return;
        }
        m_retries = 0;
        setTabsHidden(true);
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
        setTabsHidden(false);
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
    setTabsHidden(show);
}

#include "StudioTouchPlugin.moc"

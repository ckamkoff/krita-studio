/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "StudioOverlay.h"
#include "StudioAction.h"
#include "StudioBridge.h"
#include "StudioBrushEditor.h"
#include "StudioImageProvider.h"

#include <QApplication>
#include <QEvent>
#include <QLineF>
#include <QMouseEvent>
#include <QPainter>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWidget>
#include <QQuickWindow>
#include <QSurfaceFormat>

#include <functional>

#include <KisLongPressEventFilter.h>
#include <KisMainWindow.h>
#include <KisSurfaceColorSpaceWrapper.h>
#include <KisViewManager.h>
#include <kis_canvas_resource_provider.h>
#include <kis_debug.h>
#include <kis_scratch_pad.h>

// Comes with the paper and QuickShape work; the interface also builds without.
#if __has_include(<studio/KisStudioColorDrop.h>)
#include <studio/KisStudioColorDrop.h>
#define STUDIO_HAS_COLOR_DROP
#endif

namespace {
const int MARGIN = 12;
const int GAP = 10;
const int PAD_HEIGHT = 230;
const int DRAG_DISTANCE = 10;
const int SPEED_WINDOW = 100; // milliseconds; after such a rest a Flickable does not roll on
const int ROLL_SPEED = 300; // points per second

/**
 * QQuickWidget passes the focus on by sending itself a Tab key, also when it
 * is hidden with the focus inside. Tab is Krita's shortcut for canvas-only, so
 * closing a panel would bring up the desktop interface.
 *
 * Two of Krita's touch settings do not suit the panels:
 * - KisLongPressEventFilter holds back every press until it knows whether it
 *   becomes a right click. A slow drag then never reaches the panel, and
 *   neither does "press and hold", which the panels handle themselves.
 * - Krita asks for 25 points of movement before a drag begins. In a list that
 *   feels like it is stuck, so while a panel handles a move it is less.
 *
 * QQuickWidget also forgets when an event happened, and lists then use the time
 * of arrival. When a busy moment delivers several moves at once, a slow drag
 * looks fast and the list rolls on. So the time is put back. On Android that
 * is not enough: the last moves come together with the release, a millisecond
 * apart. So the speed over the last moment decides whether a list may roll on.
 */
class PanelWidget : public QQuickWidget
{
public:
    PanelWidget(QQmlEngine *engine, QWidget *parent)
        : QQuickWidget(engine, parent)
    {
        setProperty(KisLongPressEventFilter::ENABLED_PROPERTY, false);
        quickWindow()->installEventFilter(this);
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseMove:
        case QEvent::MouseButtonRelease:
            if (watched == quickWindow()) {
                QMouseEvent *mouse = static_cast<QMouseEvent *>(event);
                if (mouse->timestamp() == 0) mouse->setTimestamp(m_time);
            }
            break;
        default:
            break;
        }
        return QQuickWidget::eventFilter(watched, event);
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        m_time = event->timestamp();
        m_track = {{m_time, event->localPos()}};
        QQuickWidget::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        m_time = event->timestamp();
        if (!m_track.isEmpty() && m_time > 0) {
            const qreal way = QLineF(m_track.first().second, event->localPos()).length();
            const qreal seconds = qMax(1.0, qreal(m_time) - m_track.first().first) / 1000;
            if (way / seconds < ROLL_SPEED) {
                m_time = qMax(m_time, m_track.last().first + SPEED_WINDOW);
            }
        }
        m_track.clear();
        QQuickWidget::mouseReleaseEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        m_time = event->timestamp();
        QQuickWidget::mouseDoubleClickEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        m_time = event->timestamp();
        m_track.append({m_time, event->localPos()});
        while (m_track.size() > 2 && m_track[1].first + SPEED_WINDOW <= m_time) m_track.removeFirst();
        const int before = QApplication::startDragDistance();
        QApplication::setStartDragDistance(qMin(before, DRAG_DISTANCE));
        QQuickWidget::mouseMoveEvent(event);
        QApplication::setStartDragDistance(before);
    }

    bool focusNextPrevChild(bool) override { return false; }

private:
    ulong m_time = 0;
    QVector<QPair<ulong, QPointF>> m_track; // the last moment of a drag
};

/**
 * Lies unseen over the color button and takes its taps. A widget of its own,
 * because ColorDrop keeps the release of a drag for itself, and QML would then
 * believe that the button is still held down.
 */
class ColorButtonArea : public QWidget
{
public:
    ColorButtonArea(QWidget *parent, std::function<void()> tapped)
        : QWidget(parent)
        , m_tapped(tapped)
    {
        setAttribute(Qt::WA_NoSystemBackground);
        setFocusPolicy(Qt::NoFocus);
        hide();
    }

protected:
    void mousePressEvent(QMouseEvent *event) override { event->accept(); }
    void mouseMoveEvent(QMouseEvent *event) override { event->accept(); }
    void mouseReleaseEvent(QMouseEvent *event) override
    {
        event->accept();
        if (event->button() == Qt::LeftButton && rect().contains(event->pos())) {
            m_tapped();
        }
    }

private:
    std::function<void()> m_tapped;
};

/**
 * The card below the brush panel to try the brush on. Krita's own scratchpad,
 * so it paints with the real brush and the pen's pressure. It is no part of
 * the QML panel, because an ordinary widget can't lie on top of one.
 */
class TestPad : public QWidget
{
public:
    TestPad(QWidget *parent, KisViewManager *view)
        : QWidget(parent)
        , m_pad(new KisScratchPad(this))
    {
        setFocusPolicy(Qt::NoFocus);
        m_pad->setFocusPolicy(Qt::NoFocus);
        m_pad->setupScratchPad(view->canvasResourceProvider(), Qt::white);
        hide();
    }

    void clear() { m_pad->fillDefault(); }

protected:
    void resizeEvent(QResizeEvent *) override
    {
        m_pad->setGeometry(rect().adjusted(6, 6, -6, -6));
        // Fills what is in sight
        clear();
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), QColor(0x26, 0x26, 0x26));
        painter.setPen(QColor(0x45, 0x45, 0x45));
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
    }
    void mousePressEvent(QMouseEvent *event) override { event->accept(); }

private:
    KisScratchPad *m_pad;
};
}

StudioOverlay::StudioOverlay(KisMainWindow *window, StudioBridge *bridge)
    : QObject(window)
    , m_window(window)
    , m_bridge(bridge)
    , m_engine(new QQmlEngine(this))
{
    qmlRegisterType<StudioAction>("org.krita.studio", 1, 0, "StudioAction");

    // Same style as Krita's own QML panels (see KisQQuickWidget).
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE") && QQuickStyle::name() != QLatin1String("Fusion")) {
        QQuickStyle::setStyle(QStringLiteral("Fusion"));
    }
    m_engine->addImageProvider(QStringLiteral("studio"), new StudioImageProvider(bridge));
    m_engine->rootContext()->setContextProperty(QStringLiteral("studio"), bridge);

    m_surfaces.resize(SurfaceCount);
    m_surfaces[MenuBar] = create(QStringLiteral("MenuPill.qml"));
    m_surfaces[ToolBar] = create(QStringLiteral("ToolPill.qml"));
    m_surfaces[Rail] = create(QStringLiteral("Rail.qml"));
    m_surfaces[Panel] = create(QStringLiteral("Panel.qml"));
    m_surfaces[Strip] = create(QStringLiteral("AnimationStrip.qml"));
    m_surfaces[Hud] = create(QStringLiteral("Hud.qml"));
    m_surfaces[FocusTab] = create(QStringLiteral("FocusTab.qml"));
    m_surfaces[Radial] = create(QStringLiteral("RadialMenu.qml"));

    // Text fields (layer names, search) need the keyboard; nothing else may
    // take it away from the canvas.
    m_surfaces[Panel]->setFocusPolicy(Qt::ClickFocus);
    m_surfaces[Hud]->setAttribute(Qt::WA_TransparentForMouseEvents);

    if (QQuickItem *radial = m_surfaces[Radial]->rootObject()) {
        connect(radial, SIGNAL(finished(QString)), this, SLOT(slotRadialFinished(QString)));
    }

    m_colorArea = new ColorButtonArea(window, [bridge]() { bridge->togglePanel(QStringLiteral("color")); });
#ifdef STUDIO_HAS_COLOR_DROP
    KisViewManager *viewManager = window->viewManager();
    KisStudioColorDrop *drop = new KisStudioColorDrop(viewManager, this);
    drop->addSource(m_colorArea, [viewManager](const QPoint &, KoColor *color) {
        *color = viewManager->canvasResourceProvider()->fgColor();
        return true;
    });
#endif

    TestPad *pad = new TestPad(window, window->viewManager());
    m_testPad = pad;
    connect(bridge->brushEditor(), &StudioBrushEditor::padCleared, pad, [pad]() { pad->clear(); });

    m_layoutTimer.setSingleShot(true);
    m_layoutTimer.setInterval(0);
    connect(&m_layoutTimer, &QTimer::timeout, this, &StudioOverlay::layout);
    connect(bridge, &StudioBridge::ownStateChanged, this, &StudioOverlay::scheduleLayout);
    connect(bridge, &StudioBridge::settingsChanged, this, &StudioOverlay::scheduleLayout);
    connect(bridge, &StudioBridge::buttonsChanged, this, &StudioOverlay::scheduleLayout);

    window->installEventFilter(this);
    if (window->centralWidget()) {
        window->centralWidget()->installEventFilter(this);
    }
}

StudioOverlay::~StudioOverlay()
{
    // Before the engine: QML items must not outlive it. A null parent first,
    // for the crash KisQQuickWidget documents (QTBUG-81247).
    for (QQuickWidget *surface : qAsConst(m_surfaces)) {
        surface->setParent(nullptr);
        delete surface;
    }
}

QQuickWidget *StudioOverlay::create(const QString &file)
{
    QQuickWidget *widget = new PanelWidget(m_engine, m_window);

    QSurfaceFormat format;
    format.setRedBufferSize(8);
    format.setGreenBufferSize(8);
    format.setBlueBufferSize(8);
    format.setAlphaBufferSize(8);
    format.setColorSpace(KisSurfaceColorSpaceWrapper::makeSRGBColorSpace());
    widget->setFormat(format);

    // Needed for rounded, see-through panels over the OpenGL canvas.
    widget->setAttribute(Qt::WA_AlwaysStackOnTop);
    widget->setAttribute(Qt::WA_TranslucentBackground);
    widget->setClearColor(Qt::transparent);
    widget->setFocusPolicy(Qt::NoFocus);
    widget->setResizeMode(QQuickWidget::SizeRootObjectToView);
    widget->hide();

    widget->setSource(QUrl(QStringLiteral("qrc:/studiotouch/qml/") + file));
    const QList<QQmlError> errors = widget->errors();
    for (const QQmlError &error : errors) {
        qWarning() << "Krita Studio touch interface:" << error.toString();
    }
    if (QQuickItem *root = widget->rootObject()) {
        connect(root, SIGNAL(implicitWidthChanged()), this, SLOT(scheduleLayout()));
        connect(root, SIGNAL(implicitHeightChanged()), this, SLOT(scheduleLayout()));
    }
    return widget;
}

void StudioOverlay::setActive(bool active)
{
    m_active = active;
    if (!active) {
        m_bridge->closePanel();
        closeRadial();
    }
    layout();
}

QRect StudioOverlay::area() const
{
    // The central widget and not the window, so that a Krita docker opened
    // from the touch interface pushes our panels aside instead of being covered.
    QWidget *central = m_window->centralWidget();
    return central ? QRect(central->mapTo(m_window, QPoint()), central->size()) : m_window->rect();
}

bool StudioOverlay::shouldShow(int surface) const
{
    if (!m_active) {
        return false;
    }
    const bool focus = m_bridge->focusMode();
    switch (surface) {
    case Panel:
        return !m_bridge->panel().isEmpty();
    case Strip:
        return m_bridge->animationStrip() && !focus;
    case Hud:
        return !focus;
    case FocusTab:
        return focus;
    case Radial:
        return radialOpen();
    default:
        return !focus;
    }
}

void StudioOverlay::scheduleLayout()
{
    m_layoutTimer.start();
}

void StudioOverlay::layout()
{
    const QRect full = area();
    const QRect a = full.adjusted(MARGIN, MARGIN, -MARGIN, -MARGIN);
    const bool left = m_bridge->leftHanded();

    auto place = [&](int surface, const QRect &rect) {
        QQuickWidget *widget = m_surfaces[surface];
        if (!shouldShow(surface)) {
            widget->hide();
            return;
        }
        if (widget->geometry() != rect) {
            widget->setGeometry(rect);
        }
        if (!widget->isVisible()) {
            widget->show();
            widget->raise();
        }
    };
    auto implicitSize = [&](int surface) {
        QQuickItem *root = m_surfaces[surface]->rootObject();
        return root ? QSizeF(root->implicitWidth(), root->implicitHeight()).toSize().boundedTo(a.size()) : QSize();
    };

    const QSize menu = implicitSize(MenuBar);
    const QSize tools = implicitSize(ToolBar);
    // The rail sits under the free hand, the tools under the drawing hand.
    place(MenuBar, QRect(left ? QPoint(a.right() - menu.width() + 1, a.top()) : a.topLeft(), menu));
    place(ToolBar, QRect(left ? a.topLeft() : QPoint(a.right() - tools.width() + 1, a.top()), tools));

    QQuickItem *toolRoot = m_surfaces[ToolBar]->rootObject();
    const QQuickItem *swatch = toolRoot ? toolRoot->findChild<QQuickItem *>(QStringLiteral("colorButton")) : nullptr;
    if (swatch && shouldShow(ToolBar)) {
        const QRect inBar = swatch->mapRectToScene(QRectF(0, 0, swatch->width(), swatch->height())).toRect();
        m_colorArea->setGeometry(inBar.translated(m_surfaces[ToolBar]->pos()));
        if (!m_colorArea->isVisible()) {
            m_colorArea->show();
            m_colorArea->raise();
        }
    } else {
        m_colorArea->hide();
    }

    int bottom = a.bottom() + 1;
    const QSize strip = implicitSize(Strip);
    if (shouldShow(Strip)) {
        const int width = qMin(a.width(), 1180);
        place(Strip, QRect(a.left() + (a.width() - width) / 2, bottom - strip.height(), width, strip.height()));
        bottom -= strip.height() + GAP;
    } else {
        place(Strip, QRect());
    }

    const int belowBars = a.top() + qMax(menu.height(), tools.height()) + GAP;
    const QSize rail = implicitSize(Rail);
    const int railHeight = qMin(rail.height(), bottom - belowBars);
    const int railTop = belowBars + (bottom - belowBars - railHeight) / 2;
    const QRect railRect(left ? a.right() - rail.width() + 1 : a.left(), railTop, rail.width(), railHeight);
    place(Rail, railRect);

    const QSize hud = implicitSize(Hud);
    place(Hud, QRect(left ? railRect.left() - GAP - hud.width() : railRect.right() + GAP,
                     railRect.center().y() - hud.height() / 2, hud.width(), hud.height()));

    const QSize panel = implicitSize(Panel);
    // Each panel opens under the bar that holds its button.
    const QString name = m_bridge->panel();
    const bool withPad = shouldShow(Panel) && name == QLatin1String("brush");
    const int panelBottom = withPad ? bottom - PAD_HEIGHT - GAP : bottom;
    const int panelHeight = qMin(panel.height(), panelBottom - belowBars);
    const bool fromMenuBar = name == QLatin1String("settings")
        || (name == QLatin1String("commands") && m_bridge->editingSlot().isEmpty());
    int panelLeft = left ? a.left() : a.right() - panel.width() + 1;
    if (fromMenuBar) {
        panelLeft = left ? railRect.left() - GAP - panel.width() : railRect.right() + 1 + GAP;
    }
    place(Panel, QRect(panelLeft, belowBars, panel.width(), panelHeight));
    if (withPad) {
        m_testPad->setGeometry(panelLeft, belowBars + panelHeight + GAP, panel.width(), PAD_HEIGHT);
        if (!m_testPad->isVisible()) {
            m_testPad->show();
            m_testPad->raise();
        }
    } else {
        m_testPad->hide();
    }

    const QSize tab = implicitSize(FocusTab);
    place(FocusTab, QRect(left ? QPoint(full.right() - tab.width() + 1, full.top()) : full.topLeft(), tab));

    if (m_lastPanel != m_bridge->panel()) {
        m_lastPanel = m_bridge->panel();
        QWidget *canvas = m_bridge->view() ? m_bridge->view()->canvas() : nullptr;
        if (m_lastPanel.isEmpty() && canvas && m_active) {
            canvas->setFocus();
        }
    }
}

bool StudioOverlay::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Resize || event->type() == QEvent::Move) {
        scheduleLayout();
    }
    return QObject::eventFilter(watched, event);
}

// ------------------------------------------------------------ radial menu

bool StudioOverlay::radialOpen() const
{
    const QQuickItem *root = m_surfaces[Radial]->rootObject();
    return root && root->property("open").toBool();
}

void StudioOverlay::openRadial(const QPoint &globalPos)
{
    QQuickWidget *widget = m_surfaces[Radial];
    QQuickItem *root = widget->rootObject();
    if (!root || !m_active) {
        return;
    }
    const QSize size = QSizeF(root->implicitWidth(), root->implicitHeight()).toSize();
    const QRect bounds = area();
    QPoint topLeft = m_window->mapFromGlobal(globalPos) - QPoint(size.width() / 2, size.height() / 2);
    // Near an edge the menu moves inwards so that every wedge stays reachable.
    topLeft.setX(qBound(bounds.left(), topLeft.x(), qMax(bounds.left(), bounds.right() - size.width() + 1)));
    topLeft.setY(qBound(bounds.top(), topLeft.y(), qMax(bounds.top(), bounds.bottom() - size.height() + 1)));
    widget->setGeometry(QRect(topLeft, size));

    const QPoint local = widget->mapFromGlobal(globalPos);
    QMetaObject::invokeMethod(root, "start", Q_ARG(QVariant, local.x()), Q_ARG(QVariant, local.y()));
    widget->show();
    widget->raise();
}

void StudioOverlay::moveRadial(const QPoint &globalPos)
{
    if (radialOpen()) {
        const QPoint local = m_surfaces[Radial]->mapFromGlobal(globalPos);
        QMetaObject::invokeMethod(m_surfaces[Radial]->rootObject(), "track",
                                  Q_ARG(QVariant, local.x()), Q_ARG(QVariant, local.y()));
    }
}

bool StudioOverlay::releaseRadial(const QPoint &globalPos)
{
    if (!radialOpen()) {
        return true;
    }
    moveRadial(globalPos);
    QVariant chosen;
    QMetaObject::invokeMethod(m_surfaces[Radial]->rootObject(), "release", Q_RETURN_ARG(QVariant, chosen));
    return chosen.toBool();
}

void StudioOverlay::closeRadial()
{
    if (QQuickItem *root = m_surfaces[Radial]->rootObject()) {
        root->setProperty("open", false);
    }
    m_surfaces[Radial]->hide();
}

void StudioOverlay::slotRadialFinished(const QString &actionId)
{
    // Queued: we are inside the menu's own event handler here.
    QTimer::singleShot(0, this, [this, actionId] {
        closeRadial();
        if (!actionId.isEmpty()) {
            m_bridge->trigger(actionId);
        }
    });
}

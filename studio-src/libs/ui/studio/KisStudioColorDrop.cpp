/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisStudioColorDrop.h"

#include <QApplication>
#include <QDropEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QWidget>

#include <kconfiggroup.h>
#include <klocalizedstring.h>
#include <ksharedconfig.h>

#include <KisDocument.h>
#include <KisMainWindow.h>
#include <KisSwatch.h>
#include <KisView.h>
#include <KisViewManager.h>
#include <kis_canvas2.h>
#include <kis_coordinates_converter.h>
#include <kis_image.h>
#include <kundo2stack.h>

namespace
{
const int holdTime = 500;        // ms
const int holdRadius = 10;       // px
const int pixelsPerStep = 5;     // of sideways movement for one threshold step
const int previewInterval = 60;  // ms

KConfigGroup fillToolConfig()
{
    return KSharedConfig::openConfig()->group("KritaFill/KisToolFill");
}
}

/// A drop of colour that hangs over the pen or finger
class KisStudioColorDrop::DropIndicator : public QWidget
{
public:
    DropIndicator(QWidget *parent, const QColor &color)
        : QWidget(parent)
        , m_color(color)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        resize(140, 84);
    }

    void follow(const QPoint &globalPos)
    {
        // Above the fingertip, or it would be covered by it
        QPoint pos = parentWidget()->mapFromGlobal(globalPos) - QPoint(width() / 2, height() + 18);
        pos.setX(qBound(0, pos.x(), qMax(0, parentWidget()->width() - width())));
        pos.setY(qMax(0, pos.y()));
        move(pos);
    }

    void setActive(bool active)
    {
        m_active = active;
        update();
    }

    void setText(const QString &text)
    {
        m_text = text;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QPointF centre(width() / 2.0, 28);
        const qreal radius = m_active ? 24 : 16;
        p.setPen(QPen(QColor(0, 0, 0, 110), 1.5));
        p.setBrush(Qt::white);
        p.drawEllipse(centre, radius + 3, radius + 3);
        p.setPen(Qt::NoPen);
        p.setBrush(m_color);
        p.drawEllipse(centre, radius, radius);

        if (!m_text.isEmpty()) {
            const QRect box(4, 58, width() - 8, 24);
            p.setBrush(QColor(30, 30, 30, 220));
            p.drawRoundedRect(box, 12, 12);
            p.setPen(Qt::white);
            p.drawText(box, Qt::AlignCenter, m_text);
        }
    }

private:
    QColor m_color;
    QString m_text;
    bool m_active {false};
};

KisStudioColorDrop::KisStudioColorDrop(KisViewManager *viewManager, QObject *parent)
    : QObject(parent)
    , m_viewManager(viewManager)
{
    m_holdTimer.setSingleShot(true);
    m_holdTimer.setInterval(holdTime);
    connect(&m_holdTimer, &QTimer::timeout, this, &KisStudioColorDrop::slotHeld);
    m_previewTimer.setSingleShot(true);
    m_previewTimer.setInterval(previewInterval);
    connect(&m_previewTimer, &QTimer::timeout, this, &KisStudioColorDrop::slotUpdatePreviewFill);
}

KisStudioColorDrop::~KisStudioColorDrop()
{
    delete m_indicator;
}

void KisStudioColorDrop::addSource(QWidget *widget, std::function<bool(const QPoint &, KoColor *)> colorAt)
{
    if (!m_sources.contains(widget)) {
        widget->installEventFilter(this);
        connect(widget, &QObject::destroyed, this, [this](QObject *object) { m_sources.remove(object); });
    }
    m_sources[widget] = colorAt;
}

bool KisStudioColorDrop::eventFilter(QObject *watched, QEvent *event)
{
    const auto source = m_sources.constFind(watched);
    if (source == m_sources.constEnd()) return false;

    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        const QMouseEvent *mouse = static_cast<QMouseEvent *>(event);
        reset();
        if (mouse->button() == Qt::LeftButton && (*source)(mouse->pos(), &m_color)) {
            m_state = Pressed;
            m_pressPos = mouse->globalPos();
        }
        return false;
    }
    case QEvent::MouseMove: {
        if (m_state == Idle) return false;
        const QPoint pos = static_cast<QMouseEvent *>(event)->globalPos();
        if (m_state == Pressed) {
            if ((pos - m_pressPos).manhattanLength() < QApplication::startDragDistance()) return true;
            begin(pos);
        }
        move(pos);
        return true;
    }
    case QEvent::MouseButtonRelease:
        if (m_state == Dragging || m_state == AdjustingThreshold) {
            finish(static_cast<QMouseEvent *>(event)->globalPos());
            return true;
        }
        reset();
        return false;
    case QEvent::Hide:
    case QEvent::UngrabMouse:
        if (m_state != Idle && event->type() == QEvent::Hide) reset();
        return false;
    default:
        return false;
    }
}

void KisStudioColorDrop::begin(const QPoint &globalPos)
{
    m_state = Dragging;
    m_holdPos = globalPos;
    m_filled = false;
    m_filledThreshold = -1;
    m_indicator = new DropIndicator(m_viewManager->mainWindowAsQWidget(), m_color.toQColor());
    m_indicator->follow(globalPos);
    m_indicator->show();
    m_indicator->raise();
}

void KisStudioColorDrop::move(const QPoint &globalPos)
{
    if (m_state == Dragging) {
        const bool over = isOverPicture(globalPos);
        m_indicator->follow(globalPos);
        m_indicator->setActive(over);
        if (!over) {
            m_holdTimer.stop();
        } else if (!m_holdTimer.isActive() || (globalPos - m_holdPos).manhattanLength() > holdRadius) {
            m_holdPos = globalPos;
            m_holdTimer.start();
        }
    } else if (m_state == AdjustingThreshold) {
        const int value = qBound(1, m_startThreshold + (globalPos.x() - m_dropPos.x()) / pixelsPerStep, 100);
        if (value != threshold()) {
            setThreshold(value);
            m_indicator->setText(i18n("Threshold %1", value));
            if (!m_previewTimer.isActive()) m_previewTimer.start();
        }
    }
}

void KisStudioColorDrop::slotHeld()
{
    if (m_state != Dragging || !isOverPicture(m_holdPos)) return;
    m_state = AdjustingThreshold;
    m_dropPos = m_holdPos;
    m_startThreshold = threshold();
    m_indicator->setText(i18n("Threshold %1", m_startThreshold));
    slotUpdatePreviewFill();
}

void KisStudioColorDrop::slotUpdatePreviewFill()
{
    if (m_state != AdjustingThreshold || m_filledThreshold == threshold()) return;
    undoFill();
    m_filled = fill(m_dropPos);
    m_filledThreshold = threshold();
}

void KisStudioColorDrop::finish(const QPoint &globalPos)
{
    if (m_state == Dragging) {
        if (isOverPicture(globalPos)) fill(globalPos);
    } else if (m_state == AdjustingThreshold) {
        slotUpdatePreviewFill();
    }
    reset();
}

void KisStudioColorDrop::reset()
{
    m_state = Idle;
    m_filled = false;
    m_holdTimer.stop();
    m_previewTimer.stop();
    delete m_indicator;
}

bool KisStudioColorDrop::isOverPicture(const QPoint &globalPos) const
{
    KisCanvas2 *canvas = m_viewManager->canvasBase();
    if (!canvas || !canvas->canvasWidget() || !m_viewManager->image()) return false;

    QWidget *widget = canvas->canvasWidget();
    if (!widget->isVisible() || !widget->rect().contains(widget->mapFromGlobal(globalPos))) return false;

    // Not through a panel that lies over the canvas
    QWidget *window = widget->window();
    QWidget *top = window->childAt(window->mapFromGlobal(globalPos));
    if (top && top != widget && !widget->isAncestorOf(top) && !top->isAncestorOf(widget)) return false;

    const QPointF point = canvas->coordinatesConverter()->widgetToImage(QPointF(widget->mapFromGlobal(globalPos)));
    return m_viewManager->image()->wrapAroundModePermitted()
        || m_viewManager->image()->bounds().contains(point.toPoint());
}

bool KisStudioColorDrop::fill(const QPoint &globalPos)
{
    KisCanvas2 *canvas = m_viewManager->canvasBase();
    KisView *view = canvas ? canvas->imageView() : nullptr;
    if (!view || !view->document()) return false;

    KUndo2Stack *undoStack = view->document()->undoStack();
    m_viewManager->blockUntilOperationsFinishedForced(view->image());
    const int before = undoStack->index();

    // Hand the colour to KisView the same way a system drag would
    KisSwatch swatch(m_color);
    QMimeData data;
    QByteArray bytes;
    QDataStream stream(&bytes, QIODevice::WriteOnly);
    swatch.writeToStream(stream, QString(), -1, -1);
    data.setData("krita/x-colorsetentry", bytes);

    QDropEvent drop(canvas->canvasWidget()->mapFromGlobal(globalPos), Qt::CopyAction, &data, Qt::LeftButton,
                    Qt::NoModifier);
    // QApplication would look for the widget under the system drag, so go straight to the view
    static_cast<QObject *>(view)->event(&drop);

    if (m_state != AdjustingThreshold) return true;
    m_viewManager->blockUntilOperationsFinishedForced(view->image());
    return undoStack->index() > before;
}

void KisStudioColorDrop::undoFill()
{
    if (!m_filled) return;
    m_filled = false;
    KisView *view = m_viewManager->canvasBase() ? m_viewManager->canvasBase()->imageView() : nullptr;
    if (!view || !view->document()) return;
    view->document()->undoStack()->undo();
    m_viewManager->blockUntilOperationsFinishedForced(view->image());
}

int KisStudioColorDrop::threshold()
{
    return fillToolConfig().readEntry("thresholdAmount", 8);
}

void KisStudioColorDrop::setThreshold(int value)
{
    fillToolConfig().writeEntry("thresholdAmount", value);
}

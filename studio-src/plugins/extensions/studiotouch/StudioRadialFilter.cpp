/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "StudioRadialFilter.h"
#include "StudioOverlay.h"

#include <QMouseEvent>
#include <QTabletEvent>

#include <KisViewManager.h>
#include <input/kis_input_manager.h>

StudioRadialFilter::StudioRadialFilter(KisViewManager *view, QObject *parent)
    : QObject(parent)
    , m_view(view)
{
}

StudioRadialFilter::~StudioRadialFilter()
{
    if (m_view && m_view->inputManager()) {
        m_view->inputManager()->detachPriorityEventFilter(this);
    }
}

void StudioRadialFilter::setOverlay(StudioOverlay *overlay)
{
    m_overlay = overlay;
}

void StudioRadialFilter::setActive(bool active)
{
    if (active == m_active || !m_view || !m_view->inputManager()) {
        return;
    }
    m_active = active;
    m_tracking = false;
    m_dismissing = false;
    if (active) {
        // Lower numbers run first; Krita's own filters use 0 and up.
        m_view->inputManager()->attachPriorityEventFilter(this, -10);
    } else {
        m_view->inputManager()->detachPriorityEventFilter(this);
    }
}

bool StudioRadialFilter::eventFilter(QObject *, QEvent *event)
{
    if (!m_overlay) {
        return false;
    }

    bool press = false;
    bool move = false;
    bool release = false;
    bool sideButton = false;
    QPoint pos;

    switch (event->type()) {
    case QEvent::TabletPress:
    case QEvent::TabletMove:
    case QEvent::TabletRelease: {
        const QTabletEvent *tablet = static_cast<QTabletEvent *>(event);
        press = event->type() == QEvent::TabletPress;
        move = event->type() == QEvent::TabletMove;
        release = event->type() == QEvent::TabletRelease;
        // Some firmware reports tip and button together.
        sideButton = tablet->button() == Qt::RightButton || (tablet->buttons() & Qt::RightButton);
        pos = tablet->globalPos();
        break;
    }
    case QEvent::MouseButtonPress:
    case QEvent::MouseMove:
    case QEvent::MouseButtonRelease: {
        const QMouseEvent *mouse = static_cast<QMouseEvent *>(event);
        press = event->type() == QEvent::MouseButtonPress;
        move = event->type() == QEvent::MouseMove;
        release = event->type() == QEvent::MouseButtonRelease;
        sideButton = mouse->button() == Qt::RightButton || (mouse->buttons() & Qt::RightButton);
        pos = mouse->globalPos();
        break;
    }
    default:
        return false;
    }

    if (press && !m_tracking) {
        if (sideButton) {
            m_overlay->openRadial(pos);
            m_tracking = m_overlay->radialOpen();
            event->accept();
            return m_tracking;
        }
        if (m_overlay->radialOpen()) {
            // A tap beside the open menu only closes it.
            m_overlay->closeRadial();
            m_dismissing = true;
            event->accept();
            return true;
        }
        return false;
    }
    if (m_dismissing) {
        if (release) {
            m_dismissing = false;
        }
        event->accept();
        return true;
    }
    if (!m_tracking) {
        return false;
    }
    if (move) {
        m_overlay->moveRadial(pos);
    } else if (release) {
        m_tracking = false;
        m_overlay->releaseRadial(pos);
    }
    event->accept();
    return true;
}

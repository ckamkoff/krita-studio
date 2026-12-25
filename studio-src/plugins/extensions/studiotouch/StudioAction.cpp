/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "StudioAction.h"
#include "StudioBridge.h"

StudioAction::StudioAction(QObject *parent)
    : QObject(parent)
{
    if (StudioBridge *bridge = StudioBridge::instance()) {
        connect(bridge, &StudioBridge::ownStateChanged, this, &StudioAction::changed);
        connect(bridge, &StudioBridge::toolChanged, this, &StudioAction::changed);
        // Krita swaps a few actions (undo, redo) with the active document.
        connect(bridge, &StudioBridge::viewAttached, this, &StudioAction::rebind);
    }
}

void StudioAction::setActionId(const QString &id)
{
    if (m_id == id) {
        return;
    }
    m_id = id;
    rebind();
    Q_EMIT actionIdChanged();
}

void StudioAction::rebind()
{
    StudioBridge *bridge = StudioBridge::instance();
    QAction *action = bridge ? bridge->findAction(m_id) : nullptr;
    if (m_action != action) {
        if (m_action) {
            m_action->disconnect(this);
        }
        m_action = action;
        if (m_action) {
            connect(m_action, &QAction::changed, this, &StudioAction::changed);
            connect(m_action, &QAction::toggled, this, &StudioAction::changed);
        }
    }
    Q_EMIT changed();
}

QString StudioAction::text() const
{
    StudioBridge *bridge = StudioBridge::instance();
    return bridge ? bridge->actionText(m_id) : QString();
}

QString StudioAction::icon() const
{
    return m_id.isEmpty() ? QString() : QStringLiteral("action/") + m_id;
}

bool StudioAction::available() const
{
    StudioBridge *bridge = StudioBridge::instance();
    return m_action || (bridge && (bridge->isOwn(m_id) || bridge->isTool(m_id)));
}

bool StudioAction::enabled() const
{
    return m_action ? m_action->isEnabled() : available();
}

bool StudioAction::checked() const
{
    StudioBridge *bridge = StudioBridge::instance();
    if (bridge && bridge->isOwn(m_id)) {
        return bridge->ownChecked(m_id);
    }
    if (bridge && bridge->isTool(m_id)) {
        return bridge->toolId() == m_id;
    }
    return m_action && m_action->isCheckable() && m_action->isChecked();
}

void StudioAction::trigger()
{
    if (StudioBridge *bridge = StudioBridge::instance()) {
        bridge->trigger(m_id);
    }
}

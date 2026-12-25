/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef STUDIO_ACTION_H
#define STUDIO_ACTION_H

#include <QAction>
#include <QObject>
#include <QPointer>

/**
 * QML handle on anything a button can do, by name:
 *   "edit_undo"            any Krita action
 *   "KritaShape/KisToolBrush"  a tool
 *   "studio:layers"        something of our own (see StudioBridge::runOwn)
 */
class StudioAction : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString actionId READ actionId WRITE setActionId NOTIFY actionIdChanged)
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(QString icon READ icon NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    Q_PROPERTY(bool checked READ checked NOTIFY changed)
public:
    explicit StudioAction(QObject *parent = nullptr);

    QString actionId() const { return m_id; }
    void setActionId(const QString &id);

    QString text() const;
    QString icon() const;
    bool available() const;
    bool enabled() const;
    bool checked() const;

    Q_INVOKABLE void trigger();

Q_SIGNALS:
    void actionIdChanged();
    void changed();

private:
    void rebind();

    QString m_id;
    QPointer<QAction> m_action;
};

#endif

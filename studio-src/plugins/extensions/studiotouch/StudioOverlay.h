/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef STUDIO_OVERLAY_H
#define STUDIO_OVERLAY_H

#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVector>

class KisMainWindow;
class QQmlEngine;
class QQuickWidget;
class QWidget;
class StudioBridge;

/**
 * Creates and places the floating QML surfaces.
 *
 * Each surface is its own small QQuickWidget and not one sheet over the whole
 * canvas: pen and touch outside a panel then go straight to Krita, and a
 * surface that does not change costs no redraw while painting.
 */
class StudioOverlay : public QObject
{
    Q_OBJECT
public:
    StudioOverlay(KisMainWindow *window, StudioBridge *bridge);
    ~StudioOverlay() override;

    void setActive(bool active);

    void openRadial(const QPoint &globalPos);
    void moveRadial(const QPoint &globalPos);
    /// The pen button was released. Returns false if the menu stays open.
    bool releaseRadial(const QPoint &globalPos);
    bool radialOpen() const;
    void closeRadial();

    bool eventFilter(QObject *watched, QEvent *event) override;

private Q_SLOTS:
    void scheduleLayout();
    void layout();
    void slotRadialFinished(const QString &actionId);

private:
    enum Surface { MenuBar, ToolBar, Rail, Panel, Strip, Hud, FocusTab, Radial, SurfaceCount };

    QQuickWidget *create(const QString &file);
    QRect area() const;
    bool shouldShow(int surface) const;

    KisMainWindow *m_window;
    StudioBridge *m_bridge;
    QQmlEngine *m_engine;
    QVector<QQuickWidget *> m_surfaces;
    QWidget *m_colorArea {nullptr}; // owned by the window
    QWidget *m_testPad {nullptr};
    QTimer m_layoutTimer;
    bool m_active {false};
    QString m_lastPanel;
};

#endif

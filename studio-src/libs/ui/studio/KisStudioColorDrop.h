/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISSTUDIOCOLORDROP_H
#define KISSTUDIOCOLORDROP_H

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <functional>

#include <KoColor.h>

#include "kritaui_export.h"

class KisViewManager;
class QMouseEvent;
class QWidget;

/**
 * Drag a colour from a swatch onto the picture to fill an area with it.
 *
 * Fills exactly like Krita's own drag and drop of colours, with the options
 * of the Fill tool. Unlike that, it doesn't go through the drag and drop of
 * the system, so it works the same with finger, pen and mouse; and holding
 * still before letting go turns sideways movement into a threshold slider
 * with a live preview.
 *
 * To make any widget a source of colour, call addSource().
 */
class KRITAUI_EXPORT KisStudioColorDrop : public QObject
{
    Q_OBJECT
public:
    KisStudioColorDrop(KisViewManager *viewManager, QObject *parent = nullptr);
    ~KisStudioColorDrop() override;

    /**
     * Let the user drag colours out of \p widget. \p colorAt is given the
     * position of the press; return false from it if there is no colour there.
     * Taps still reach the widget as usual.
     */
    void addSource(QWidget *widget, std::function<bool(const QPoint &pos, KoColor *color)> colorAt);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private Q_SLOTS:
    void slotHeld();
    void slotUpdatePreviewFill();

private:
    enum State { Idle, Pressed, Dragging, AdjustingThreshold };

    void begin(const QPoint &globalPos);
    void move(const QPoint &globalPos);
    void finish(const QPoint &globalPos);
    void reset();

    bool isOverPicture(const QPoint &globalPos) const;
    /// Returns true if it changed the picture
    bool fill(const QPoint &globalPos);
    void undoFill();
    static int threshold();
    static void setThreshold(int value);

private:
    class DropIndicator;

    KisViewManager *m_viewManager;
    QHash<QObject *, std::function<bool(const QPoint &, KoColor *)>> m_sources;
    State m_state {Idle};
    KoColor m_color;
    QPoint m_pressPos;
    QPoint m_holdPos;
    QPoint m_dropPos;
    int m_startThreshold {0};
    int m_filledThreshold {-1};
    bool m_filled {false};
    QTimer m_holdTimer;
    QTimer m_previewTimer;
    QPointer<DropIndicator> m_indicator;
};

#endif // KISSTUDIOCOLORDROP_H

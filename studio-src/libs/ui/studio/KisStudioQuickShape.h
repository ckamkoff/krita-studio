/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISSTUDIOQUICKSHAPE_H
#define KISSTUDIOQUICKSHAPE_H

#include <QObject>
#include <QTimer>
#include <QVector>

#include <brushengine/kis_paint_information.h>
#include <kis_signal_compressor.h>

#include "KisStudioShapeRecognizer.h"
#include "kritaui_export.h"

/// User settings of QuickShape, in the "KritaStudio" group of kritarc
struct KRITAUI_EXPORT KisStudioQuickShapeConfig
{
    bool enabled {true};
    int holdTime {600};       ///< how long to hold the pen still, in ms
    bool perfect {true};      ///< tidy up almost-circles, almost-squares and almost-level lines
    bool straightRuler {false}; ///< every stroke is a straight line

    static KisStudioQuickShapeConfig load();
    void save() const;
};

/**
 * Watches one freehand stroke at a time. When the pen is held still at the
 * end of a stroke that looks like a line, arc, ellipse or polygon, offers the
 * clean shape to be painted instead; until the pen is lifted, moving it
 * scales and rotates the shape.
 *
 * Doesn't paint by itself: KisToolFreehandHelper repaints the stroke
 * whenever sigShapeChanged() is emitted.
 */
class KRITAUI_EXPORT KisStudioQuickShape : public QObject
{
    Q_OBJECT
public:
    KisStudioQuickShape(QObject *parent = nullptr);

    /// \p zoom is the size of an image pixel in screen pixels
    void strokeStarted(const KisPaintInformation &info, qreal zoom, bool holdAllowed);
    /// Returns true if the movement adjusts the shape and shouldn't be painted
    bool strokeMoved(const KisPaintInformation &info);
    /// Call before finishing or cancelling the stroke. Emits the last pending change.
    void strokeFinished();

    bool hasShape() const { return m_shape.isValid(); }
    KisStudioShape shape() const { return m_shape; }

    /**
     * The shape as brush input. Pressure, tilt and the like are taken from
     * the matching places of the drawn stroke.
     */
    QVector<KisPaintInformation> shapeStroke() const;

Q_SIGNALS:
    void sigShapeChanged();

private Q_SLOTS:
    void slotHeld();

private:
    KisStudioQuickShapeConfig m_config;
    QVector<KisPaintInformation> m_stroke;
    QTimer m_holdTimer;
    KisSignalCompressor m_changeCompressor;
    QPointF m_holdPos;
    int m_holdStart {0}; ///< how much of the stroke was drawn before the pen came to rest
    QPointF m_penPos;
    qreal m_zoom {1.0};
    bool m_active {false};

    KisStudioShape m_recognized;  ///< as it was when it snapped
    KisStudioShape m_shape;       ///< as adjusted since then
    QPointF m_penAtSnap;
    bool m_adjusting {false};
};

#endif // KISSTUDIOQUICKSHAPE_H

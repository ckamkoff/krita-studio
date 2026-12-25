/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISSTUDIOSHAPERECOGNIZER_H
#define KISSTUDIOSHAPERECOGNIZER_H

#include <QPointF>
#include <QVector>

#include "kritaui_export.h"

/**
 * The clean shape a freehand stroke was recognised as ("QuickShape").
 *
 * The shape is a ready-to-stroke path. It can be adjusted as a whole by
 * dragging: scaled and rotated around \c anchor, the way \c grip moves.
 */
struct KRITAUI_EXPORT KisStudioShape
{
    enum Type {
        None,
        Line,
        Arc,
        Polyline,
        Ellipse,
        Circle,
        Triangle,
        Quadrilateral,
        Rectangle,
        Square,
        Polygon
    };

    Type type {None};
    /// Curves are flattened; corners are always exact points of the path.
    QVector<QPointF> path;
    /// Fixed point while adjusting: the start of open shapes, the centre of closed ones
    QPointF anchor;
    /// The point of the shape held by the pen: the end of the stroke
    QPointF grip;

    bool isValid() const { return type != None && path.size() > 1; }
    bool isClosed() const { return type >= Ellipse; }

    /**
     * The shape scaled and rotated around the anchor so that the grip follows
     * \p newGrip. With \p snapAngles, lines stick to multiples of 45 degrees
     * and closed shapes stick to their original rotation.
     */
    KisStudioShape adjusted(const QPointF &newGrip, bool snapAngles) const;
};

namespace KisStudioShapeRecognizer
{
struct Options {
    /// Size of one screen pixel in units of the points (1 / zoom)
    qreal pixelSize {1.0};
    /// Turn almost-circles into circles, almost-squares into squares, and
    /// straighten shapes that are almost level
    bool perfect {true};
};

/**
 * Recognise the stroke. Returns an invalid shape when the stroke doesn't
 * clearly look like any of the supported ones: leaving a stroke alone is
 * always better than replacing it with something the artist didn't mean.
 */
KRITAUI_EXPORT KisStudioShape recognize(const QVector<QPointF> &stroke, const Options &options);

/// A straight line from \p start to \p end, for the temporary ruler
KRITAUI_EXPORT KisStudioShape makeLine(const QPointF &start, const QPointF &end);
}

#endif // KISSTUDIOSHAPERECOGNIZER_H

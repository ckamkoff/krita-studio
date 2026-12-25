/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISSTUDIOPAPER_H
#define KISSTUDIOPAPER_H

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QString>

#include <boost/operators.hpp>

#include <kis_types.h>

#include "kritaui_export.h"

/**
 * The paper a document is drawn on.
 *
 * Krita keeps texture inside each brush. Here the document owns one paper,
 * stored in the .kra file itself, and every textured brush draws on it. Paper
 * images are grey height maps: white is a high point, which catches dry media
 * first.
 */
struct KRITAUI_EXPORT KisStudioPaper : boost::equality_comparable<KisStudioPaper>
{
    /// Off keeps the paper in the document but brushes and canvas ignore it
    bool enabled {true};
    QString name;
    /// The original image file, embedded so that the document is portable
    QByteArray imageData;

    qreal scale {1.0};    ///< 0.1 .. 4
    int rotation {0};     ///< 0, 90, 180 or 270; other angles wouldn't tile
    qreal tooth {1.0};    ///< contrast of the grain under the brush, 0 .. 2
    bool allBrushes {false}; ///< also give grain to brushes that have no texture of their own

    qreal shadow {0.0};    ///< visibility of the valleys on canvas, 0 .. 1
    qreal highlight {0.0}; ///< visibility of the lit edges on canvas, 0 .. 1
    bool includeInExport {false}; ///< whether exported images show the visible paper

    bool isValid() const { return !imageData.isEmpty(); }
    bool isActive() const { return enabled && isValid(); }
    bool isVisible() const { return isActive() && (shadow > 0.0 || highlight > 0.0); }

    KRITAUI_EXPORT friend bool operator==(const KisStudioPaper &lhs, const KisStudioPaper &rhs);

    QByteArray toByteArray() const;
    static KisStudioPaper fromByteArray(const QByteArray &data);

    /// The paper of the document, invalid if it has none
    static KisStudioPaper forImage(KisImageSP image);
    /// Set the paper of the document; an invalid paper removes it
    static void setForImage(KisImageSP image, const KisStudioPaper &paper);

    /// The colour of the sheet itself, invalid if the image file doesn't name one
    QColor color() const;

    /// Height map, rotated but not scaled (the way brushes get it)
    QImage heightMap() const;

    /**
     * What the paper looks like on the canvas: a seamless tile of
     * semi-transparent black and white, in image pixels multiplied by
     * \p zoom. It lines up exactly with the grain the brushes paint.
     */
    QImage visibleTile(qreal zoom = 1.0) const;

    /**
     * Make a brush preset, already cloned for a stroke, draw on the paper of
     * \p image. Does nothing when there is no active paper or when the brush
     * uses its texture for something other than grain.
     */
    static void applyToPreset(KisImageSP image, KisPaintOpPresetSP preset);

    /**
     * Give the picture a background in the colour of the paper, as one step
     * that can be undone. A bottom layer without any drawing is recoloured,
     * otherwise a new layer goes below everything.
     *
     * Returns false when nothing was done, because the paper has no colour.
     */
    static bool colorBackground(KisImageSP image);

    /**
     * Add the visible paper to \p image as a real layer on top of everything,
     * for exporting. Returns false when there is nothing to add.
     */
    static bool addToImageForExport(KisImageSP image);
};

#endif // KISSTUDIOPAPER_H

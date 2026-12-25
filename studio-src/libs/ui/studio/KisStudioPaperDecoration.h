/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISSTUDIOPAPERDECORATION_H
#define KISSTUDIOPAPERDECORATION_H

#include <QPixmap>

#include "KisStudioPaper.h"
#include "canvas/kis_canvas_decoration.h"

/**
 * Shows the paper of the document over the canvas. The picture itself stays
 * clean: colour picking, filling and saving never see it.
 */
class KRITAUI_EXPORT KisStudioPaperDecoration : public KisCanvasDecoration
{
    Q_OBJECT
public:
    KisStudioPaperDecoration(QPointer<KisView> parent);

    static const QString decorationId;

    /// Make sure the canvas shows its paper; safe to call repeatedly
    static void ensureOnCanvas(KisCanvas2 *canvas);

protected:
    void drawDecoration(QPainter &gc, const QRectF &updateArea, const KisCoordinatesConverter *converter,
                        KisCanvas2 *canvas) override;

private Q_SLOTS:
    void slotPaperChanged(KisImageSP image);

private:
    KisStudioPaper m_tilePaper;
    qreal m_tileZoom {0.0};
    QPixmap m_tile;
    QSizeF m_tileSizeInImage;
};

#endif // KISSTUDIOPAPERDECORATION_H

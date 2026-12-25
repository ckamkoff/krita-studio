/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisStudioPaperDecoration.h"

#include "KisStudioNotifier.h"

#include <QPainter>
#include <QtMath>

#include <KisView.h>
#include <KoUnit.h>
#include <kis_canvas2.h>
#include <kis_coordinates_converter.h>
#include <kis_image.h>

const QString KisStudioPaperDecoration::decorationId = QStringLiteral("studio-paper");

KisStudioPaperDecoration::KisStudioPaperDecoration(QPointer<KisView> parent)
    : KisCanvasDecoration(decorationId, parent)
{
    // right above the picture, below grids, guides, assistants and selections
    setPriority(-10);
    setVisible(true);
    connect(KisStudioNotifier::instance(), &KisStudioNotifier::sigPaperChanged, this,
            &KisStudioPaperDecoration::slotPaperChanged);
}

void KisStudioPaperDecoration::ensureOnCanvas(KisCanvas2 *canvas)
{
    if (canvas && canvas->imageView() && !canvas->decoration(decorationId)) {
        canvas->addDecoration(new KisStudioPaperDecoration(canvas->imageView()));
    }
}

void KisStudioPaperDecoration::slotPaperChanged(KisImageSP image)
{
    if (view() && view()->canvasBase() && KisImageSP(view()->image()) == image) {
        view()->canvasBase()->updateCanvas();
    }
}

void KisStudioPaperDecoration::drawDecoration(QPainter &gc, const QRectF &updateArea,
                                              const KisCoordinatesConverter *converter, KisCanvas2 *canvas)
{
    const KisStudioPaper paper = KisStudioPaper::forImage(canvas->image());
    if (!paper.isVisible()) return;

    // The canvas is drawn in real pixels on high-density screens
    const qreal pixelRatio = gc.device()->devicePixelRatioF();
    const QTransform transform = converter->imageToWidgetTransform();
    const qreal zoom = KoUnit::approxTransformScale(transform) * pixelRatio;

    // Prepare the tile at full, half, quarter... size, whichever is the
    // closest one that isn't smaller than needed. Shrinking the full tile on
    // the fly would make the grain shimmer while zooming.
    qreal tileZoom = 1.0;
    while (tileZoom > 1.0 / 64 && zoom <= tileZoom / 2) tileZoom /= 2;

    if (m_tile.isNull() || !qFuzzyCompare(tileZoom, m_tileZoom) || !(m_tilePaper == paper)) {
        const QImage fullSize = paper.heightMap();
        if (fullSize.isNull()) return;
        m_tile = QPixmap::fromImage(paper.visibleTile(tileZoom));
        m_tileZoom = tileZoom;
        m_tilePaper = paper;
        m_tileSizeInImage = QSizeF(qRound(fullSize.width() * paper.scale), qRound(fullSize.height() * paper.scale));
    }

    const QRectF imageRect = converter->imageRectInImagePixels();
    const QRectF area = converter->documentToImage(updateArea).adjusted(-1, -1, 1, 1) & imageRect;
    if (area.isEmpty()) return;

    QBrush brush(m_tile);
    brush.setTransform(QTransform::fromScale(m_tileSizeInImage.width() / m_tile.width(),
                                             m_tileSizeInImage.height() / m_tile.height()));
    gc.save();
    gc.setTransform(transform);
    gc.setRenderHint(QPainter::Antialiasing, false);
    gc.setRenderHint(QPainter::SmoothPixmapTransform, zoom < 4.0);
    gc.fillRect(area, brush);
    gc.restore();
}

/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisStudioPaper.h"

#include "KisStudioNotifier.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDataStream>
#include <QGlobalStatic>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QRegularExpression>
#include <QTransform>

#include <klocalizedstring.h>

#include <KisLocalStrokeResources.h>
#include <KoColorSpaceRegistry.h>
#include <KoCompositeOpRegistry.h>
#include <KoPattern.h>
#include <KoResourceCacheInterface.h>
#include <brushengine/kis_paintop_preset.h>
#include <brushengine/kis_paintop_settings.h>
#include <commands/kis_image_layer_add_command.h>
#include <commands_new/kis_transaction_based_command.h>
#include <kis_algebra_2d.h>
#include <kis_annotation.h>
#include <kis_fill_painter.h>
#include <kis_image.h>
#include <kis_group_layer.h>
#include <kis_paint_device.h>
#include <kis_paint_layer.h>
#include <kis_processing_applicator.h>
#include <kis_sequential_iterator.h>
#include <kis_transaction.h>

#include <cstring>

namespace
{
const QString annotationType = QStringLiteral("krita_studio_paper");
const quint32 formatMagic = 0x4b535050; // KSPP

/**
 * The last used paper in its decoded form. Decoding takes tens of
 * milliseconds, and it is needed at the start of every stroke.
 */
struct DecodedPaper {
    QByteArray imageData;
    int rotation {0};
    QImage heightMap;
    QColor color;
    KoPatternSP pattern;
};

struct ParsedAnnotation {
    QByteArray data;
    KisStudioPaper paper;
};

// All of this is used from the GUI thread only: strokes take their snapshot
// of resources there, and so do canvas decorations and the start of saving.
Q_GLOBAL_STATIC(DecodedPaper, s_decoded)
Q_GLOBAL_STATIC(ParsedAnnotation, s_parsed)

/// The same shared buffer nearly always, so don't read through a megabyte to find out
bool sameBytes(const QByteArray &a, const QByteArray &b)
{
    return a.size() == b.size() && (a.constData() == b.constData() || a == b);
}

QImage scaledLikeTexture(const QImage &image, qreal scale)
{
    // Must match KisTextureMaskInfo::recalculateMask(), or the visible grain
    // would drift away from the painted one
    if (qFuzzyCompare(scale, 1.0)) return image;
    QTransform tf;
    tf.scale(scale, scale);
    const QRect rc = KisAlgebra2D::ensureRectNotSmaller(tf.mapRect(image.rect()), QSize(2, 2));
    return image.scaled(rc.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

const DecodedPaper &decode(const KisStudioPaper &paper)
{
    DecodedPaper *cache = s_decoded;
    if (sameBytes(cache->imageData, paper.imageData) && cache->rotation == paper.rotation && !cache->heightMap.isNull()) {
        return *cache;
    }

    QImage image = QImage::fromData(paper.imageData);
    // A text entry in the PNG file, for example "#c9a878". Papers of the user don't have it.
    cache->color = QColor(image.text(QStringLiteral("studio-color")));
    if (!image.isNull()) {
        image = image.convertToFormat(QImage::Format_Grayscale8);
        if (paper.rotation) {
            image = image.transformed(QTransform().rotate(paper.rotation));
        }
    }
    cache->imageData = paper.imageData;
    cache->rotation = paper.rotation;
    cache->heightMap = image;
    cache->pattern.clear();

    if (!image.isNull()) {
        QCryptographicHash hash(QCryptographicHash::Md5);
        hash.addData(paper.imageData);
        hash.addData(QByteArray::number(paper.rotation));
        const QString md5 = hash.result().toHex();
        cache->pattern.reset(new KoPattern(image.convertToFormat(QImage::Format_ARGB32),
                                           QStringLiteral("Studio paper"),
                                           QStringLiteral("studio-paper-%1.png").arg(md5)));
        cache->pattern->setMD5Sum(md5);
    }
    return *cache;
}

/**
 * Pencils, chalks and the like. Many of them have no texture of their own,
 * but a tip made from an image or a second, masking brush. Smooth pens and
 * airbrushes have a generated tip, and so do a few pencils, which only their
 * name gives away.
 */
bool isDryBrush(const KisPaintOpPresetSP &preset)
{
    static const QRegularExpression dryNames("pencil|graphite|chalk|charcoal|pastel|crayon|conte",
                                             QRegularExpression::CaseInsensitiveOption);
    const KisPaintOpSettingsSP settings = preset->settings();
    return preset->name().contains(dryNames) || settings->getBool("MaskingBrush/Enabled", false)
        || !settings->getString("brush_definition").contains(QLatin1String("auto_brush"));
}
}

bool operator==(const KisStudioPaper &lhs, const KisStudioPaper &rhs)
{
    return lhs.enabled == rhs.enabled && lhs.name == rhs.name && sameBytes(lhs.imageData, rhs.imageData)
        && qFuzzyCompare(1.0 + lhs.scale, 1.0 + rhs.scale) && lhs.rotation == rhs.rotation
        && qFuzzyCompare(1.0 + lhs.tooth, 1.0 + rhs.tooth) && lhs.allBrushes == rhs.allBrushes
        && qFuzzyCompare(1.0 + lhs.shadow, 1.0 + rhs.shadow)
        && qFuzzyCompare(1.0 + lhs.highlight, 1.0 + rhs.highlight) && lhs.includeInExport == rhs.includeInExport;
}

QByteArray KisStudioPaper::toByteArray() const
{
    const QJsonObject settings {{"enabled", enabled},
                                {"name", name},
                                {"scale", scale},
                                {"rotation", rotation},
                                {"tooth", tooth},
                                {"allBrushes", allBrushes},
                                {"shadow", shadow},
                                {"highlight", highlight},
                                {"includeInExport", includeInExport}};
    QByteArray result;
    QDataStream stream(&result, QIODevice::WriteOnly);
    stream.setVersion(QDataStream::Qt_5_12);
    stream << formatMagic << quint32(1) << QJsonDocument(settings).toJson(QJsonDocument::Compact) << imageData;
    return result;
}

KisStudioPaper KisStudioPaper::fromByteArray(const QByteArray &data)
{
    KisStudioPaper paper;
    QDataStream stream(data);
    stream.setVersion(QDataStream::Qt_5_12);
    quint32 magic = 0, version = 0;
    QByteArray json;
    stream >> magic >> version;
    if (magic != formatMagic || version != 1) return paper;
    stream >> json >> paper.imageData;
    if (stream.status() != QDataStream::Ok) return KisStudioPaper();

    const QJsonObject settings = QJsonDocument::fromJson(json).object();
    paper.enabled = settings["enabled"].toBool(true);
    paper.name = settings["name"].toString();
    paper.scale = qBound(0.1, settings["scale"].toDouble(1.0), 4.0);
    paper.rotation = ((settings["rotation"].toInt() / 90) % 4 + 4) % 4 * 90;
    paper.tooth = qBound(0.0, settings["tooth"].toDouble(1.0), 2.0);
    paper.allBrushes = settings["allBrushes"].toBool();
    paper.shadow = qBound(0.0, settings["shadow"].toDouble(), 1.0);
    paper.highlight = qBound(0.0, settings["highlight"].toDouble(), 1.0);
    paper.includeInExport = settings["includeInExport"].toBool();
    return paper;
}

KisStudioPaper KisStudioPaper::forImage(KisImageSP image)
{
    if (!image) return KisStudioPaper();
    const KisAnnotationSP annotation = image->annotation(annotationType);
    if (!annotation) return KisStudioPaper();

    if (s_parsed->data.isEmpty() || !sameBytes(s_parsed->data, annotation->annotation())) {
        s_parsed->data = annotation->annotation();
        s_parsed->paper = fromByteArray(s_parsed->data);
    }
    return s_parsed->paper;
}

void KisStudioPaper::setForImage(KisImageSP image, const KisStudioPaper &paper)
{
    if (!image || forImage(image) == paper) return;

    if (paper.isValid()) {
        image->addAnnotation(new KisAnnotation(annotationType, i18n("Paper"), paper.toByteArray()));
    } else {
        image->removeAnnotation(annotationType);
    }
    image->setModifiedWithoutUndo();
    Q_EMIT KisStudioNotifier::instance()->sigPaperChanged(image);
}

QColor KisStudioPaper::color() const
{
    return decode(*this).color;
}

QImage KisStudioPaper::heightMap() const
{
    return decode(*this).heightMap;
}

QImage KisStudioPaper::visibleTile(qreal zoom) const
{
    const QImage height = scaledLikeTexture(scaledLikeTexture(heightMap(), scale), zoom)
                              .convertToFormat(QImage::Format_Grayscale8);
    if (height.isNull()) return QImage();

    const int w = height.width();
    const int h = height.height();
    QImage tile(w, h, QImage::Format_ARGB32_Premultiplied);

    // Light falls from the top left: edges facing it are lit, edges facing
    // away and deep valleys are in shadow. Black at alpha A darkens exactly
    // like a Multiply layer of grey 1-A.
    for (int y = 0; y < h; y++) {
        const uchar *above = height.constScanLine((y + h - 1) % h);
        const uchar *row = height.constScanLine(y);
        const uchar *below = height.constScanLine((y + 1) % h);
        QRgb *dst = reinterpret_cast<QRgb *>(tile.scanLine(y));
        for (int x = 0; x < w; x++) {
            const int slope = below[(x + 1) % w] - above[(x + w - 1) % w];
            const qreal light = 0.6 * slope / 255.0 + 0.35 * (row[x] - 128) / 255.0;
            if (light < 0) {
                dst[x] = qRgba(0, 0, 0, qRound(255 * qMin(1.0, -light * shadow)));
            } else {
                const int a = qRound(255 * qMin(1.0, light * highlight));
                dst[x] = qRgba(a, a, a, a);
            }
        }
    }
    return tile;
}

void KisStudioPaper::applyToPreset(KisImageSP image, KisPaintOpPresetSP preset)
{
    if (!image || !preset || !preset->settings()) return;
    const KisStudioPaper paper = forImage(image);
    if (!paper.isActive()) return;

    KisPaintOpSettingsSP settings = preset->settings();

    // Tools that bring their own surface, or none on purpose. Paint and ink
    // also come with image tips, so the tip alone doesn't tell.
    if (settings->getBool("Studio/OwnTexture", false)) return;

    // Order of KisTextureOptionData::TexturingMode, which lives in a plugin library
    enum Mode { Multiply = 0, Subtract = 1, Lightness = 2, Gradient = 3, Height = 12, LinearHeightPhotoshop = 15 };

    const bool textured = settings->getBool("Texture/Pattern/Enabled", false);
    int mode = settings->getInt("Texture/Pattern/TexturingMode", Multiply);

    if (textured) {
        // These two colour the stroke (thick paint, gradient maps): not grain
        if (mode == Lightness || mode == Gradient) return;
    } else {
        const QString engine = preset->paintOp().id();
        if (engine != "paintbrush" && engine != "colorsmudge") return;
        if (!paper.allBrushes && !isDryBrush(preset)) return;
        if (settings->getString("CompositeOp") == COMPOSITE_ERASE || settings->getBool("EraserMode", false)) return;
    }

    const DecodedPaper &decoded = decode(paper);
    if (!decoded.pattern) return;

    // Changing any property drops the prepared brush tip, which doesn't
    // depend on the texture. Keep it, or big brushes would start late.
    const KoResourceCacheInterfaceSP cache = settings->resourceCacheInterface();

    if (!textured) {
        // Pressure decides how far the brush reaches down into the paper: a
        // light touch only catches the high points, a heavy one fills all but
        // the deepest valleys. Multiply can't do that, because the dabs of a
        // stroke overlap and soon fill everything.
        //
        // Tips made from an image are faint in places already. The second
        // variant thins them out there instead of losing them altogether.
        const bool dry = isDryBrush(preset);
        const QString reach = dry ? QStringLiteral("0,0.04;0.5,0.08;1,0.14;") : QStringLiteral("0,0.1;0.5,0.22;1,0.36;");
        mode = dry ? LinearHeightPhotoshop : Height;
        settings->setProperty("Texture/Pattern/Enabled", true);
        settings->setProperty("Texture/Pattern/TexturingMode", mode);
        settings->setProperty("Texture/Pattern/UseSoftTexturing", false);
        settings->setProperty("PressureTexture/Strength/", true);
        settings->setProperty("Texture/Strength/Value", 1.0);
        settings->setProperty("Texture/Strength/UseCurve", true);
        settings->setProperty("Texture/Strength/UseSameCurve", true);
        settings->setProperty("Texture/Strength/commonCurve", reach);
        settings->setProperty("Texture/Strength/Sensor",
                              QStringLiteral("<!DOCTYPE params><params id=\"pressure\"><curve>%1</curve></params>").arg(reach));
    }

    // Subtract and the four height modes keep paint where the texture is
    // dark, all others where it is light. High points must catch paint in both.
    const bool darkKeepsPaint = mode == Subtract || mode >= Height;

    const QByteArray md5 = decoded.pattern->md5Sum().toLatin1();
    settings->setProperty("Texture/Pattern/Pattern", QString());
    settings->setProperty("Texture/Pattern/PatternMD5", QString::fromLatin1(QByteArray::fromHex(md5).toBase64()));
    settings->setProperty("Texture/Pattern/PatternMD5Sum", decoded.pattern->md5Sum());
    settings->setProperty("Texture/Pattern/PatternFileName", decoded.pattern->filename());
    settings->setProperty("Texture/Pattern/Name", decoded.pattern->name());
    settings->setProperty("Texture/Pattern/Scale", paper.scale);
    settings->setProperty("Texture/Pattern/Brightness", 0.0);
    settings->setProperty("Texture/Pattern/Contrast", paper.tooth);
    settings->setProperty("Texture/Pattern/NeutralPoint", 0.5);
    settings->setProperty("Texture/Pattern/CutoffPolicy", 0);
    settings->setProperty("Texture/Pattern/Invert", darkKeepsPaint);
    // The paper lies still under the brush
    settings->setProperty("Texture/Pattern/OffsetX", 0);
    settings->setProperty("Texture/Pattern/OffsetY", 0);
    settings->setProperty("Texture/Pattern/isRandomOffsetX", false);
    settings->setProperty("Texture/Pattern/isRandomOffsetY", false);

    QList<KoResourceSP> resources;
    if (auto local = settings->resourcesInterface().dynamicCast<KisLocalStrokeResources>()) {
        resources = local->resources();
    }
    resources << decoded.pattern;
    settings->setResourcesInterface(QSharedPointer<KisLocalStrokeResources>::create(resources));
    settings->setResourceCacheInterface(cache);
}

namespace
{
/// Whether the layer is one opaque colour everywhere, like the background of a new picture
bool isPlain(KisPaintDeviceSP device, const QRect &bounds)
{
    KoColor first = device->defaultPixel();
    const QRect painted = device->nonDefaultPixelArea() & bounds;
    if (!painted.isEmpty()) {
        if (painted != bounds) return false;
        first = device->pixel(bounds.topLeft());
        KisSequentialConstIterator it(device, bounds);
        const int size = device->pixelSize();
        while (it.nextPixel()) {
            if (memcmp(it.oldRawData(), first.data(), size) != 0) return false;
        }
    }
    return first.opacityU8() == OPACITY_OPAQUE_U8;
}

struct FillLayerCommand : public KisTransactionBasedCommand {
    FillLayerCommand(KisPaintDeviceSP device, const KoColor &color)
        : m_device(device)
        , m_color(color)
    {
    }
    KUndo2Command *paint() override
    {
        KisTransaction transaction(m_device);
        m_device->clear();
        m_device->setDefaultPixel(m_color);
        return transaction.endAndTake();
    }
    KisPaintDeviceSP m_device;
    KoColor m_color;
};
}

bool KisStudioPaper::colorBackground(KisImageSP image)
{
    const KisStudioPaper paper = forImage(image);
    if (!paper.isValid() || !paper.color().isValid()) return false;

    KisNodeSP bottom = image->root()->firstChild();
    while (bottom && !bottom->inherits("KisLayer")) bottom = bottom->nextSibling();
    KisPaintLayerSP layer = qobject_cast<KisPaintLayer *>(bottom.data());

    image->waitForDone();
    const bool recolor = layer && !layer->isAnimated() && isPlain(layer->paintDevice(), image->bounds());

    // With a node, the applicator repaints that node and holds back everybody else's updates, also those of the added layer
    KisProcessingApplicator applicator(image, recolor ? KisNodeSP(layer) : KisNodeSP(), KisProcessingApplicator::NONE,
                                       KisImageSignalVector(), kundo2_i18n("Paper Color"));
    if (recolor) {
        applicator.applyCommand(new FillLayerCommand(layer->paintDevice(), KoColor(paper.color(), layer->paintDevice()->colorSpace())));
    } else {
        layer = new KisPaintLayer(image, i18n("Paper color"), OPACITY_OPAQUE_U8, image->colorSpace());
        layer->paintDevice()->setDefaultPixel(KoColor(paper.color(), image->colorSpace()));
        applicator.applyCommand(new KisImageLayerAddCommand(image, layer, image->root(), KisNodeSP(),
                                                            KisImageLayerAddCommand::DoRedoUpdates
                                                                | KisImageLayerAddCommand::DoUndoUpdates
                                                                | KisImageLayerAddCommand::DontActivateOnAddition));
    }
    applicator.end();
    return true;
}

bool KisStudioPaper::addToImageForExport(KisImageSP image)
{
    const KisStudioPaper paper = forImage(image);
    if (!paper.isVisible() || !paper.includeInExport) return false;

    const QImage tile = paper.visibleTile();
    if (tile.isNull()) return false;

    KisPaintDeviceSP tileDevice = new KisPaintDevice(KoColorSpaceRegistry::instance()->rgb8());
    tileDevice->convertFromQImage(tile, nullptr);
    tileDevice->convertTo(image->colorSpace());

    KisPaintLayerSP layer = new KisPaintLayer(image, i18n("Paper"), OPACITY_OPAQUE_U8, image->colorSpace());
    // Transparent parts of the picture stay transparent
    layer->disableAlphaChannel(true);

    KisFillPainter painter(layer->paintDevice());
    painter.setCompositeOpId(COMPOSITE_COPY);
    painter.fillRect(image->bounds(), tileDevice, tile.rect());
    painter.end();

    image->addNode(layer, image->rootLayer());
    layer->setDirty(image->bounds());
    return true;
}

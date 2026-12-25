/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *  SPDX-FileCopyrightText: 2026 Javad Hamidi (meaning of Procreate's settings, grain compensation)
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *
 * What Procreate's settings mean and how grain has to be compensated for
 * overlapping dabs was worked out by the brush-converters project,
 * https://github.com/sandyseacastle/brush-converters, which has this licence:
 *
 * SPDX-License-Identifier: MIT
 *
 * The scales of size, spacing and grain follow measurements against
 * Procreate's own previews, published in the notes of
 * https://github.com/laffan/carnet. The scale of the jitter comes from
 * https://github.com/keimbio/Spectator (MIT).
 */
#include "KisStudioProcreateConverter.h"

#include <QCryptographicHash>
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QPainter>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtMath>

#include <algorithm>
#include <array>
#include <functional>

#include <klocalizedstring.h>

#include <KisGlobalResourcesInterface.h>
#include <KisResourceModel.h>
#include <KisResourceTypes.h>
#include <KoCompositeOpRegistry.h>
#include <brushengine/KisPaintopSettingsIds.h>
#include <brushengine/kis_paintop_registry.h>
#include <brushengine/kis_paintop_settings.h>

#include "KisStudioProcreateReader.h"

namespace
{
/// Pixels per 1.0 of Procreate's size limits. Not documented, but measured.
constexpr qreal SizeUnit = 530.0;
constexpr qreal MaxSize = 1000.0;
/// Closer dabs only cost speed
constexpr qreal MinSpacing = 0.03;
/// Bigger tips cost memory and speed on a tablet without looking better
constexpr int MaxTipSide = 512;
constexpr int MaxGrainSide = 1024;

QString number(qreal value)
{
    return QString::number(value, 'g', 6);
}

using Curve = QVector<QPointF>;

struct Sensor {
    QString id;
    Curve curve;
    QString attributes;
};

QString curveText(const Curve &curve)
{
    QString text;
    for (const QPointF &p : curve) {
        text += number(qBound(0.0, p.x(), 1.0)) + ',' + number(qBound(0.0, p.y(), 1.0)) + ';';
    }
    return text;
}

QString sensorXml(const QVector<Sensor> &sensors)
{
    auto element = [](const QString &tag, const Sensor &sensor) {
        return QString("<%1 id=\"%2\"%3><curve>%4</curve></%1>")
            .arg(tag, sensor.id, sensor.attributes,
                 curveText(sensor.curve.isEmpty() ? Curve {{0, 0}, {1, 1}} : sensor.curve));
    };
    if (sensors.isEmpty()) return "<!DOCTYPE params><params id=\"pressure\"/>";
    if (sensors.size() == 1) return "<!DOCTYPE params>" + element("params", sensors.first());
    QString text = "<!DOCTYPE params><params id=\"sensorslist\">";
    for (const Sensor &sensor : sensors) text += element("ChildSensor", sensor);
    return text + "</params>";
}

/// Opacity and flow can't be switched off, only their dynamics
bool alwaysOn(const QString &option)
{
    return option == "Opacity" || option == "Flow";
}

void setOption(KisPaintOpSettingsSP settings, const QString &option, const QVector<Sensor> &sensors, qreal value = 1.0)
{
    if (!alwaysOn(option)) settings->setProperty("Pressure" + option, true);
    settings->setProperty(option + "Sensor", sensorXml(sensors));
    settings->setProperty(option + "UseCurve", !sensors.isEmpty());
    settings->setProperty(option + "UseSameCurve", false);
    settings->setProperty(option + "Value", value);
}

void setDefaults(KisPaintOpSettingsSP settings)
{
    for (const char *name : {"Size", "Opacity", "Flow", "Rotation", "Ratio", "Scatter", "Spacing", "Softness",
                             "Sharpness", "Mirror", "Darken", "Mix", "h", "s", "v", "Rate"}) {
        const QString option = name;
        if (!alwaysOn(option)) settings->setProperty("Pressure" + option, false);
        settings->setProperty(option + "Sensor", sensorXml({}));
        settings->setProperty(option + "UseCurve", false);
        settings->setProperty(option + "UseSameCurve", true);
        settings->setProperty(option + "Value", 1.0);
        settings->setProperty(option + "curveMode", 0);
    }
    settings->setProperty("CompositeOp", "normal");
    settings->setProperty("EraserMode", false);
    settings->setProperty("ColorSource/Type", "plain");
    settings->setProperty("PaintOpAction", 2); // build up within a stroke
    settings->setProperty("PaintOpSettings/isAirbrushing", false);
    settings->setProperty("Scattering/AxisX", true);
    settings->setProperty("Scattering/AxisY", true);
    settings->setProperty("HorizontalMirrorEnabled", false);
    settings->setProperty("VerticalMirrorEnabled", false);
    settings->setProperty("Texture/Pattern/Enabled", false);
    settings->setProperty("MaskingBrush/Enabled", false);
    settings->setProperty("KisPrecisionOption/precisionLevel", 5);
    settings->setProperty("KisPrecisionOption/AutoPrecisionEnabled", true);
    settings->setProperty("KisPrecisionOption/DeltaValue", 15.0);
    settings->setProperty("KisPrecisionOption/SizeToStartFrom", 10.0);
}

/// Procreate stores curves as texts like "{0.25, 0.5}"
Curve parseCurve(const QVariant &value)
{
    static const QRegularExpression pattern("\\{\\s*([-\\d.e+]+)\\s*,\\s*([-\\d.e+]+)\\s*\\}",
                                            QRegularExpression::CaseInsensitiveOption);
    Curve curve;
    for (const QVariant &point : value.toList()) {
        const QRegularExpressionMatch match = pattern.match(point.toString());
        if (match.hasMatch()) curve << QPointF(match.captured(1).toDouble(), match.captured(2).toDouble());
    }
    std::sort(curve.begin(), curve.end(), [](const QPointF &a, const QPointF &b) { return a.x() < b.x(); });
    return curve.size() >= 2 ? curve : Curve {{0, 0}, {1, 1}};
}

/// An effect of strength \p amount: 0 leaves the value alone, 1 lets the curve take it down to
/// zero, -1 turns the curve upside down
Curve weakened(Curve curve, qreal amount)
{
    for (QPointF &p : curve) p.setY(amount < 0 ? 1.0 + amount * p.y() : 1.0 - amount + amount * p.y());
    return curve;
}

Curve speedCurve(qreal amount)
{
    return amount < 0 ? Curve {{0, 1}, {1, 1 + amount}} : Curve {{0, 1 - amount}, {1, 1}};
}

/// Grey image, 255 where Procreate paints: white and opaque
QImage paintMask(const QImage &source, bool inverted, int maxSide)
{
    QImage image = source;
    if (qMax(image.width(), image.height()) > maxSide) {
        image = image.scaled(maxSide, maxSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    image = image.convertToFormat(QImage::Format_ARGB32);
    QImage result(image.size(), QImage::Format_Grayscale8);
    for (int y = 0; y < image.height(); y++) {
        const QRgb *in = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        uchar *out = result.scanLine(y);
        for (int x = 0; x < image.width(); x++) {
            const int value = qGray(in[x]) * qAlpha(in[x]) / 255;
            out[x] = uchar(inverted ? 255 - value : value);
        }
    }
    return result;
}

bool isBlank(const QImage &mask)
{
    for (int y = 0; y < mask.height(); y++) {
        const uchar *line = mask.constScanLine(y);
        for (int x = 0; x < mask.width(); x++) {
            if (line[x] > 8) return false;
        }
    }
    return true;
}

struct Grain {
    qreal brightness;
    qreal contrast;
};

/**
 * Procreate grains the finished stroke, Krita every dab, and overlapping dabs
 * fill the grain in again. Subtract mode with raised contrast keeps it; this
 * finds the brightness at which the stroke lets through as much paint on
 * average as in Procreate.
 */
Grain compensateGrain(const QImage &grain, qreal depth, qreal brightness, qreal contrast, qreal spacing)
{
    std::array<qreal, 256> share {};
    const qreal unit = 1.0 / (qreal(grain.width()) * grain.height());
    for (int y = 0; y < grain.height(); y++) {
        const uchar *line = grain.constScanLine(y);
        for (int x = 0; x < grain.width(); x++) share[line[x]] += unit;
    }
    auto average = [&share](std::function<qreal(qreal)> f) {
        qreal sum = 0;
        for (int i = 0; i < 256; i++) sum += share[i] * f(i / 255.0);
        return sum;
    };

    const qreal target = average([&](qreal g) {
        return 1 - depth * (1 - qBound(0.0, (g + brightness - 0.5) * (1 + contrast) + 0.5, 1.0));
    });
    constexpr qreal KritaContrast = 2.0;
    const qreal overlap = qBound(1.0, 0.6 / std::sqrt(spacing), 6.0);
    auto solve = [&](qreal goal) {
        qreal low = -1, high = 1;
        for (int i = 0; i < 24; i++) {
            const qreal middle = (low + high) / 2;
            const qreal coverage = average([&](qreal g) {
                const qreal left = qBound(0.0, (g - middle - 0.5) * KritaContrast + 0.5, 1.0);
                return 1 - std::pow(1 - left, overlap);
            });
            (coverage > goal ? low : high) = middle;
        }
        return (low + high) / 2;
    };
    // A black and white grain meets the target over a range: take its middle
    return {(solve(target + 0.01) + solve(target - 0.01)) / 2, KritaContrast};
}

QString fileNameFor(const QString &name)
{
    QString result = name;
    result.replace(QRegularExpression("[^\\w\\- ]", QRegularExpression::UseUnicodePropertiesOption), "_");
    result = result.simplified().replace(' ', '_').left(60);
    return result.isEmpty() ? "brush" : result;
}

/// Add an image to the user's brush tips or patterns, once
KoResourceSP addImage(const QString &type, const QImage &image, const QString &name)
{
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    const QString hash = QCryptographicHash::hash(data, QCryptographicHash::Md5).toHex();
    const QString fileName = QString("%1_%2.png").arg(fileNameFor(name), hash.left(8));

    KisResourceModel model(type);
    for (const KoResourceSP &existing : model.resourcesForFilename(fileName)) {
        if (existing->md5Sum() == hash) return existing;
    }
    QTemporaryDir directory;
    QFile file(directory.filePath(fileName));
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size()) return KoResourceSP();
    file.close();
    return model.importResourceFile(file.fileName(), false);
}

/// The picture in the brush list: a stroke with the brush's own tip
QImage preview(const QImage &tip, qreal spacing, qreal angle, bool followStroke, qreal hardness)
{
    constexpr int Side = 200;
    constexpr int DabSide = 46;
    QImage dab(DabSide, DabSide, QImage::Format_ARGB32_Premultiplied);
    dab.fill(Qt::transparent);
    const QColor ink(35, 35, 45);
    if (tip.isNull()) {
        QPainter painter(&dab);
        painter.setRenderHint(QPainter::Antialiasing);
        QRadialGradient gradient(dab.rect().center(), DabSide / 2.0);
        gradient.setColorAt(0, ink);
        gradient.setColorAt(qBound(0.0, hardness, 0.98), ink);
        gradient.setColorAt(1, Qt::transparent);
        painter.setPen(Qt::NoPen);
        painter.setBrush(gradient);
        painter.drawEllipse(dab.rect());
    } else {
        const QImage small = tip.scaled(DabSide, DabSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        for (int y = 0; y < small.height(); y++) {
            for (int x = 0; x < small.width(); x++) {
                const int alpha = qGray(small.pixel(x, y));
                dab.setPixel(x, y, qPremultiply(qRgba(ink.red(), ink.green(), ink.blue(), alpha)));
            }
        }
    }

    QImage image(Side, Side, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(236, 234, 229));
    QPainter painter(&image);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const qreal step = qMax(1.5, spacing * DabSide);
    for (qreal x = 34; x <= Side - 34; x += step * 0.7) {
        const qreal t = (x - 34) / (Side - 68);
        const qreal scale = 0.35 + 0.65 * std::sin(t * M_PI);
        const qreal slope = -std::cos(t * 2 * M_PI);
        painter.save();
        painter.translate(x, Side / 2.0 - 42 * std::sin(t * 2 * M_PI));
        painter.rotate(-angle + (followStroke ? qRadiansToDegrees(std::atan(slope * 1.6)) : 0.0));
        painter.scale(scale, scale);
        painter.setOpacity(0.8);
        painter.drawImage(QPointF(-DabSide / 2.0, -DabSide / 2.0), dab);
        painter.restore();
    }
    return image.convertToFormat(QImage::Format_ARGB32);
}

struct Look {
    QImage tip;
    /// As Procreate has it, without Krita's limit
    qreal size {1.0};
    qreal spacing {0.1};
    /// Degrees
    qreal angle {0.0};
    qreal hardness {1.0};
    bool followStroke {false};
};

/// Everything about one tip except its grain
bool applyTip(const KisStudioProcreateBrush &brush, KisPaintOpSettingsSP settings, Look *look, QStringList *notes,
              QString *errorMessage)
{
    auto value = [&brush](const char *key, qreal fallback) { return brush.number(key, fallback); };
    auto share = [&brush](const char *key, qreal fallback) { return qBound(0.0, brush.number(key, fallback), 1.0); };
    auto isSet = [&brush](const char *key) { return brush.number(key, 0) > 0.5; };

    // The sliders beside the canvas pick a value between the brush's limits
    const qreal minSize = value("minSize", 0), maxSize = value("maxSize", 1);
    look->size = SizeUnit * (minSize + (maxSize - minSize) * share("paintSize", 0.5));
    const qreal size = qBound(1.0, look->size, MaxSize);
    const qreal minOpacity = share("minOpacity", 0), maxOpacity = share("maxOpacity", 1);
    const qreal opacity = minOpacity + (maxOpacity - minOpacity) * share("paintOpacity", 1);
    // Kept as a power: 0.1 in the file is about a fifth of the tip's width
    const qreal spacing = qBound(MinSpacing, std::pow(qMax(0.0, value("plotSpacing", 0.1)), 2.0 / 3.0), 10.0);
    const qreal angle = qRadiansToDegrees(value("shapeAngle", 0));
    const bool azimuth = isSet("shapeAzimuth");
    const bool followStroke = !azimuth && share("shapeRotation", 0) >= 0.5;
    qreal roundness = qBound(0.01, value("shapeRoundness", 1), 1.0);
    qreal &hardness = look->hardness;
    look->spacing = spacing;
    look->angle = angle;
    look->followStroke = followStroke;

    // ------------------------------------------------------------------ tip
    QImage &tip = look->tip;
    if (!brush.shape.isNull()) {
        tip = paintMask(brush.shape, isSet("shapeInverted"), MaxTipSide);
        if (isBlank(tip)) tip = QImage();
    }
    const qreal radians = qDegreesToRadians(std::fmod(std::fmod(angle, 360.0) + 360.0, 360.0));
    if (!tip.isNull()) {
        QImage inverted = tip;
        inverted.invertPixels();
        const KoResourceSP resource = addImage(ResourceType::Brushes, inverted, brush.name + " tip");
        if (!resource) {
            *errorMessage = i18n("The brush tip couldn't be saved.");
            return false;
        }
        settings->setProperty("brush_definition",
                              QString("<Brush type=\"png_brush\" filename=\"%1\" md5sum=\"%2\" scale=\"%3\" spacing=\"%4\" "
                                      "angle=\"%5\" useAutoSpacing=\"0\" autoSpacingCoeff=\"1\" BrushVersion=\"2\"/>")
                                  .arg(resource->filename().toHtmlEscaped(), resource->md5Sum(),
                                       number(size / tip.width()), number(spacing), number(radians)));
        settings->setProperty("requiredBrushFile", resource->filename());
        settings->setProperty("requiredBrushFilesList", resource->filename());
    } else {
        const QString builtIn = brush.values.value("bundledShapePath").toString();
        if (builtIn.contains("soft", Qt::CaseInsensitive) || builtIn.contains("air", Qt::CaseInsensitive)) {
            hardness = 0.3;
        } else if (builtIn.contains("oval", Qt::CaseInsensitive)) {
            roundness *= 0.5;
        } else if (!builtIn.isEmpty()
                   && !builtIn.contains(QRegularExpression("hard|point|round|circle", QRegularExpression::CaseInsensitiveOption))) {
            *notes << i18n("uses a tip that only exists inside Procreate; a round one replaces it");
        }
        settings->setProperty("brush_definition",
                              QString("<Brush type=\"auto_brush\" spacing=\"%1\" angle=\"%2\" randomness=\"0\" density=\"1\" "
                                      "useAutoSpacing=\"0\" autoSpacingCoeff=\"1\" BrushVersion=\"2\"><MaskGenerator "
                                      "diameter=\"%3\" ratio=\"1\" hfade=\"%4\" vfade=\"%4\" spikes=\"2\" "
                                      "antialiasEdges=\"1\" type=\"circle\" id=\"default\"/></Brush>")
                                  .arg(number(spacing), number(radians), number(size), number(hardness)));
    }

    // ------------------------------------------------------------- dynamics
    // Procreate says how thin the start of a stroke gets, but not in which
    // unit its length is. Ten brush widths at most looks about right.
    const qreal taperLength = qMax(share("pencilTaperStartLength", 0), share("taperStartLength", 0));
    const bool pencilTaper = share("pencilTaperStartLength", 0) > 0.005;
    const qreal taperSize = taperLength > 0.005 ? share(pencilTaper ? "pencilTaperSize" : "taperSize", 0) : 0;
    const qreal taperOpacity = taperLength > 0.005 ? share(pencilTaper ? "pencilTaperOpacity" : "taperOpacity", 0) : 0;
    auto taper = [&](qreal amount) {
        return Sensor {"distance", {{0, 1 - amount}, {1, 1}},
                       QString(" periodic=\"0\" length=\"%1\"").arg(qRound(qMax(10.0, taperLength * 10 * size)))};
    };

    QVector<Sensor> sizeSensors;
    const qreal pressureSize = share("dynamicsPressureSize", 0);
    if (pressureSize > 0.005) {
        sizeSensors << Sensor {"pressure",
                               weakened(parseCurve(brush.values.value("dynamicsPressureSizeCurve")), pressureSize), ""};
    }
    const qreal speedSize = qBound(-1.0, value("dynamicsSpeedSize", 0), 1.0);
    if (qAbs(speedSize) > 0.01) sizeSensors << Sensor {"speed", speedCurve(speedSize), ""};
    const qreal sizeJitter = share("dynamicsJitterSize", 0);
    if (sizeJitter > 0.01) sizeSensors << Sensor {"fuzzy", {{0, 1 - sizeJitter}, {1, 1}}, ""};
    if (taperSize > 0.01) sizeSensors << taper(taperSize);
    if (!sizeSensors.isEmpty()) setOption(settings, "Size", sizeSensors);

    QVector<Sensor> opacitySensors;
    const qreal pressureOpacity = qBound(-1.0, value("dynamicsPressureOpacity", 0), 1.0);
    if (qAbs(pressureOpacity) > 0.005) {
        opacitySensors << Sensor {
            "pressure", weakened(parseCurve(brush.values.value("dynamicsPressureOpacityCurve")), pressureOpacity), ""};
    }
    const qreal speedOpacity = qBound(-1.0, value("dynamicsSpeedOpacity", 0), 1.0);
    if (qAbs(speedOpacity) > 0.01) opacitySensors << Sensor {"speed", speedCurve(speedOpacity), ""};
    const qreal opacityJitter = share("dynamicsJitterOpacity", 0);
    if (opacityJitter > 0.01) opacitySensors << Sensor {"fuzzy", {{0, 1 - opacityJitter}, {1, 1}}, ""};
    const qreal tiltOpacity = share("dynamicsTiltOpacity", 0);
    if (tiltOpacity > 0.01) opacitySensors << Sensor {"declination", {{0, 1 - tiltOpacity}, {1, 1}}, ""};
    if (taperOpacity > 0.01) opacitySensors << taper(taperOpacity);
    setOption(settings, "Opacity", opacitySensors, opacity);
    settings->setProperty("OpacityValue", opacity);

    // Pressure works on opacity and flow separately. Within a stroke both make each dab
    // weaker in Krita, so it doesn't matter which is which.
    QVector<Sensor> flowSensors;
    const qreal pressureFlow = qBound(-1.0, value("dynamicsPressureOpacityTransfer", 0), 1.0);
    if (qAbs(pressureFlow) > 0.005) {
        const Curve curve = parseCurve(brush.values.value("dynamicsPressureTransferModulationCurve"));
        flowSensors << Sensor {"pressure", weakened(curve, pressureFlow), ""};
    }
    setOption(settings, "Flow", flowSensors, share("dynamicsGlazedFlow", 1));

    // ------------------------------------------------- rotation and scatter
    QVector<Sensor> rotation;
    if (azimuth) {
        rotation << Sensor {"ascension", {}, ""};
    } else if (followStroke) {
        rotation << Sensor {"drawingangle", {},
                            " fanCornersEnabled=\"0\" fanCornersStep=\"90\" lockedAngleMode=\"0\" angleOffset=\"0\""};
    }
    if (isSet("shapeRandomise")) rotation << Sensor {"fuzzystroke", {}, ""};
    const qreal scatter = share("shapeScatter", 0);
    if (scatter > 0.01) rotation << Sensor {"fuzzy", {{0, 0.5 - scatter / 2}, {1, 0.5 + scatter / 2}}, ""};
    if (!rotation.isEmpty()) setOption(settings, "Rotation", rotation);

    const Curve full {{0, 1}, {1, 1}};
    if (roundness < 0.999) setOption(settings, "Ratio", {{"pressure", {{0, roundness}, {1, roundness}}, ""}});
    auto distance = [](qreal stored) { return stored > 0 ? qMin(0.607 * std::pow(stored, 0.4545), 2.0) : 0.0; };
    const qreal sideways = distance(value("plotJitter", 0));
    // Older files have one value for both directions
    const qreal along = distance(value("plotJitterLongitudinal", value("plotJitter", 0)));
    if (qMax(sideways, along) > 0.01) {
        setOption(settings, "Scatter", {{"pressure", full, ""}}, qMax(sideways, along));
        settings->setProperty("Scattering/AxisX", along > 0.01);
        settings->setProperty("Scattering/AxisY", sideways > 0.01);
    }
    if (isSet("shapeFlipXJitter") || isSet("shapeFlipYJitter")) {
        setOption(settings, "Mirror", {{"fuzzy", {}, ""}});
        settings->setProperty("HorizontalMirrorEnabled", isSet("shapeFlipXJitter"));
        settings->setProperty("VerticalMirrorEnabled", isSet("shapeFlipYJitter"));
    }
    return true;
}

/// How Krita can combine two tips the way \p mode, one of Procreate's blend modes, does. Empty when it can't.
QString combineMode(int mode)
{
    switch (mode) {
    case 1: return COMPOSITE_MULT;
    case 3: return COMPOSITE_LINEAR_DODGE;
    case 7: return COMPOSITE_SUBTRACT;
    // The second tip cuts itself out of the first where that is solid
    case 5:
    case 6: return COMPOSITE_SUBTRACT;
    case 8: return COMPOSITE_LINEAR_BURN;
    case 9: return COMPOSITE_DODGE;
    case 10: return COMPOSITE_BURN;
    case 11:
    case 12: return COMPOSITE_OVERLAY;
    case 19:
    case 34: return COMPOSITE_DARKEN;
    case 20: return COMPOSITE_HARD_MIX_PHOTOSHOP;
    default: return QString();
    }
}

/// Krita's name for the second tip of a dual brush is masking brush
bool applySecondTip(const KisStudioProcreateBrush &brush, const Look &first, KisPaintOpSettingsSP settings,
                    QStringList *notes, QString *errorMessage)
{
    const int mode = qRound(brush.number("dualBlendModeExtended", brush.number("dualBlendMode", 0)));
    const QString compositeOp = combineMode(mode);
    if (compositeOp.isEmpty()) {
        // Mostly "Normal", which lays both tips side by side; Krita's second tip only shapes the first
        *notes << i18n("has a second tip that adds paint of its own, which Krita can't do; only the first is there");
        return true;
    }

    KisPaintOpSettingsSP second =
        KisPaintOpRegistry::instance()->createSettings(KoID("paintbrush"), KisGlobalResourcesInterface::instance());
    if (!second) return true;
    setDefaults(second);
    KisStudioProcreateBrush tip = *brush.second;
    tip.name = brush.name + " second";
    // One slider sets both sizes
    tip.values.insert("paintSize", brush.number("paintSize", 0.5));
    Look look;
    QStringList ignored;
    if (!applyTip(tip, second, &look, &ignored, errorMessage)) return false;
    if (!tip.grain.isNull()) *notes << i18n("the grain of its second tip is not carried over");

    settings->setPrefixedProperties(KisPaintOpUtils::MaskingBrushPresetPrefix, second);
    settings->setProperty(KisPaintOpUtils::MaskingBrushEnabledTag, true);
    settings->setProperty(KisPaintOpUtils::MaskingBrushCompositeOpTag, compositeOp);
    settings->setProperty(KisPaintOpUtils::MaskingBrushUseMasterSizeTag, true);
    settings->setProperty(KisPaintOpUtils::MaskingBrushMasterSizeCoeffTag,
                          qBound(0.01, look.size / qMax(0.5, first.size), 100.0));
    return true;
}
}

KisPaintOpPresetSP KisStudioProcreateConverter::import(const KisStudioProcreateBrush &brush, QStringList *notes,
                                                       QString *errorMessage)
{
    auto value = [&brush](const char *key, qreal fallback) { return brush.number(key, fallback); };
    auto share = [&brush](const char *key, qreal fallback) { return qBound(0.0, brush.number(key, fallback), 1.0); };
    auto isSet = [&brush](const char *key) { return brush.number(key, 0) > 0.5; };

    KisPaintOpPresetSP preset =
        KisPaintOpRegistry::instance()->defaultPreset(KoID("paintbrush"), KisGlobalResourcesInterface::instance());
    if (!preset) {
        *errorMessage = i18n("Krita's pixel brush engine is missing.");
        return KisPaintOpPresetSP();
    }
    KisPaintOpSettingsSP settings = preset->settings();
    setDefaults(settings);

    Look look;
    if (!applyTip(brush, settings, &look, notes, errorMessage)) return KisPaintOpPresetSP();
    if (brush.second && !applySecondTip(brush, look, settings, notes, errorMessage)) return KisPaintOpPresetSP();

    // ---------------------------------------------------------------- grain
    const qreal depth = share("grainDepth", 1);
    if (!brush.grain.isNull() && depth > 0.005) {
        const QImage grain = paintMask(brush.grain, isSet("textureInverted"), MaxGrainSide);
        const KoResourceSP pattern =
            addImage(ResourceType::Patterns, grain.convertToFormat(QImage::Format_RGB32), brush.name + " grain");
        if (pattern) {
            const Grain match = compensateGrain(grain, depth, qBound(-1.0, value("textureBrightness", 0), 1.0),
                                               qBound(-1.0, value("textureContrast", 0), 1.0), look.spacing);
            // A grain that lies on the paper keeps its pixels. One that moves with the brush is as
            // wide whatever its pixels, and by default grows with the brush.
            qreal width = value("textureScale", 1) * brush.grain.width() / M_SQRT2;
            if (!isSet("textureApplication")) {
                width = value("textureScale", 1) * 256 * M_SQRT2
                    * std::pow(qBound(1.0, look.size, MaxSize) / 264, 1 - share("textureZoom", 0));
            }
            const qreal scale = width / grain.width();
            settings->setProperty("Texture/Pattern/Enabled", true);
            settings->setProperty("Texture/Pattern/PatternMD5Sum", pattern->md5Sum());
            settings->setProperty("Texture/Pattern/PatternMD5",
                                  QString::fromLatin1(QByteArray::fromHex(pattern->md5Sum().toLatin1()).toBase64()));
            settings->setProperty("Texture/Pattern/PatternFileName", pattern->filename());
            settings->setProperty("Texture/Pattern/Name", pattern->name());
            settings->setProperty("Texture/Pattern/Scale", qBound(0.05, scale, 10.0));
            settings->setProperty("Texture/Pattern/Brightness", match.brightness);
            settings->setProperty("Texture/Pattern/Contrast", match.contrast);
            settings->setProperty("Texture/Pattern/NeutralPoint", 0.5);
            settings->setProperty("Texture/Pattern/CutoffPolicy", 0);
            settings->setProperty("Texture/Pattern/CutoffLeft", 0);
            settings->setProperty("Texture/Pattern/CutoffRight", 255);
            settings->setProperty("Texture/Pattern/TexturingMode", 1); // Subtract
            settings->setProperty("Texture/Pattern/Invert", true); // white paints
            settings->setProperty("Texture/Strength/Value", 1.0);
        }
    } else if (brush.grain.isNull() && depth > 0.005) {
        const QString builtIn = brush.values.value("bundledGrainPath").toString();
        if (!builtIn.isEmpty() && !builtIn.contains("blank", Qt::CaseInsensitive)) {
            *notes << i18n("uses a grain that only exists inside Procreate; pick a paper instead");
        }
    }

    if (value("dynamicsMix", 0) > 0.005) *notes << i18n("wet mixing is not carried over");
    if (value("wetEdgesAmount", 0) > 0.005) *notes << i18n("wet edges are not carried over");
    if (qRound(value("blendMode", 0)) != 0) *notes << i18n("its blend mode is not carried over");
    for (const char *key : {"dynamicsJitterHue", "dynamicsJitterStrokeHue", "dynamicsJitterSaturation",
                            "dynamicsJitterStrokeSaturation", "dynamicsJitterLightness", "dynamicsJitterStrokeLightness",
                            "dynamicsJitterDarkness", "dynamicsJitterStrokeDarkness"}) {
        if (value(key, 0) > 0.001) {
            *notes << i18n("colour changes are not carried over");
            break;
        }
    }

    // ---------------------------------------------------------------- store
    KisResourceModel model(ResourceType::PaintOpPresets);
    const QString base = fileNameFor(brush.name);
    QString fileName = base + ".kpp";
    QString name = brush.name;
    for (int i = 2; !model.resourcesForFilename(fileName).isEmpty() || !model.resourcesForName(name).isEmpty(); i++) {
        fileName = QString("%1_%2.kpp").arg(base).arg(i);
        name = QString("%1 %2").arg(brush.name).arg(i);
    }
    preset->setName(name);
    preset->setFilename(fileName);
    preset->setImage(preview(look.tip, look.spacing, look.angle, look.followStroke, look.hardness));
    preset->setValid(true);
    preset->setDirty(false);
    if (!model.addResource(preset)) {
        *errorMessage = i18n("Krita couldn't store the brush.");
        return KisPaintOpPresetSP();
    }
    return preset;
}

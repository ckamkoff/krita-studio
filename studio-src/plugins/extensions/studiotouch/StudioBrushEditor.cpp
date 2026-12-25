/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "StudioBrushEditor.h"
#include "StudioModels.h"

#include <QRegularExpression>
#include <QtMath>

#include <klocalizedstring.h>

#include <KisCurveOptionData.h>
#include <KisMainWindow.h>
#include <KisResourceUserOperations.h>
#include <KisScatterOptionData.h>
#include <KisSizeOptionData.h>
#include <KisStandardOptionData.h>
#include <KisViewManager.h>
#include <KoToolBase.h>
#include <KoToolManager.h>
#include <brushengine/KisPaintOpPresetUpdateProxy.h>
#include <brushengine/kis_combo_based_paintop_property.h>
#include <brushengine/kis_paintop_preset.h>
#include <brushengine/kis_paintop_settings.h>
#include <brushengine/kis_slider_based_paintop_property.h>
#include <kis_canvas2.h>
#include <kis_canvas_resource_provider.h>
#include <kis_cubic_curve.h>
#include <kis_image_config.h>

namespace {
const char *BRUSH_TOOL = "KritaShape/KisToolBrush";

/// Read by KisStudioPaper: the brush keeps its own texture, or none, on every paper
const char *OWN_TEXTURE = "Studio/OwnTexture";

enum PressureOption { SizeOption, OpacityOption, FlowOption };

const qreal MIN_DISTANCE = 3;
// Krita goes to 1000, but beyond this lines trail far behind the pen
const qreal MAX_DISTANCE = 300;
const qreal MAX_SCATTER = 3;

KisCurveOptionData readOption(int option, const KisPaintOpSettingsSP &settings)
{
    KisCurveOptionData data = option == SizeOption ? KisCurveOptionData(KisSizeOptionData())
        : option == OpacityOption                  ? KisCurveOptionData(KisOpacityOptionData())
                                                   : KisCurveOptionData(KisFlowOptionData());
    data.read(settings.data());
    return data;
}

QString pressureCurve(const KisCurveOptionData &data)
{
    return data.useSameCurve ? data.commonCurve : data.sensorStruct().sensorPressure.curve;
}

/// How much of the setting is gone at the lightest touch, 0 when pressure doesn't matter
qreal pressureAmount(const KisCurveOptionData &data)
{
    if ((data.isCheckable && !data.isChecked) || !data.useCurve || !data.sensorStruct().sensorPressure.isActive) {
        return 0;
    }
    return qBound(0.0, 1.0 - KisCubicCurve(pressureCurve(data)).value(0.0), 1.0);
}

/// The curve's shape from 0 to 1, whatever it starts at. A straight line when it has none.
QList<KisCubicCurvePoint> normalized(const KisCurveOptionData &data)
{
    QList<KisCubicCurvePoint> points = KisCubicCurve(pressureCurve(data)).curvePoints();
    const qreal amount = pressureAmount(data);
    if (amount < 0.02 || points.size() < 2) {
        return {KisCubicCurvePoint(0, 0), KisCubicCurvePoint(1, 1)};
    }
    for (KisCubicCurvePoint &point : points) {
        point.setY(qBound(0.0, 1.0 - (1.0 - point.y()) / amount, 1.0));
    }
    return points;
}

void setPressureAmount(KisCurveOptionData &data, QList<KisCubicCurvePoint> shape, qreal amount)
{
    int others = 0;
    const std::vector<KisSensorData *> sensors = data.sensors();
    for (KisSensorData *sensor : sensors) {
        others += sensor->isActive && sensor->id != data.sensorStruct().sensorPressure.id;
    }

    if (amount < 0.005) {
        // Without a sensor Krita would fall back to pressure
        if (others > 0) {
            data.sensorStruct().sensorPressure.isActive = false;
        } else {
            data.useCurve = false;
        }
        return;
    }

    if (!data.useCurve || (data.isCheckable && !data.isChecked)) {
        // Sensors that were switched off along with the curve stay off
        for (KisSensorData *sensor : sensors) {
            sensor->isActive = false;
        }
        others = 0;
    }
    data.isChecked = true;
    data.useCurve = true;
    if (data.useSameCurve && others > 0) {
        for (KisSensorData *sensor : sensors) {
            sensor->curve = data.commonCurve;
        }
        data.useSameCurve = false;
    }
    for (KisCubicCurvePoint &point : shape) {
        point.setY(1.0 - amount * (1.0 - point.y()));
    }
    const QString curve = KisCubicCurve(shape).toString();
    data.sensorStruct().sensorPressure.isActive = true;
    data.sensorStruct().sensorPressure.curve = curve;
    if (data.useSameCurve) {
        data.commonCurve = curve;
    }
}

QString percent(qreal value)
{
    return i18nc("a value in percent", "%1%", qRound(value * 100));
}
}

StudioBrushEditor::StudioBrushEditor(KisViewManager *view, QObject *parent)
    : QAbstractListModel(parent)
    , m_view(view)
{
    // A slider changes several settings at once: read them back together
    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(30);
    connect(&m_refreshTimer, &QTimer::timeout, this, &StudioBrushEditor::refresh);
    connect(view->canvasResourceProvider(), &KisCanvasResourceProvider::sigPaintOpPresetChanged, this,
            &StudioBrushEditor::rebuild);
}

StudioBrushEditor::~StudioBrushEditor() = default;

KisPaintOpPresetSP StudioBrushEditor::preset() const
{
    return m_view ? m_view->canvasResourceProvider()->currentPreset() : KisPaintOpPresetSP();
}

int StudioBrushEditor::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QHash<int, QByteArray> StudioBrushEditor::roleNames() const
{
    // Not "id" and "name": those mean something else inside a QML delegate
    return {{IdRole, "settingId"}, {SectionRole, "section"}, {NameRole, "label"},
            {KindRole, "kind"}, {ValueRole, "position"}, {TextRole, "shown"}};
}

QVariant StudioBrushEditor::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) {
        return QVariant();
    }
    const Row &row = m_rows[index.row()];
    switch (role) {
    case IdRole:
        return row.id;
    case SectionRole:
        return row.section;
    case NameRole:
        return row.name;
    case KindRole:
        return row.kind;
    case ValueRole:
        return row.value ? row.value() : 0.0;
    case TextRole:
        return row.text ? row.text() : QString();
    default:
        return QVariant();
    }
}

void StudioBrushEditor::setLive(bool live)
{
    if (m_live == live) {
        return;
    }
    m_live = live;
    m_message.clear();
    if (live) {
        rebuild();
        Q_EMIT smoothingChanged();
    } else {
        if (m_proxy) {
            disconnect(m_proxy, nullptr, this, nullptr);
        }
        m_proxy = nullptr;
        m_refreshTimer.stop();
    }
}

void StudioBrushEditor::rebuild()
{
    if (!m_live) {
        return;
    }
    if (m_proxy) {
        disconnect(m_proxy, nullptr, this, nullptr);
    }
    beginResetModel();
    m_rows.clear();
    m_properties.clear();
    KisPaintOpPresetSP current = preset();
    if (current && current->settings()) {
        m_proxy = current->updateProxy();
        connect(m_proxy, &KisPaintOpPresetUpdateProxy::sigSettingsChanged, &m_refreshTimer,
                QOverload<>::of(&QTimer::start));
        connect(m_proxy, &KisPaintOpPresetUpdateProxy::sigUniformPropertiesChanged, this, &StudioBrushEditor::rebuild,
                Qt::QueuedConnection);

        // What is changed most comes first, then the pen, then the rest in Krita's order
        const QList<KisUniformPaintOpPropertySP> properties = current->uniformProperties();
        const QStringList first {QStringLiteral("size"), QStringLiteral("opacity"), QStringLiteral("flow")};
        for (const QString &id : first) {
            for (const KisUniformPaintOpPropertySP &property : properties) {
                if (property->isVisible() && property->id() == id) {
                    addProperty(property, i18n("Brush"));
                }
            }
        }
        const KisPaintOpSettingsSP settings = current->settings();
        const QString engine = current->paintOp().id();
        if (settings->hasProperty("SizeSensor")) {
            addPressure(SizeOption, QStringLiteral("pressure_size"), i18n("Thinner with a light touch"));
        }
        if (settings->hasProperty("OpacitySensor")) {
            addPressure(OpacityOption, QStringLiteral("pressure_opacity"), i18n("Fainter with a light touch"));
        }
        if (settings->hasProperty("FlowSensor") && engine == QLatin1String("paintbrush")) {
            addPressure(FlowOption, QStringLiteral("pressure_flow"), i18n("Less flow with a light touch"));
        }
        for (const KisUniformPaintOpPropertySP &property : properties) {
            if (property->isVisible() && !first.contains(property->id())) {
                addProperty(property, i18n("Shape"));
            }
        }
        if (engine == QLatin1String("paintbrush") || engine == QLatin1String("colorsmudge")) {
            addScatter();
            addPaperSwitch();
        }
    }
    endResetModel();
    Q_EMIT stateChanged();
}

void StudioBrushEditor::refresh()
{
    if (!m_live || m_rows.isEmpty()) {
        return;
    }
    // Some settings only exist while another one is switched on (spacing by hand, for example)
    for (const KisUniformPaintOpPropertySP &property : qAsConst(m_properties)) {
        property->requestReadValue();
    }
    Q_EMIT dataChanged(index(0), index(m_rows.size() - 1), {ValueRole, TextRole});
    Q_EMIT stateChanged();
}

void StudioBrushEditor::addProperty(KisUniformPaintOpPropertySP property, const QString &section)
{
    KisUniformPaintOpProperty *p = property.data();
    m_properties << property;
    p->requestReadValue();

    Row row;
    row.id = p->id();
    row.section = section;
    row.name = p->name();

    auto slider = [&row, p](qreal min, qreal max, qreal exponent, int decimals, const QString &suffix, bool whole) {
        // Krita's own slider: more room for the small values when the exponent is above 1
        const qreal power = exponent > 0 ? exponent : 1.0;
        const qreal range = qMax(1e-6, max - min);
        row.kind = QStringLiteral("slider");
        row.value = [p, min, range, power] {
            return std::pow(qBound(0.0, (p->value().toDouble() - min) / range, 1.0), 1.0 / power);
        };
        row.set = [p, min, range, power, whole](qreal position) {
            const qreal value = min + range * std::pow(position, power);
            p->setValue(whole ? QVariant(qRound(value)) : QVariant(value));
        };
        row.text = [p, decimals, suffix]() -> QString {
            const qreal value = p->value().toDouble();
            if (p->id() == QLatin1String("opacity") || p->id() == QLatin1String("flow")) {
                return percent(value);
            }
            return QString::number(value, 'f', value >= 100 ? 0 : qMin(decimals, value >= 10 ? 1 : 2)) + suffix;
        };
    };

    if (auto *choice = dynamic_cast<KisComboBasedPaintOpProperty *>(p)) {
        row.kind = QStringLiteral("choice");
        row.text = [choice] { return choice->items().value(choice->value().toInt()); };
        row.next = [choice] {
            if (!choice->items().isEmpty()) {
                choice->setValue((choice->value().toInt() + 1) % choice->items().size());
            }
        };
    } else if (p->type() == KisUniformPaintOpProperty::Bool) {
        row.kind = QStringLiteral("switch");
        row.value = [p] { return p->value().toBool() ? 1.0 : 0.0; };
        row.set = [p](qreal value) { p->setValue(value > 0.5); };
    } else if (auto *real = dynamic_cast<KisDoubleSliderBasedPaintOpProperty *>(p)) {
        // The size goes as far as Krita is set to allow
        const qreal max = p->id() == QLatin1String("size") ? qreal(KisImageConfig(true).maxBrushSize()) : real->max();
        slider(real->min(), max, real->exponentRatio(), real->decimals(), real->suffix(), false);
    } else if (auto *whole = dynamic_cast<KisIntSliderBasedPaintOpProperty *>(p)) {
        slider(whole->min(), whole->max(), whole->exponentRatio(), 0, whole->suffix(), true);
    } else {
        return;
    }
    m_rows << row;
}

void StudioBrushEditor::addScatter()
{
    Row row;
    row.id = QStringLiteral("scatter");
    row.section = i18n("Shape");
    row.name = i18n("Scatter");
    row.kind = QStringLiteral("slider");
    auto read = [this] {
        KisScatterOptionData data;
        KisPaintOpPresetSP current = preset();
        if (current) {
            data.read(current->settings().data());
        }
        return data;
    };
    auto amount = [read] {
        const KisScatterOptionData data = read();
        return data.isChecked ? data.strengthValue : 0.0;
    };
    // Twice as much room for the first half
    row.value = [amount] { return std::sqrt(qBound(0.0, amount() / MAX_SCATTER, 1.0)); };
    row.text = [amount] { return percent(amount()); };
    row.set = [this, read](qreal position) {
        KisPaintOpPresetSP current = preset();
        if (!current) {
            return;
        }
        KisScatterOptionData data = read();
        const qreal value = position * position * MAX_SCATTER;
        if (!data.isChecked && value > 0.005) {
            // Was off: the same at every pressure until somebody asks for more
            data.useCurve = false;
        }
        data.isChecked = value > 0.005;
        if (data.isChecked) {
            data.strengthValue = value;
        }
        data.write(current->settings().data());
    };
    m_rows << row;
}

void StudioBrushEditor::addPaperSwitch()
{
    Row row;
    row.id = QStringLiteral("own_texture");
    row.section = i18n("Shape");
    row.name = i18n("Ignore the paper of the picture");
    row.kind = QStringLiteral("switch");
    row.value = [this] {
        KisPaintOpPresetSP current = preset();
        return current && current->settings()->getBool(OWN_TEXTURE, false) ? 1.0 : 0.0;
    };
    row.set = [this](qreal value) {
        if (KisPaintOpPresetSP current = preset()) {
            current->settings()->setProperty(OWN_TEXTURE, value > 0.5);
        }
    };
    m_rows << row;
}

void StudioBrushEditor::addPressure(int option, const QString &id, const QString &name)
{
    Row row;
    row.id = id;
    row.section = i18n("Pen pressure");
    row.name = name;
    row.kind = QStringLiteral("slider");
    row.value = [this, option] {
        KisPaintOpPresetSP current = preset();
        return current ? pressureAmount(readOption(option, current->settings())) : 0.0;
    };
    row.text = [value = row.value] { return percent(value()); };
    // The curve as the brush has it now, so that its shape survives a trip to zero and back
    const QList<KisCubicCurvePoint> shape = normalized(readOption(option, preset()->settings()));
    row.set = [this, option, shape](qreal amount) {
        KisPaintOpPresetSP current = preset();
        if (!current) {
            return;
        }
        KisCurveOptionData data = readOption(option, current->settings());
        setPressureAmount(data, shape, amount);
        data.write(current->settings().data());
    };
    m_rows << row;
}

void StudioBrushEditor::set(int row, qreal value)
{
    if (row < 0 || row >= m_rows.size() || !m_rows[row].set || !preset()) {
        return;
    }
    m_message.clear();
    m_rows[row].set(qBound(0.0, value, 1.0));
    preset()->setDirty(true);
    m_refreshTimer.stop();
    refresh();
}

void StudioBrushEditor::next(int row)
{
    if (row < 0 || row >= m_rows.size() || !m_rows[row].next || !preset()) {
        return;
    }
    m_message.clear();
    m_rows[row].next();
    preset()->setDirty(true);
    refresh();
}

bool StudioBrushEditor::isChanged() const
{
    KisPaintOpPresetSP current = preset();
    return current && current->isDirty();
}

void StudioBrushEditor::say(const QString &message)
{
    m_message = message;
    Q_EMIT stateChanged();
}

void StudioBrushEditor::save()
{
    KisPaintOpPresetSP current = preset();
    if (!current || !m_view) {
        return;
    }
    if (KisResourceUserOperations::updateResourceWithUserInput(m_view->mainWindowAsQWidget(), current)) {
        current->setDirty(false);
        say(i18n("Saved."));
    }
}

void StudioBrushEditor::saveAs(const QString &name)
{
    KisPaintOpPresetSP current = preset();
    const QString clean = name.simplified();
    if (!current || !m_view || clean.isEmpty()) {
        return;
    }
    // The way Krita's own dialog does it (KisPresetSaveWidget::savePreset)
    KisPaintOpPresetSP copy = current->clone().dynamicCast<KisPaintOpPreset>();
    QString file = clean;
    file.replace(QRegularExpression(QStringLiteral("[\\s./\\\\:*?\"<>|]")), QStringLiteral("_"));
    copy->setResourceId(-1);
    copy->setFilename(file + current->defaultFileExtension());
    copy->setName(clean);
    copy->setValid(true);
    copy->setStorageLocation(QString());
    if (KisResourceUserOperations::addResourceWithUserInput(m_view->mainWindowAsQWidget(), copy)) {
        copy->setDirty(false);
        m_view->canvasResourceProvider()->setPaintOpPreset(copy);
        say(i18n("Saved as %1.", clean));
    }
}

void StudioBrushEditor::clearPad()
{
    Q_EMIT padCleared();
}

// -------------------------------------------------------------- smoothing

QObject *StudioBrushEditor::brushTool() const
{
    // The brush tool offers its smoothing as properties, so there is no need to link to its plugin
    return m_view && m_view->canvasBase()
        ? KoToolManager::instance()->toolById(m_view->canvasBase(), QLatin1String(BRUSH_TOOL))
        : nullptr;
}

void StudioBrushEditor::setTool(const char *property, const QVariant &value)
{
    if (KoToolManager::instance()->activeToolId() != QLatin1String(BRUSH_TOOL)) {
        // The tool only builds its options once it is in use
        KoToolManager::instance()->switchToolRequested(QLatin1String(BRUSH_TOOL));
    }
    if (QObject *tool = brushTool()) {
        tool->setProperty(property, value);
        Q_EMIT smoothingChanged();
    }
}

int StudioBrushEditor::smoothing() const
{
    QObject *tool = brushTool();
    return tool ? tool->property("smoothingType").toInt() : 0;
}

void StudioBrushEditor::setSmoothing(int type)
{
    setTool("smoothingType", qBound(0, type, 4));
}

int StudioBrushEditor::smoothingDistance() const
{
    QObject *tool = brushTool();
    return tool ? tool->property("smoothnessQualityMax").toInt() : 0;
}

qreal StudioBrushEditor::smoothingAmount() const
{
    return std::cbrt(qBound(0.0, (smoothingDistance() - MIN_DISTANCE) / (MAX_DISTANCE - MIN_DISTANCE), 1.0));
}

void StudioBrushEditor::setSmoothingAmount(qreal amount)
{
    QObject *tool = brushTool();
    if (!tool) {
        return;
    }
    const int before = smoothingDistance();
    const int distance = qRound(MIN_DISTANCE + (MAX_DISTANCE - MIN_DISTANCE) * std::pow(qBound(0.0, amount, 1.0), 3));
    // Krita has one distance for slow and one for fast strokes: keep them in proportion
    const qreal ratio = before > 0 ? tool->property("smoothnessQualityMin").toDouble() / before : 1.0;
    setTool("smoothnessQualityMin", qMax(int(MIN_DISTANCE), qRound(distance * qMin(ratio, 1.0))));
    setTool("smoothnessQualityMax", distance);
}

bool StudioBrushEditor::smoothPressure() const
{
    QObject *tool = brushTool();
    return tool && tool->property(smoothing() == 3 ? "stabilizeSensors" : "smoothPressure").toBool();
}

void StudioBrushEditor::setSmoothPressure(bool on)
{
    setTool(smoothing() == 3 ? "stabilizeSensors" : "smoothPressure", on);
}

bool StudioBrushEditor::pulledString() const
{
    QObject *tool = brushTool();
    return tool && tool->property("useDelayDistance").toBool();
}

void StudioBrushEditor::setPulledString(bool on)
{
    setTool("useDelayDistance", on);
}

/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "StudioBridge.h"
#include "StudioAnimation.h"
#include "StudioBrushEditor.h"
#include "StudioHelpers.h"
#include "StudioInputMode.h"
#include "StudioLayerModel.h"
#include "StudioModels.h"
#include "StudioPalettes.h"

#include <QAction>
#include <QDockWidget>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

#include <kactioncollection.h>
#include <kconfiggroup.h>
#include <klocalizedstring.h>
#include <ksharedconfig.h>

#include <KoCanvasController.h>
#include <KisDocument.h>
#include <KisMainWindow.h>
#include <KisViewManager.h>
#include <KoCanvasResourceProvider.h>
#include <KoCanvasResourcesIds.h>
#include <KoColor.h>
#include <KoToolManager.h>
#include <kis_canvas2.h>
#include <kis_config.h>
#include <kis_config_notifier.h>
#include <kis_canvas_resource_provider.h>
#include <kis_image_config.h>
#include <kis_coordinates_converter.h>
#include <kis_display_color_converter.h>
#include <kis_paintop_preset.h>

namespace {

StudioBridge *s_instance = nullptr;

KConfigGroup config()
{
    return KSharedConfig::openConfig()->group("StudioTouch");
}

struct OwnAction {
    const char *id;
    const char *text;
    const char *icon;
};

// Buttons that are ours and not a Krita action. "panel" ids open that panel.
const OwnAction OWN[] = {
    {"studio:brush", "Paint", "krita_tool_freehand"},
    {"studio:eraser", "Erase", "draw-eraser"},
    {"studio:brushes", "Brushes", "paintop_settings_02"},
    {"studio:layers", "Layers", "all-layers"},
    {"studio:color", "Color", "color-drop"},
    {"studio:tools", "Tools", "sidebaricon"},
    {"studio:commands", "All commands", "hamburger_menu_dots"},
    {"studio:guides", "Guides and symmetry", "krita_tool_assistant"},
    {"studio:references", "References", "krita_tool_reference_images"},
    {"studio:filters", "Filters", "filterMask"},
    {"studio:features", "Studio", "bookmarks"},
    {"studio:settings", "Interface", "configure"},
    {"studio:tooloptions", "Tool options", "view-list-details"},
    {"studio:focus", "Hide interface", "view-fullscreen"},
    {"studio:animation", "Animation", "animation_play"},
    {"studio:sample", "Pick color", "krita_tool_color_sampler"},
};

const OwnAction *ownAction(const QString &id)
{
    for (const OwnAction &own : OWN) {
        if (id == QLatin1String(own.id)) {
            return &own;
        }
    }
    return nullptr;
}

const QString BRUSH_TOOL = QStringLiteral("KritaShape/KisToolBrush");
const QString SAMPLER_TOOL = QStringLiteral("KritaSelected/KisToolColorSampler");

} // namespace

StudioBridge::StudioBridge(KisViewManager *view, StudioInputMode *inputMode, QObject *parent)
    : QObject(parent)
    , m_view(view)
    , m_inputMode(inputMode)
{
    s_instance = this;

    m_layers = new StudioLayerModel(view, this);
    m_presets = new StudioPresetModel(this);
    m_tags = new StudioTagModel(m_presets, this);
    m_tools = new StudioToolModel(this);
    m_commands = new StudioCommandModel(view, this);
    m_features = new StudioFeatureModel(view, this);
    m_animation = new StudioAnimation(view, this);
    m_brushEditor = new StudioBrushEditor(view, this);
    m_helpers = new StudioHelpers(view, this);
    m_palettes = new StudioPalettes(view, this);

    m_leftHanded = config().readEntry("leftHanded", false);
    m_animationStrip = config().readEntry("animationStrip", false);
    loadButtons();

    KisCanvasResourceProvider *resources = view->canvasResourceProvider();
    connect(resources->resourceManager(), &KoCanvasResourceProvider::canvasResourceChanged,
            this, &StudioBridge::slotResourceChanged);
    connect(resources, &KisCanvasResourceProvider::sigPaintOpPresetChanged, this, &StudioBridge::presetChanged);
    connect(resources, &KisCanvasResourceProvider::sigFGColorChanged, this, &StudioBridge::colorChanged);
    connect(resources, &KisCanvasResourceProvider::sigBGColorChanged, this, &StudioBridge::colorChanged);
    connect(KoToolManager::instance(), &KoToolManager::changedTool, this, &StudioBridge::toolChanged);
    connect(inputMode, &StudioInputMode::changed, this, &StudioBridge::settingsChanged);
    connect(KisConfigNotifier::instance(), &KisConfigNotifier::touchPaintingChanged, this, &StudioBridge::settingsChanged);
}

StudioBridge::~StudioBridge()
{
    if (s_instance == this) {
        s_instance = nullptr;
    }
}

StudioBridge *StudioBridge::instance()
{
    return s_instance;
}

KisViewManager *StudioBridge::view() const
{
    return m_view;
}

void StudioBridge::attachToView()
{
    // The time-lapse recorder is Krita's own; give it a place in the Studio panel.
    const QStringList recorder {"recorder_record_toggle", "recorder_export"};
    for (const QString &id : recorder) {
        if (QAction *action = m_view->actionCollection()->action(id)) {
            action->setProperty("studioTouchSection", i18n("Time-lapse"));
            action->setProperty("studioTouchOrder", recorder.indexOf(id));
        }
    }
    m_features->rebuild();
    m_helpers->attach();
    m_layers->attach();
    m_animation->attach();
    Q_EMIT viewAttached();
    Q_EMIT documentChanged();
    Q_EMIT toolChanged();
    Q_EMIT colorChanged();
    Q_EMIT presetChanged();
    Q_EMIT brushSizeChanged();
    Q_EMIT opacityChanged();
    Q_EMIT flowChanged();
    Q_EMIT eraserChanged();
}

void StudioBridge::slotResourceChanged(int key, const QVariant &)
{
    switch (key) {
    case KoCanvasResource::Size:
        Q_EMIT brushSizeChanged();
        break;
    case KoCanvasResource::Opacity:
        Q_EMIT opacityChanged();
        break;
    case KoCanvasResource::Flow:
        Q_EMIT flowChanged();
        break;
    case KoCanvasResource::EraserMode:
        Q_EMIT eraserChanged();
        Q_EMIT ownStateChanged();
        break;
    case KoCanvasResource::ColorHistory:
        Q_EMIT colorHistoryChanged();
        break;
    default:
        break;
    }
}

// ------------------------------------------------------------------ brush

qreal StudioBridge::brushSize() const
{
    return m_view ? m_view->canvasResourceProvider()->size() : 1.0;
}

void StudioBridge::setBrushSize(qreal value)
{
    if (m_view) {
        m_view->canvasResourceProvider()->setSize(qBound(0.5, value, maxBrushSize()));
    }
}

qreal StudioBridge::maxBrushSize() const
{
    return KisImageConfig(true).maxBrushSize();
}

qreal StudioBridge::opacity() const
{
    return m_view ? m_view->canvasResourceProvider()->opacity() : 1.0;
}

void StudioBridge::setOpacity(qreal value)
{
    if (m_view) {
        m_view->canvasResourceProvider()->setOpacity(qBound(0.0, value, 1.0));
    }
}

qreal StudioBridge::flow() const
{
    return m_view ? m_view->canvasResourceProvider()->flow() : 1.0;
}

void StudioBridge::setFlow(qreal value)
{
    if (m_view) {
        m_view->canvasResourceProvider()->setFlow(qBound(0.0, value, 1.0));
    }
}

bool StudioBridge::eraser() const
{
    return m_view && m_view->canvasResourceProvider()->eraserMode();
}

QString StudioBridge::presetName() const
{
    KisPaintOpPresetSP preset = m_view ? m_view->canvasResourceProvider()->currentPreset() : KisPaintOpPresetSP();
    return preset ? StudioPresetModel::cleanName(preset->name()) : QString();
}

int StudioBridge::presetId() const
{
    KisPaintOpPresetSP preset = m_view ? m_view->canvasResourceProvider()->currentPreset() : KisPaintOpPresetSP();
    return preset ? preset->resourceId() : -1;
}

void StudioBridge::usePreset(int row)
{
    KisPaintOpPresetSP preset = m_presets->presetAt(row);
    if (!preset || !m_view) {
        return;
    }
    m_view->canvasResourceProvider()->setPaintOpPreset(preset);
    // Choosing a brush while the selection tool is active means "paint now".
    if (toolId() != BRUSH_TOOL && !toolId().startsWith(QLatin1String("KritaShape/"))) {
        KoToolManager::instance()->switchToolRequested(BRUSH_TOOL);
    }
}

qreal StudioBridge::sizeOnScreen(qreal brushSize) const
{
    if (!m_view || !m_view->canvasBase()) {
        return brushSize;
    }
    // effectiveZoom maps image pixels to widget (device independent) pixels.
    return brushSize * m_view->canvasBase()->coordinatesConverter()->effectiveZoom();
}

// ----------------------------------------------------------------- colour

QColor StudioBridge::color() const
{
    if (!m_view || !m_view->canvasBase()) {
        return Qt::black;
    }
    return m_view->canvasBase()->displayColorConverter()->toQColor(m_view->canvasResourceProvider()->fgColor());
}

void StudioBridge::setColor(const QColor &color)
{
    if (!m_view || !m_view->canvasBase() || !color.isValid()) {
        return;
    }
    m_view->canvasResourceProvider()->setFGColor(
        m_view->canvasBase()->displayColorConverter()->approximateFromRenderedQColor(color));
}

QColor StudioBridge::backgroundColor() const
{
    if (!m_view || !m_view->canvasBase()) {
        return Qt::white;
    }
    return m_view->canvasBase()->displayColorConverter()->toQColor(m_view->canvasResourceProvider()->bgColor());
}

QVariantList StudioBridge::colorHistory() const
{
    QVariantList result;
    if (!m_view || !m_view->canvasBase()) {
        return result;
    }
    const QList<KoColor> history = m_view->canvasResourceProvider()->colorHistory();
    for (const KoColor &c : history) {
        result << m_view->canvasBase()->displayColorConverter()->toQColor(c);
        if (result.size() == 20) {
            break;
        }
    }
    return result;
}

// --------------------------------------------------------------- document

QString StudioBridge::documentName() const
{
    KisDocument *document = m_view ? m_view->document() : nullptr;
    if (!document) {
        return QString();
    }
    const QString file = QFileInfo(document->path()).completeBaseName();
    return file.isEmpty() ? i18n("Untitled") : file;
}

QString StudioBridge::toolId() const
{
    return KoToolManager::instance()->activeToolId();
}

// -------------------------------------------------------- interface state

void StudioBridge::setPanel(const QString &panel)
{
    if (m_panel == panel) {
        return;
    }
    m_panel = panel;
    if (panel == QLatin1String("commands")) {
        m_commands->rebuild();
    } else if (panel == QLatin1String("features")) {
        m_features->rebuild();
    } else if (panel == QLatin1String("tools")) {
        m_tools->rebuild();
    } else if (panel == QLatin1String("color")) {
        m_palettes->load();
    }
    m_layers->setLive(panel == QLatin1String("layers"));
    m_brushEditor->setLive(panel == QLatin1String("brush"));
    Q_EMIT ownStateChanged();
}

void StudioBridge::togglePanel(const QString &panel)
{
    setPanel(m_panel == panel ? QString() : panel);
}

void StudioBridge::closePanel()
{
    cancelEdit();
    setPanel(QString());
}

void StudioBridge::openMenu(const QString &menuName)
{
    setPanel(QStringLiteral("commands"));
    m_commands->setMenuByName(menuName);
}

void StudioBridge::showDesktop()
{
    closePanel();
    Q_EMIT desktopRequested();
}

void StudioBridge::setFocusMode(bool on)
{
    if (m_focusMode == on) {
        return;
    }
    m_focusMode = on;
    if (on) {
        m_panel.clear();
        m_layers->setLive(false);
        m_brushEditor->setLive(false);
    }
    Q_EMIT ownStateChanged();
}

void StudioBridge::setAnimationStrip(bool on)
{
    if (m_animationStrip == on) {
        return;
    }
    m_animationStrip = on;
    config().writeEntry("animationStrip", on);
    config().sync(); // Android may end the app at any time
    Q_EMIT ownStateChanged();
}

void StudioBridge::setLeftHanded(bool on)
{
    if (m_leftHanded == on) {
        return;
    }
    m_leftHanded = on;
    config().writeEntry("leftHanded", on);
    config().sync();
    Q_EMIT settingsChanged();
}

bool StudioBridge::autoSwitch() const
{
    return m_inputMode->autoSwitch();
}

void StudioBridge::setAutoSwitch(bool on)
{
    m_inputMode->setAutoSwitch(on);
}

bool StudioBridge::penOnly() const
{
    return KisConfig(true).touchPainting() == KisConfig::TOUCH_PAINTING_DISABLED;
}

void StudioBridge::setPenOnly(bool on)
{
    if (penOnly() == on) {
        return;
    }
    // Also emits touchPaintingChanged()
    KisConfig(false).setTouchPainting(on ? KisConfig::TOUCH_PAINTING_DISABLED : KisConfig::TOUCH_PAINTING_ENABLED);
}

QString StudioBridge::hardwareText() const
{
    return m_inputMode->hardwareText();
}

QObject *StudioBridge::layers() const { return m_layers; }
QObject *StudioBridge::helpers() const { return m_helpers; }
QObject *StudioBridge::palettes() const { return m_palettes; }
QObject *StudioBridge::presets() const { return m_presets; }
QObject *StudioBridge::tags() const { return m_tags; }
QObject *StudioBridge::tools() const { return m_tools; }
QObject *StudioBridge::commands() const { return m_commands; }
QObject *StudioBridge::features() const { return m_features; }
QObject *StudioBridge::animation() const { return m_animation; }
QObject *StudioBridge::brush() const { return m_brushEditor; }

// ---------------------------------------------------------------- actions

QAction *StudioBridge::findAction(const QString &id) const
{
    if (!m_view || id.isEmpty() || isOwn(id)) {
        return nullptr;
    }
    return m_view->actionCollection()->action(id);
}

bool StudioBridge::isOwn(const QString &id)
{
    return id.startsWith(QLatin1String("studio:"));
}

bool StudioBridge::isTool(const QString &id) const
{
    return m_tools->contains(id);
}

QString StudioBridge::actionText(const QString &id) const
{
    if (const OwnAction *own = ownAction(id)) {
        return i18n(own->text);
    }
    const QString tool = m_tools->toolText(id);
    if (!tool.isEmpty()) {
        return tool;
    }
    // Krita adds the last step to these two ("Undo Freehand Brush Stroke").
    if (id == QLatin1String("edit_undo")) {
        return i18n("Undo");
    }
    if (id == QLatin1String("edit_redo")) {
        return i18n("Redo");
    }
    if (QAction *action = findAction(id)) {
        return StudioCommandModel::cleanText(action->text());
    }
    return QString();
}

QString StudioBridge::actionIconName(const QString &id) const
{
    if (const OwnAction *own = ownAction(id)) {
        return QLatin1String(own->icon);
    }
    return m_tools->toolIcon(id);
}

bool StudioBridge::ownChecked(const QString &id) const
{
    if (id == QLatin1String("studio:brush")) {
        return toolId() == BRUSH_TOOL && !eraser();
    }
    if (id == QLatin1String("studio:eraser")) {
        return eraser();
    }
    if (id == QLatin1String("studio:sample")) {
        return toolId() == SAMPLER_TOOL;
    }
    if (id == QLatin1String("studio:animation")) {
        return m_animationStrip;
    }
    if (id == QLatin1String("studio:focus")) {
        return m_focusMode;
    }
    if (id == QLatin1String("studio:tooloptions")) {
        QDockWidget *dock = m_view && m_view->mainWindow()
            ? m_view->mainWindow()->dockWidget(QStringLiteral("sharedtooldocker")) : nullptr;
        return dock && dock->isVisible();
    }
    return !m_panel.isEmpty() && id.mid(7) == m_panel;
}

void StudioBridge::trigger(const QString &id)
{
    if (isOwn(id)) {
        runOwn(id);
    } else if (isTool(id)) {
        KoToolManager::instance()->switchToolRequested(id);
    } else if (QAction *action = findAction(id)) {
        action->trigger();
    }
}

void StudioBridge::runOwn(const QString &id)
{
    if (id == QLatin1String("studio:brush")) {
        m_view->canvasResourceProvider()->setEraserMode(false);
        KoToolManager::instance()->switchToolRequested(BRUSH_TOOL);
    } else if (id == QLatin1String("studio:eraser")) {
        const bool erase = !eraser();
        if (erase && !toolId().startsWith(QLatin1String("KritaShape/"))) {
            KoToolManager::instance()->switchToolRequested(BRUSH_TOOL);
        }
        m_view->canvasResourceProvider()->setEraserMode(erase);
    } else if (id == QLatin1String("studio:sample")) {
        // A second tap goes back to whatever was in the hand before.
        if (toolId() == SAMPLER_TOOL) {
            KoToolManager::instance()->switchBackRequested();
        } else {
            KoToolManager::instance()->switchToolRequested(SAMPLER_TOOL);
        }
    } else if (id == QLatin1String("studio:focus")) {
        setFocusMode(!m_focusMode);
    } else if (id == QLatin1String("studio:animation")) {
        setAnimationStrip(!m_animationStrip);
    } else if (id == QLatin1String("studio:tooloptions")) {
        toggleDocker(QStringLiteral("sharedtooldocker"));
    } else {
        togglePanel(id.mid(7));
    }
    Q_EMIT ownStateChanged();
}

void StudioBridge::toggleDocker(const QString &id)
{
    KisMainWindow *window = m_view ? m_view->mainWindow() : nullptr;
    QDockWidget *dock = window ? window->dockWidget(id) : nullptr;
    if (dock) {
        const bool show = !dock->isVisible();
        dock->setVisible(show);
        if (show) {
            dock->raise();
        }
    }
}

// --------------------------------------------------- customisable buttons

void StudioBridge::loadButtons()
{
    // The whole arrangement is data: layout.json in the plugin, plus what the
    // user changed by long-pressing buttons.
    QFile file(QStringLiteral(":/studiotouch/layout.json"));
    file.open(QIODevice::ReadOnly);
    m_buttons = QJsonDocument::fromJson(file.readAll()).object().toVariantMap();

    const KConfigGroup cfg = config();
    for (auto it = m_buttons.begin(); it != m_buttons.end(); ++it) {
        const QStringList saved = cfg.readEntry("buttons_" + it.key(), QStringList());
        if (saved.size() == it.value().toStringList().size()) {
            it.value() = saved;
        }
    }
    Q_EMIT buttonsChanged();
}

void StudioBridge::saveButtons()
{
    KConfigGroup cfg = config();
    for (auto it = m_buttons.constBegin(); it != m_buttons.constEnd(); ++it) {
        cfg.writeEntry("buttons_" + it.key(), it.value().toStringList());
    }
    cfg.sync();
}

QString StudioBridge::editingSlot() const
{
    if (m_editIndex < 0) {
        return QString();
    }
    const QStringList group = m_buttons.value(m_editGroup).toStringList();
    const QString text = actionText(group.value(m_editIndex));
    return text.isEmpty() ? i18n("Empty") : text;
}

void StudioBridge::editButton(const QString &group, int index)
{
    if (index < 0 || index >= m_buttons.value(group).toStringList().size()) {
        return;
    }
    m_editGroup = group;
    m_editIndex = index;
    Q_EMIT editingChanged();
    setPanel(QStringLiteral("commands"));
}

void StudioBridge::assignButton(const QString &id)
{
    if (m_editIndex < 0) {
        return;
    }
    QStringList group = m_buttons.value(m_editGroup).toStringList();
    group[m_editIndex] = id;
    m_buttons[m_editGroup] = group;
    saveButtons();
    Q_EMIT buttonsChanged();
    closePanel();
}

void StudioBridge::cancelEdit()
{
    if (m_editIndex >= 0) {
        m_editIndex = -1;
        Q_EMIT editingChanged();
    }
}

void StudioBridge::resetButtons()
{
    KConfigGroup cfg = config();
    const QStringList groups = m_buttons.keys();
    for (const QString &group : groups) {
        cfg.deleteEntry("buttons_" + group);
    }
    cfg.sync();
    loadButtons();
}

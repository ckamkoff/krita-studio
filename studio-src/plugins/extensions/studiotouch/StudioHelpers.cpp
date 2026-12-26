/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "StudioHelpers.h"
#include "StudioModels.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QMap>
#include <QSpinBox>
#include <QStandardPaths>

#include <kactioncollection.h>
#include <kconfiggroup.h>
#include <klocalizedstring.h>
#include <ksharedconfig.h>
#include <kundo2command.h>

#include <KisDocument.h>
#include <KisReferenceImage.h>
#include <KisReferenceImagesLayer.h>
#include <KisStudioStorage.h>
#include <KisViewManager.h>
#include <KoCanvasController.h>
#include <KoFileDialog.h>
#include <KoShapeTransparencyCommand.h>
#include <KoToolBase.h>
#include <KoToolManager.h>
#include <filter/kis_filter.h>
#include <filter/kis_filter_registry.h>
#include <kis_canvas2.h>
#include <kis_canvas_resource_provider.h>
#include <kis_coordinates_converter.h>
#include <kis_icon_utils.h>
#include <kis_image.h>
#include <kis_painting_assistant.h>
#include <kis_painting_assistants_decoration.h>
#include <kis_undo_adapter.h>

namespace {
const QString BRUSH_TOOL = QStringLiteral("KritaShape/KisToolBrush");
const QString MULTI_BRUSH_TOOL = QStringLiteral("KritaShape/KisToolMultiBrush");
const int MODE_AROUND = 0;     // KisToolMultihand's modes, in the order of its list
const int MODE_SNOWFLAKE = 3;

using Guides = QList<KisPaintingAssistantSP>;

/// Guides are changed first and then put on the undo stack, as Krita's own
/// tool does it, so the first redo() has nothing to do.
class GuidesCommand : public KUndo2Command
{
public:
    GuidesCommand(KisCanvas2 *canvas, const Guides &before, const Guides &after)
        : KUndo2Command(kundo2_i18n("Edit Assistants"))
        , m_canvas(canvas)
        , m_before(before)
        , m_after(after)
    {
    }
    void undo() override { show(m_before); }
    void redo() override
    {
        if (!m_first) {
            show(m_after);
        }
        m_first = false;
    }

private:
    void show(const Guides &guides)
    {
        if (m_canvas) {
            m_canvas->paintingAssistantsDecoration()->setAssistants(guides);
            m_canvas->updateCanvas();
        }
    }
    QPointer<KisCanvas2> m_canvas;
    Guides m_before;
    Guides m_after;
    bool m_first {true};
};

struct GuideKind {
    const char *id;     // Krita's name for it
    const char *name;
};
const GuideKind KINDS[] = {
    {"ruler", I18N_NOOP("Ruler")},
    {"infinite ruler", I18N_NOOP("Endless line")},
    {"parallel ruler", I18N_NOOP("Parallel lines")},
    {"vanishing point", I18N_NOOP("1-point perspective")},
    {"two point", I18N_NOOP("2-point perspective")},
    {"perspective", I18N_NOOP("Perspective grid")},
    {"ellipse", I18N_NOOP("Ellipse")},
    {"concentric ellipse", I18N_NOOP("Ellipses in each other")},
};
}

StudioHelpers::StudioHelpers(KisViewManager *view, QObject *parent)
    : QObject(parent)
    , m_view(view)
{
    connect(view->canvasResourceProvider(), &KisCanvasResourceProvider::mirrorModeChanged, this, &StudioHelpers::changed);
    connect(KoToolManager::instance(), &KoToolManager::changedTool, this, &StudioHelpers::toolChanged);
}

KisDocument *StudioHelpers::document() const
{
    return m_view ? m_view->document() : nullptr;
}

KisCanvas2 *StudioHelpers::canvas() const
{
    return document() ? m_view->canvasBase() : nullptr;
}

bool StudioHelpers::hasDocument() const
{
    return canvas();
}

void StudioHelpers::attach()
{
    if (m_document) {
        m_document->disconnect(this);
    }
    m_document = document();
    if (m_document) {
        connect(m_document, &KisDocument::sigAssistantsChanged, this, &StudioHelpers::changed);
        connect(m_document, &KisDocument::sigReferenceImagesChanged, this, &StudioHelpers::changed);
        connect(m_document, &KisDocument::sigReferenceImagesLayerChanged, this, &StudioHelpers::changed);
    }
    toolChanged();
}

KoToolBase *StudioHelpers::readyTool(const QString &id) const
{
    KoToolBase *tool = canvas() ? KoToolManager::instance()->toolById(canvas(), id) : nullptr;
    return tool && m_readyTools.contains(tool) ? tool : nullptr;
}

void StudioHelpers::toolChanged()
{
    m_readyTools.removeAll(nullptr);
    const QString id = KoToolManager::instance()->activeToolId();
    KoToolBase *tool = canvas() ? KoToolManager::instance()->toolById(canvas(), id) : nullptr;
    if (tool && !m_readyTools.contains(tool)) {
        m_readyTools << tool;
        // The two brush tools each have this switch; to the user it is one.
        if (m_snapping && (id == BRUSH_TOOL || id == MULTI_BRUSH_TOOL)) {
            setSnapping(true);
        }
    }
    Q_EMIT changed();
}

template<typename T>
T *StudioHelpers::toolOption(const QString &toolId, const QString &name) const
{
    KoToolBase *tool = readyTool(toolId);
    if (!tool) {
        return nullptr;
    }
    const QList<QPointer<QWidget>> widgets = tool->optionWidgets();
    for (const QPointer<QWidget> &widget : widgets) {
        if (T *found = widget ? widget->findChild<T *>(name) : nullptr) {
            return found;
        }
    }
    return nullptr;
}

// --------------------------------------------------------------- symmetry

bool StudioHelpers::mirrorSides() const
{
    return m_view && m_view->canvasResourceProvider()->mirrorHorizontal();
}

void StudioHelpers::setMirrorSides(bool on)
{
    // Through the action, so that the button in Krita's tool bar agrees.
    if (mirrorSides() != on) {
        m_view->actionCollection()->action("hmirror_action")->trigger();
    }
}

bool StudioHelpers::mirrorTopBottom() const
{
    return m_view && m_view->canvasResourceProvider()->mirrorVertical();
}

void StudioHelpers::setMirrorTopBottom(bool on)
{
    if (mirrorTopBottom() != on) {
        m_view->actionCollection()->action("vmirror_action")->trigger();
    }
}

bool StudioHelpers::mirrorLocked() const
{
    return m_view && m_view->canvasResourceProvider()->mirrorHorizontalLock()
        && m_view->canvasResourceProvider()->mirrorVerticalLock();
}

void StudioHelpers::setMirrorLocked(bool on)
{
    KisCanvasResourceProvider *resources = m_view->canvasResourceProvider();
    resources->setMirrorHorizontalLock(on);
    resources->setMirrorVerticalLock(on);
}

bool StudioHelpers::radial() const
{
    return KoToolManager::instance()->activeToolId() == MULTI_BRUSH_TOOL;
}

void StudioHelpers::setRadial(bool on)
{
    if (radial() == on || !canvas()) {
        return;
    }
    KoToolManager::instance()->switchToolRequested(on ? MULTI_BRUSH_TOOL : BRUSH_TOOL);
    if (on) {
        // The tool has other modes too; from here it is always one of these two.
        setRadialMirrored(radialMirrored());
    }
}

int StudioHelpers::radialCount() const
{
    const QSpinBox *count = toolOption<QSpinBox>(MULTI_BRUSH_TOOL, QStringLiteral("brushCountSpinBox"));
    return count ? count->value() : 4;
}

void StudioHelpers::setRadialCount(int value)
{
    if (QSpinBox *count = toolOption<QSpinBox>(MULTI_BRUSH_TOOL, QStringLiteral("brushCountSpinBox"))) {
        count->setValue(value);
        Q_EMIT changed();
    }
}

bool StudioHelpers::radialMirrored() const
{
    const QComboBox *mode = toolOption<QComboBox>(MULTI_BRUSH_TOOL, QStringLiteral("multihandTypeCombobox"));
    return mode && mode->currentIndex() == MODE_SNOWFLAKE;
}

void StudioHelpers::setRadialMirrored(bool on)
{
    if (QComboBox *mode = toolOption<QComboBox>(MULTI_BRUSH_TOOL, QStringLiteral("multihandTypeCombobox"))) {
        mode->setCurrentIndex(on ? MODE_SNOWFLAKE : MODE_AROUND);
        Q_EMIT changed();
    }
}

void StudioHelpers::centerSymmetry()
{
    for (const char *id : {"mirrorX-moveToCenter", "mirrorY-moveToCenter"}) {
        if (QAction *action = m_view->actionCollection()->action(id)) {
            action->trigger();
        }
    }
    if (QAbstractButton *reset = toolOption<QAbstractButton>(MULTI_BRUSH_TOOL, QStringLiteral("resetOriginButton"))) {
        reset->click();
    }
}

// ----------------------------------------------------------------- guides

QVariantList StudioHelpers::guides() const
{
    QVariantList result;
    if (!canvas()) {
        return result;
    }
    const Guides guides = canvas()->paintingAssistantsDecoration()->assistants();
    for (const KisPaintingAssistantSP &guide : guides) {
        QString name = guide->name();
        for (const GuideKind &kind : KINDS) {
            if (guide->id() == QLatin1String(kind.id)) {
                name = i18n(kind.name);
            }
        }
        result << name;
    }
    return result;
}

bool StudioHelpers::guidesShown() const
{
    return canvas() && canvas()->paintingAssistantsDecoration()->assistantVisibility();
}

void StudioHelpers::setGuidesShown(bool on)
{
    if (canvas() && guidesShown() != on) {
        canvas()->paintingAssistantsDecoration()->toggleAssistantVisible();
        canvas()->updateCanvas();
        Q_EMIT changed();
    }
}

QVector<QCheckBox *> StudioHelpers::snapBoxes() const
{
    // The brush tools keep this switch in their options and offer no other way.
    QVector<QCheckBox *> result;
    const QString label = i18n("Snap to Assistants");
    for (const QString &id : {BRUSH_TOOL, MULTI_BRUSH_TOOL}) {
        KoToolBase *tool = readyTool(id);
        const QList<QPointer<QWidget>> widgets = tool ? tool->optionWidgets() : QList<QPointer<QWidget>>();
        for (const QPointer<QWidget> &widget : widgets) {
            const QList<QCheckBox *> boxes = widget ? widget->findChildren<QCheckBox *>() : QList<QCheckBox *>();
            for (QCheckBox *box : boxes) {
                if (box->text() == label) {
                    result << box;
                }
            }
        }
    }
    return result;
}

bool StudioHelpers::snapping() const
{
    const QVector<QCheckBox *> boxes = snapBoxes();
    return boxes.isEmpty() ? m_snapping : boxes.first()->isChecked();
}

void StudioHelpers::setSnapping(bool on)
{
    m_snapping = on;
    const QVector<QCheckBox *> boxes = snapBoxes();
    for (QCheckBox *box : boxes) {
        box->setChecked(on);
    }
    Q_EMIT changed();
}

QRectF StudioHelpers::inView() const
{
    const KisCoordinatesConverter *converter = canvas()->coordinatesConverter();
    const QRectF page = converter->imageToDocument(QRectF(canvas()->image()->bounds()));
    const QRectF view = converter->widgetToDocument(QRectF(canvas()->canvasWidget()->rect()));
    const QRectF both = page.intersected(view);
    return both.isEmpty() ? page : both;
}

void StudioHelpers::addGuide(const QString &kind)
{
    KisPaintingAssistantFactory *factory = KisPaintingAssistantFactoryRegistry::instance()->get(kind);
    if (!factory || !canvas()) {
        return;
    }
    const QRectF view = inView();
    const QPointF c = view.center();
    const qreal w = view.width();
    const qreal h = view.height();
    const qreal r = qMin(w, h) * 0.3;

    QVector<QPointF> points;
    if (kind == QLatin1String("vanishing point")) {
        points = {c};
    } else if (kind == QLatin1String("two point")) {
        // The two vanishing points on the horizon, and a corner of a box
        points = {c - QPointF(w * 0.45, 0), c + QPointF(w * 0.45, 0), c + QPointF(0, h * 0.15)};
    } else if (kind == QLatin1String("perspective")) {
        points = {c + QPointF(-w * 0.2, -h * 0.2), c + QPointF(w * 0.2, -h * 0.2),
                  c + QPointF(w * 0.35, h * 0.25), c + QPointF(-w * 0.35, h * 0.25)};
    } else if (kind == QLatin1String("ellipse") || kind == QLatin1String("concentric ellipse")) {
        points = {c - QPointF(r, 0), c + QPointF(r, 0), c - QPointF(0, r)};
    } else {
        points = {c - QPointF(w * 0.3, 0), c + QPointF(w * 0.3, 0)};
    }

    KisPaintingAssistantSP guide(factory->createPaintingAssistant());
    for (const QPointF &point : qAsConst(points)) {
        guide->addHandle(new KisPaintingAssistantHandle(point), HandleType::NORMAL);
    }
    if (kind == QLatin1String("two point")) {
        // The handles to turn its lines by, where Krita's tool puts them
        const qreal reach = w * 0.45;
        for (const QPointF &side : {c + QPointF(0, reach), c - QPointF(0, reach)}) {
            for (int i = 0; i < 2; ++i) {
                const QLineF bar(side, points.at(i));
                guide->addHandle(new KisPaintingAssistantHandle(bar.pointAt(0.8)), HandleType::SIDE);
                guide->addHandle(new KisPaintingAssistantHandle(bar.pointAt(0.4)), HandleType::SIDE);
            }
        }
    }

    replaceGuides(canvas()->paintingAssistantsDecoration()->assistants() << guide);
    setGuidesShown(true);
    // Without it a guide is just a line to look at.
    setSnapping(true);
}

void StudioHelpers::removeGuide(int index)
{
    if (canvas()) {
        Guides guides = canvas()->paintingAssistantsDecoration()->assistants();
        if (index >= 0 && index < guides.size()) {
            guides.removeAt(index);
            replaceGuides(guides);
        }
    }
}

void StudioHelpers::removeGuides()
{
    if (canvas() && !guides().isEmpty()) {
        replaceGuides(Guides());
    }
}

void StudioHelpers::replaceGuides(const Guides &after)
{
    KisPaintingAssistantsDecorationSP decoration = canvas()->paintingAssistantsDecoration();
    const Guides before = KisPaintingAssistant::cloneAssistantList(decoration->assistants());
    decoration->deselectAssistant();
    decoration->setAssistants(after);
    m_view->undoAdapter()->addCommand(
        new GuidesCommand(canvas(), before, KisPaintingAssistant::cloneAssistantList(after)));
    canvas()->updateCanvas();
    Q_EMIT changed();
}

// ----------------------------------------------------- reference pictures

int StudioHelpers::referenceCount() const
{
    const KisReferenceImagesLayerSP layer = document() ? document()->referenceImagesLayer() : nullptr;
    return layer ? layer->referenceImages().size() : 0;
}

bool StudioHelpers::referencesShown() const
{
    return canvas() && canvas()->referenceImagesDecoration() && canvas()->referenceImagesDecoration()->visible();
}

void StudioHelpers::setReferencesShown(bool on)
{
    if (canvas() && referencesShown() != on) {
        m_view->actionCollection()->action("view_toggle_reference_images")->trigger();
        Q_EMIT changed();
    }
}

qreal StudioHelpers::referenceOpacity() const
{
    const KisReferenceImagesLayerSP layer = document() ? document()->referenceImagesLayer() : nullptr;
    const QVector<KisReferenceImage *> references = layer ? layer->referenceImages() : QVector<KisReferenceImage *>();
    return references.isEmpty() ? 1.0 : 1.0 - references.first()->transparency();
}

void StudioHelpers::setReferenceOpacity(qreal value)
{
    const KisReferenceImagesLayerSP layer = document() ? document()->referenceImagesLayer() : nullptr;
    if (layer && layer->shapeCount() > 0) {
        canvas()->addCommand(new KoShapeTransparencyCommand(layer->shapes(), 1.0 - qBound(0.0, value, 1.0)));
        Q_EMIT changed();
    }
}

void StudioHelpers::refreshFiles()
{
    const QString path = KisStudioStorage::folder(QStringLiteral("references"));
    m_hasFolder = !path.isEmpty();
    m_files.clear();
    if (m_hasFolder) {
        const QFileInfoList found = QDir(path).entryInfoList(
            {"*.png", "*.jpg", "*.jpeg", "*.webp", "*.bmp", "*.gif"}, QDir::Files | QDir::Readable, QDir::Time);
        for (const QFileInfo &file : found) {
            m_files << file.absoluteFilePath();
            if (m_files.size() == 60) {
                break;
            }
        }
    }
    Q_EMIT filesChanged();
}

void StudioHelpers::addReference(const QString &file)
{
    if (!canvas()) {
        return;
    }
    if (KisReferenceImage *reference = KisReferenceImage::fromFile(file, *canvas()->coordinatesConverter(), nullptr)) {
        showReference(reference);
    } else {
        m_view->showFloatingMessage(i18n("This picture can't be opened."), QIcon());
    }
}

void StudioHelpers::pickReference()
{
    if (!canvas()) {
        return;
    }
    KoFileDialog dialog(m_view->mainWindowAsQWidget(), KoFileDialog::OpenFile, "OpenReferenceImage");
    dialog.setCaption(i18n("Select a Reference Image"));
    const QString folder = KisStudioStorage::folder(QStringLiteral("references"));
    dialog.setDefaultDir(folder.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) : folder);
    const QString file = dialog.filename();
    if (!file.isEmpty()) {
        addReference(file);
    }
}

void StudioHelpers::showReference(KisReferenceImage *reference)
{
    // In the free corner of what is in view, big enough to see and small
    // enough to leave room for painting; each next one a little further down.
    const QRectF view = inView();
    const int others = referenceCount();
    reference->setSize(reference->size().scaled(view.size() * 0.38, Qt::KeepAspectRatio));
    const qreal step = 0.05 * (others % 6);
    reference->setPosition(view.topLeft() + QPointF(view.width() * (0.12 + step), view.height() * (0.1 + step)));
    reference->setZIndex(others);
    canvas()->addCommand(KisReferenceImagesLayer::addReferenceImages(document(), {reference}));
    setReferencesShown(true);
    Q_EMIT changed();
}

void StudioHelpers::removeReferences()
{
    KisReferenceImagesLayerSP layer = document() ? document()->referenceImagesLayer() : nullptr;
    if (layer && layer->shapeCount() > 0) {
        canvas()->addCommand(layer->removeReferenceImages(document(), layer->shapes()));
        Q_EMIT changed();
    }
}

// ---------------------------------------------------------------- filters

QVariantList StudioHelpers::filters() const
{
    static const QStringList common {"hsvadjustment", "levels", "perchannel", "colorbalance",
                                     "gaussian blur", "unsharp", "invert", "gradientmap"};
    KisFilterRegistry *registry = KisFilterRegistry::instance();
    const auto entry = [registry](const QString &id) -> QVariantMap {
        return {{"id", QString("krita_filter_" + id)}, {"name", StudioCommandModel::cleanText(registry->value(id)->menuEntry())}};
    };

    QVariantList often;
    for (const QString &id : common) {
        if (registry->contains(id)) {
            often << entry(id);
        }
    }
    QMap<QString, QVariantList> sections;
    const QList<QString> ids = registry->keys();
    for (const QString &id : ids) {
        // Only what Krita has in its menu too
        if (m_view && m_view->actionCollection()->action("krita_filter_" + id)) {
            sections[StudioCommandModel::cleanText(registry->value(id)->menuCategory().name())] << entry(id);
        }
    }
    QVariantList result {QVariantMap{{"title", i18n("Often used")}, {"filters", often}}};
    for (auto it = sections.begin(); it != sections.end(); ++it) {
        std::sort(it.value().begin(), it.value().end(), [](const QVariant &a, const QVariant &b) {
            return QString::localeAwareCompare(a.toMap().value("name").toString(), b.toMap().value("name").toString()) < 0;
        });
        result << QVariantMap{{"title", it.key()}, {"filters", it.value()}};
    }
    return result;
}

/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "StudioLayerModel.h"

#include <QImage>

#include <KisDocument.h>
#include <KisSelectionActionsAdapter.h>
#include <KisView.h>
#include <KisViewManager.h>
#include <KoColorSpace.h>
#include <KoCompositeOp.h>
#include <KoCompositeOpRegistry.h>
#include <commands/kis_node_compositeop_command.h>
#include <commands/kis_node_opacity_command.h>
#include <kis_canvas2.h>
#include <kis_group_layer.h>
#include <kis_image.h>
#include <kis_layer_properties_icons.h>
#include <kis_layer_utils.h>
#include <kis_mask.h>
#include <kis_node.h>
#include <kis_node_manager.h>
#include <kis_node_model.h>
#include <kis_processing_applicator.h>
#include <kis_shape_controller.h>

namespace {
const int THUMBNAIL = 96;
}

StudioLayerModel::StudioLayerModel(KisViewManager *view, QObject *parent)
    : QAbstractListModel(parent)
    , m_view(view)
    , m_source(new KisNodeModel(this))
{
    m_source->setPreferredThumnalSize(THUMBNAIL);
    m_rebuildTimer.setSingleShot(true);
    m_rebuildTimer.setInterval(0);
    connect(&m_rebuildTimer, &QTimer::timeout, this, &StudioLayerModel::rebuild);

    connect(m_source, &QAbstractItemModel::modelReset, this, &StudioLayerModel::scheduleRebuild);
    connect(m_source, &QAbstractItemModel::rowsInserted, this, &StudioLayerModel::scheduleRebuild);
    connect(m_source, &QAbstractItemModel::rowsRemoved, this, &StudioLayerModel::scheduleRebuild);
    connect(m_source, &QAbstractItemModel::rowsMoved, this, &StudioLayerModel::scheduleRebuild);
    connect(m_source, &QAbstractItemModel::dataChanged, this, [this] {
        if (m_live && !m_rows.isEmpty()) {
            ++m_revision;
            Q_EMIT dataChanged(index(0), index(m_rows.size() - 1));
        }
        Q_EMIT activeChanged();
    });

    auto activeMoved = [this](KisNodeSP) {
        if (!m_rows.isEmpty()) {
            Q_EMIT dataChanged(index(0), index(m_rows.size() - 1), {ActiveRole});
        }
        Q_EMIT activeChanged();
    };
    connect(view->nodeManager(), &KisNodeManager::sigNodeActivated, this, activeMoved);
    connect(view->nodeManager(), &KisNodeManager::sigUiNeedChangeActiveNode, this, activeMoved);
    connect(view->nodeManager(), &KisNodeManager::sigUiNeedChangeSelectedNodes, this, [this] {
        if (m_selecting && !m_rows.isEmpty()) {
            Q_EMIT dataChanged(index(0), index(m_rows.size() - 1), {SelectedRole});
        }
        Q_EMIT selectionChanged();
    });
}

StudioLayerModel::~StudioLayerModel()
{
    m_source->setIdleTaskManager(nullptr);
    m_source->setDummiesFacade(nullptr, nullptr, nullptr, nullptr, nullptr);
}

void StudioLayerModel::attach()
{
    KisImageWSP image = m_view ? m_view->image() : nullptr;
    if (image == m_image) {
        return;
    }
    m_source->setIdleTaskManager(nullptr);
    m_source->setDummiesFacade(nullptr, nullptr, nullptr, nullptr, nullptr);
    m_selectionAdapter.reset();
    m_image = image;
    m_selecting = false;
    Q_EMIT selectionChanged();

    KisDocument *document = m_view ? m_view->document() : nullptr;
    KisShapeController *controller = document ? dynamic_cast<KisShapeController *>(document->shapeController()) : nullptr;
    if (image && controller) {
        m_selectionAdapter.reset(new KisSelectionActionsAdapter(m_view->selectionManager()));
        m_source->setDummiesFacade(controller, image, controller, m_selectionAdapter.data(), m_view->nodeManager());
        if (m_live) {
            m_source->setIdleTaskManager(m_view->idleTasksManager());
        }
        // Drop the model's hold on the document before the document goes away.
        connect(image.data(), &KisImage::sigAboutToBeDeleted, this, [this] {
            m_source->setIdleTaskManager(nullptr);
            m_source->setDummiesFacade(nullptr, nullptr, nullptr, nullptr, nullptr);
            m_image = nullptr;
            scheduleRebuild();
        });
    }
    rebuild();
}

void StudioLayerModel::setLive(bool live)
{
    if (m_live == live) {
        return;
    }
    m_live = live;
    m_source->setIdleTaskManager(live && m_view && m_image ? m_view->idleTasksManager() : nullptr);
    if (live) {
        rebuild();
    } else {
        // Closing the panel ends selecting, so that later commands don't
        // change layers nobody remembers having chosen.
        setSelecting(false);
    }
}

void StudioLayerModel::scheduleRebuild()
{
    m_rebuildTimer.start();
}

void StudioLayerModel::rebuild()
{
    beginResetModel();
    m_rows.clear();
    if (m_image) {
        collect(QModelIndex(), 0);
    }
    ++m_revision;
    endResetModel();
    Q_EMIT activeChanged();
}

void StudioLayerModel::collect(const QModelIndex &parent, int depth)
{
    const int count = m_source->rowCount(parent);
    for (int i = 0; i < count; ++i) {
        const QModelIndex index = m_source->index(i, 0, parent);
        KisNodeSP node = m_source->nodeFromIndex(index);
        if (!node) {
            continue;
        }
        m_rows << Row{QPersistentModelIndex(index), depth};
        if (!node->collapsed()) {
            collect(index, depth + 1);
        }
    }
}

KisNodeSP StudioLayerModel::nodeAt(int row) const
{
    if (row < 0 || row >= m_rows.size() || !m_rows.at(row).index.isValid()) {
        return nullptr;
    }
    return m_source->nodeFromIndex(m_rows.at(row).index);
}

KisNodeSP StudioLayerModel::activeNode() const
{
    return m_view && m_image ? m_view->nodeManager()->activeNode() : nullptr;
}

int StudioLayerModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QHash<int, QByteArray> StudioLayerModel::roleNames() const
{
    return {{NameRole, "name"}, {DepthRole, "depth"}, {VisibleRole, "shown"}, {LockedRole, "locked"},
            {GroupRole, "isGroup"}, {CollapsedRole, "isCollapsed"}, {ActiveRole, "isActive"},
            {MaskRole, "isMask"}, {InfoRole, "info"}, {ThumbRole, "thumb"},
            {SelectedRole, "isSelected"}};
}

QVariant StudioLayerModel::data(const QModelIndex &index, int role) const
{
    KisNodeSP node = nodeAt(index.row());
    if (!node) {
        return QVariant();
    }
    switch (role) {
    case NameRole:
        return node->name();
    case DepthRole:
        return m_rows.at(index.row()).depth;
    case VisibleRole:
        return node->visible();
    case LockedRole:
        return node->userLocked();
    case GroupRole:
        return node->childCount() > 0 || node->inherits("KisGroupLayer");
    case CollapsedRole:
        return node->collapsed();
    case ActiveRole:
        return node == activeNode();
    case SelectedRole:
        return isSelected(node);
    case MaskRole:
        return node->inherits("KisMask");
    case InfoRole: {
        const QString mode = KoCompositeOpRegistry::instance().getKoID(node->compositeOpId()).name();
        const int percent = qRound(node->opacity() * 100.0 / 255.0);
        QString info = node->compositeOpId() == COMPOSITE_OVER ? QString() : mode;
        if (percent != 100) {
            info += (info.isEmpty() ? QString() : QStringLiteral(", ")) + QString::number(percent) + QLatin1Char('%');
        }
        return info;
    }
    case ThumbRole:
        // The revision makes QML fetch the picture again after a change.
        return QStringLiteral("image://studio/layer/%1/%2").arg(index.row()).arg(m_revision);
    default:
        return QVariant();
    }
}

QImage StudioLayerModel::thumbnail(int row) const
{
    if (row < 0 || row >= m_rows.size() || !m_rows.at(row).index.isValid()) {
        return QImage();
    }
    return m_source->data(m_rows.at(row).index, KisNodeModel::BeginThumbnailRole + THUMBNAIL).value<QImage>();
}

// ------------------------------------------------------- the active layer

int StudioLayerModel::activeRow() const
{
    KisNodeSP active = activeNode();
    for (int i = 0; active && i < m_rows.size(); ++i) {
        if (nodeAt(i) == active) {
            return i;
        }
    }
    return -1;
}

qreal StudioLayerModel::activeOpacity() const
{
    KisNodeSP node = activeNode();
    return node ? node->opacity() / 255.0 : 1.0;
}

void StudioLayerModel::setActiveOpacity(qreal value)
{
    const KisNodeList nodes = targets();
    const int opacity = qBound(0, qRound(value * 255.0), 255);
    if (nodes.size() == 1) {
        m_view->nodeManager()->setNodeOpacity(nodes.first(), opacity);
    } else if (nodes.size() > 1) {
        // One undo step for all of them
        KisProcessingApplicator applicator(m_image, nullptr, KisProcessingApplicator::NONE, KisImageSignalVector(),
                                           kundo2_i18n("Change Layer Opacity"));
        for (KisNodeSP node : nodes) {
            if (node->opacity() != opacity) {
                applicator.applyCommand(new KisNodeOpacityCommand(node, opacity));
            }
        }
        applicator.end();
    }
    Q_EMIT activeChanged();
}

QString StudioLayerModel::activeBlendMode() const
{
    KisNodeSP node = activeNode();
    return node ? node->compositeOpId() : QString();
}

QString StudioLayerModel::activeBlendName() const
{
    KisNodeSP node = activeNode();
    return node ? KoCompositeOpRegistry::instance().getKoID(node->compositeOpId()).name() : QString();
}

bool StudioLayerModel::activeAlphaLocked() const
{
    KisNodeSP node = activeNode();
    return node && KisLayerPropertiesIcons::nodeProperty(node, KisLayerPropertiesIcons::alphaLocked, false).toBool();
}

bool StudioLayerModel::activeClipped() const
{
    KisNodeSP node = activeNode();
    return node && KisLayerPropertiesIcons::nodeProperty(node, KisLayerPropertiesIcons::inheritAlpha, false).toBool();
}

bool StudioLayerModel::activeLocked() const
{
    KisNodeSP node = activeNode();
    return node && node->userLocked();
}

// ------------------------------------------------- several layers at once

KisNodeList StudioLayerModel::targets() const
{
    KisNodeSP active = activeNode();
    if (!active) {
        return KisNodeList();
    }
    const KisNodeList nodes = m_selecting ? m_view->nodeManager()->selectedNodes() : KisNodeList();
    return nodes.isEmpty() ? KisNodeList{active} : nodes;
}

bool StudioLayerModel::isSelected(KisNodeSP node) const
{
    return m_selecting && targets().contains(node);
}

int StudioLayerModel::selectedCount() const
{
    return m_selecting ? targets().size() : 0;
}

void StudioLayerModel::setSelecting(bool on)
{
    if (m_selecting == on) {
        return;
    }
    // Both start and end with just the layer that is painted on.
    m_selecting = on;
    if (KisNodeSP active = activeNode()) {
        select({active});
    }
    if (!m_rows.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(m_rows.size() - 1), {SelectedRole});
    }
    Q_EMIT selectionChanged();
}

void StudioLayerModel::select(const KisNodeList &nodes)
{
    // Activating a layer makes Krita's layer docker select only that one, so
    // it has to come before the selection.
    if (!nodes.contains(activeNode())) {
        m_view->nodeManager()->slotNonUiActivatedNode(nodes.last());
    }
    m_view->nodeManager()->slotSetSelectedNodes(nodes);
}

void StudioLayerModel::toggleSelected(int row)
{
    KisNodeSP node = nodeAt(row);
    if (!node) {
        return;
    }
    KisNodeList nodes = targets();
    if (!nodes.contains(node)) {
        nodes << node;
    } else if (nodes.size() > 1) {
        nodes.removeAll(node);
    }
    select(nodes);
}

void StudioLayerModel::selectAll()
{
    KisNodeList nodes;
    for (int i = 0; i < m_rows.size(); ++i) {
        // Without masks: they can't be moved or grouped together with layers.
        KisNodeSP node = nodeAt(i);
        if (node && !node->inherits("KisMask")) {
            nodes << node;
        }
    }
    if (!nodes.isEmpty()) {
        select(nodes);
    }
}

// ---------------------------------------------------------------- editing

void StudioLayerModel::activate(int row)
{
    if (KisNodeSP node = nodeAt(row)) {
        // "NonUi" also tells Krita's own layer docker, which we are not.
        m_view->nodeManager()->slotNonUiActivatedNode(node);
    }
}

void StudioLayerModel::toggleVisible(int row)
{
    if (KisNodeSP node = nodeAt(row)) {
        KisLayerPropertiesIcons::setNodePropertyAutoUndo(
            node, KisLayerPropertiesIcons::visible, !node->visible(), m_image);
    }
}

void StudioLayerModel::toggleCollapsed(int row)
{
    if (KisNodeSP node = nodeAt(row)) {
        node->setCollapsed(!node->collapsed());
        rebuild();
    }
}

void StudioLayerModel::rename(int row, const QString &name)
{
    KisNodeSP node = nodeAt(row);
    if (node && !name.trimmed().isEmpty()) {
        m_view->nodeManager()->setNodeName(node, name.trimmed());
    }
}

void StudioLayerModel::moveAbove(int row, int target)
{
    KisNodeSP node = nodeAt(row);
    if (!node || row == target) {
        return;
    }
    if (target >= m_rows.size()) {
        move(node, m_image->root(), nullptr);
    } else if (KisNodeSP above = nodeAt(target)) { // ends up directly below the moved layer
        move(node, above->parent(), above);
    }
}

void StudioLayerModel::moveInto(int row, int group)
{
    KisNodeSP parent = nodeAt(group);
    if (parent) {
        move(nodeAt(row), parent, parent->lastChild());
    }
}

void StudioLayerModel::move(KisNodeSP grabbed, KisNodeSP parent, KisNodeSP above)
{
    if (!grabbed || !parent) {
        return;
    }
    KisNodeList nodes = isSelected(grabbed) ? targets() : KisNodeList{grabbed};
    // What is inside a selected group moves along with it anyway.
    KisLayerUtils::filterMergeableNodes(nodes, true);

    for (KisNodeSP node : qAsConst(nodes)) {
        if (!m_view->nodeManager()->canModifyLayer(node) || !parent->allowAsChild(node)) {
            return;
        }
        // A group cannot go inside itself.
        for (KisNodeSP p = parent; p; p = p->parent()) {
            if (p == node) {
                return;
            }
        }
    }
    while (above && nodes.contains(above)) {
        above = above->prevSibling();
    }
    m_view->nodeManager()->moveNodesDirect(nodes, parent, above);
}

QVariantList StudioLayerModel::blendModes(bool all) const
{
    static const QStringList common {
        COMPOSITE_OVER, COMPOSITE_MULT, COMPOSITE_SCREEN, COMPOSITE_OVERLAY, COMPOSITE_SOFT_LIGHT_SVG,
        COMPOSITE_HARD_LIGHT, COMPOSITE_DARKEN, COMPOSITE_LIGHTEN, COMPOSITE_BURN, COMPOSITE_DODGE,
        COMPOSITE_ADD, COMPOSITE_HUE, COMPOSITE_SATURATION, COMPOSITE_COLOR, COMPOSITE_LUMINIZE};

    KisNodeSP node = activeNode();
    const KoColorSpace *space = node ? node->colorSpace() : nullptr;
    const KoCompositeOpRegistry &registry = KoCompositeOpRegistry::instance();

    QVariantList result;
    if (!all) {
        for (const QString &id : common) {
            const KoID op = registry.getKoID(id);
            if (!space || registry.colorSpaceHasCompositeOp(space, op)) {
                result << QVariantMap{{"id", id}, {"name", op.name()}, {"category", QString()}};
            }
        }
        return result;
    }
    const KoIDList categories = registry.getCategories();
    for (const KoID &category : categories) {
        const KoIDList ops = registry.getCompositeOps(category, space);
        for (const KoID &op : ops) {
            result << QVariantMap{{"id", op.id()}, {"name", op.name()}, {"category", category.name()}};
        }
    }
    return result;
}

void StudioLayerModel::setBlendMode(const QString &id)
{
    KisNodeList nodes = targets();
    for (int i = nodes.size() - 1; i >= 0; --i) {
        const KoColorSpace *space = nodes.at(i)->colorSpace();
        if (!space || !space->hasCompositeOp(id)) {
            nodes.removeAt(i);
        }
    }
    if (nodes.size() == 1) {
        m_view->nodeManager()->setNodeCompositeOp(nodes.first(), nodes.first()->colorSpace()->compositeOp(id));
    } else if (nodes.size() > 1) {
        KisProcessingApplicator applicator(m_image, nullptr, KisProcessingApplicator::NONE, KisImageSignalVector(),
                                           kundo2_i18n("Change Blending Mode"));
        for (KisNodeSP node : qAsConst(nodes)) {
            if (node->compositeOpId() != id) {
                applicator.applyCommand(new KisNodeCompositeOpCommand(node, id));
            }
        }
        applicator.end();
    }
    Q_EMIT activeChanged();
}

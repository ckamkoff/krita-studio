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
#include <kis_canvas2.h>
#include <kis_group_layer.h>
#include <kis_image.h>
#include <kis_layer_properties_icons.h>
#include <kis_mask.h>
#include <kis_node.h>
#include <kis_node_manager.h>
#include <kis_node_model.h>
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
            {MaskRole, "isMask"}, {InfoRole, "info"}, {ThumbRole, "thumb"}};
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
    if (KisNodeSP node = activeNode()) {
        m_view->nodeManager()->setNodeOpacity(node, qBound(0, qRound(value * 255.0), 255));
        Q_EMIT activeChanged();
    }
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
    if (!node || row == target || !m_view->nodeManager()->canModifyLayer(node)) {
        return;
    }

    KisNodeSP parent;
    KisNodeSP above; // the sibling that ends up directly below the moved layer
    if (target >= m_rows.size()) {
        parent = m_image->root();
    } else {
        above = nodeAt(target);
        parent = above ? above->parent() : nullptr;
    }
    // A group cannot go inside itself.
    for (KisNodeSP p = parent; p; p = p->parent()) {
        if (p == node) {
            return;
        }
    }
    if (parent && above != node && parent->allowAsChild(node)) {
        m_view->nodeManager()->moveNodesDirect({node}, parent, above);
    }
}

void StudioLayerModel::moveInto(int row, int group)
{
    KisNodeSP node = nodeAt(row);
    KisNodeSP parent = nodeAt(group);
    if (!node || !parent || node == parent || !m_view->nodeManager()->canModifyLayer(node)) {
        return;
    }
    for (KisNodeSP p = parent; p; p = p->parent()) {
        if (p == node) {
            return;
        }
    }
    if (parent->allowAsChild(node)) {
        m_view->nodeManager()->moveNodesDirect({node}, parent, parent->lastChild());
    }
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
    KisNodeSP node = activeNode();
    if (node && node->colorSpace() && node->colorSpace()->hasCompositeOp(id)) {
        m_view->nodeManager()->setNodeCompositeOp(node, node->colorSpace()->compositeOp(id));
        Q_EMIT activeChanged();
    }
}

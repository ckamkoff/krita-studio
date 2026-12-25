/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef STUDIO_LAYER_MODEL_H
#define STUDIO_LAYER_MODEL_H

#include <QAbstractListModel>
#include <QPersistentModelIndex>
#include <QPointer>
#include <QScopedPointer>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QVector>

#include <kis_types.h>

class KisNodeModel;
class KisSelectionActionsAdapter;
class KisViewManager;

/**
 * Krita's layer tree as a flat, top-first list with a depth per row.
 *
 * It sits on Krita's own KisNodeModel, which already tracks every way a layer
 * can change and caches thumbnails, instead of watching the image ourselves.
 */
class StudioLayerModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int activeRow READ activeRow NOTIFY activeChanged)
    Q_PROPERTY(qreal activeOpacity READ activeOpacity WRITE setActiveOpacity NOTIFY activeChanged)
    Q_PROPERTY(QString activeBlendMode READ activeBlendMode NOTIFY activeChanged)
    Q_PROPERTY(QString activeBlendName READ activeBlendName NOTIFY activeChanged)
    Q_PROPERTY(bool activeAlphaLocked READ activeAlphaLocked NOTIFY activeChanged)
    Q_PROPERTY(bool activeClipped READ activeClipped NOTIFY activeChanged)
    Q_PROPERTY(bool activeLocked READ activeLocked NOTIFY activeChanged)
    /// While this is on, tapping a layer adds it to the selection or takes it out.
    Q_PROPERTY(bool selecting READ selecting WRITE setSelecting NOTIFY selectionChanged)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)
public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        DepthRole,
        VisibleRole,
        LockedRole,
        GroupRole,
        CollapsedRole,
        ActiveRole,
        MaskRole,
        InfoRole,
        ThumbRole,
        SelectedRole
    };

    StudioLayerModel(KisViewManager *view, QObject *parent);
    ~StudioLayerModel() override;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role) const override;

    /// Follow the active document.
    void attach();
    /// Thumbnails are only refreshed while the panel is on screen.
    void setLive(bool live);
    QImage thumbnail(int row) const;

    int activeRow() const;
    qreal activeOpacity() const;
    void setActiveOpacity(qreal value);
    QString activeBlendMode() const;
    QString activeBlendName() const;
    bool activeAlphaLocked() const;
    bool activeClipped() const;
    bool activeLocked() const;

    bool selecting() const { return m_selecting; }
    void setSelecting(bool on);
    int selectedCount() const;

    Q_INVOKABLE void activate(int row);
    Q_INVOKABLE void toggleSelected(int row);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void toggleVisible(int row);
    Q_INVOKABLE void toggleCollapsed(int row);
    Q_INVOKABLE void rename(int row, const QString &name);
    // Moving a selected layer takes the other selected ones along.
    /// Put a layer directly above the layer now at "target"; row count = bottom.
    Q_INVOKABLE void moveAbove(int row, int target);
    Q_INVOKABLE void moveInto(int row, int group);

    Q_INVOKABLE QVariantList blendModes(bool all) const;
    Q_INVOKABLE void setBlendMode(const QString &id);

Q_SIGNALS:
    void activeChanged();
    void selectionChanged();

private:
    void scheduleRebuild();
    void rebuild();
    void collect(const QModelIndex &parent, int depth);
    KisNodeSP nodeAt(int row) const;
    KisNodeSP activeNode() const;
    /// The layers that a command works on: the selected ones, or the active one.
    KisNodeList targets() const;
    bool isSelected(KisNodeSP node) const;
    void select(const KisNodeList &nodes);
    void move(KisNodeSP grabbed, KisNodeSP parent, KisNodeSP above);

    struct Row {
        QPersistentModelIndex index;
        int depth;
    };

    QPointer<KisViewManager> m_view;
    KisNodeModel *m_source;
    QScopedPointer<KisSelectionActionsAdapter> m_selectionAdapter;
    KisImageWSP m_image;
    QVector<Row> m_rows;
    QTimer m_rebuildTimer;
    int m_revision {0};
    bool m_live {false};
    bool m_selecting {false};
};

#endif

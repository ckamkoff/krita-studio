/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef STUDIO_MODELS_H
#define STUDIO_MODELS_H

#include <QAbstractListModel>
#include <QHash>
#include <QIdentityProxyModel>
#include <QPointer>
#include <QUrl>
#include <QVector>

#include <kis_types.h>

class QAction;
class QMenu;
class KisTagFilterResourceProxyModel;
class KisTagModel;
class KisViewManager;
class KoToolAction;

/// Brush presets, filtered by tag and search text.
class StudioPresetModel : public QIdentityProxyModel
{
    Q_OBJECT
public:
    enum Roles { NameRole = Qt::UserRole + 500, ResourceIdRole };

    explicit StudioPresetModel(QObject *parent);
    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role) const override;

    static QString cleanName(QString name);
    KisPaintOpPresetSP presetAt(int row) const;
    KisTagFilterResourceProxyModel *filter() const { return m_filter; }

    Q_INVOKABLE void setSearch(const QString &text);
    Q_INVOKABLE int rowOf(int resourceId) const;

private:
    KisTagFilterResourceProxyModel *m_filter;
};

/// Brush tags (Krita's own: "Ink", "Paint", "Sketch"...).
class StudioTagModel : public QIdentityProxyModel
{
    Q_OBJECT
    Q_PROPERTY(int current READ current WRITE setCurrent NOTIFY currentChanged)
public:
    StudioTagModel(StudioPresetModel *presets, QObject *parent);
    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role) const override;

    int current() const { return m_current; }
    void setCurrent(int row);

Q_SIGNALS:
    void currentChanged();

private:
    KisTagModel *m_tags;
    StudioPresetModel *m_presets;
    int m_current {0};
};

/// Every tool in Krita's toolbox, in toolbox order.
class StudioToolModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles { ToolIdRole = Qt::UserRole + 1, TextRole, SectionRole };

    explicit StudioToolModel(QObject *parent);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role) const override;

    void rebuild();
    bool contains(const QString &id) const;
    QString toolText(const QString &id) const;
    QString toolIcon(const QString &id) const;

private:
    KoToolAction *find(const QString &id) const;
    static QString sectionTitle(const QString &section);
    QVector<KoToolAction *> m_tools;
};

/// Every entry in Krita's menus as one searchable list, so nothing the
/// desktop interface can do is out of reach.
class StudioCommandModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY searchChanged)
    Q_PROPERTY(QString menu READ menu WRITE setMenu NOTIFY searchChanged)
    Q_PROPERTY(QStringList menus READ menus NOTIFY menusChanged)
public:
    enum Roles { CommandIdRole = Qt::UserRole + 1, TextRole, PathRole, EnabledRole, CheckedRole, AssignableRole };

    StudioCommandModel(KisViewManager *view, QObject *parent);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role) const override;

    void rebuild();
    static QString cleanText(QString text);

    QString search() const { return m_search; }
    void setSearch(const QString &text);
    QString menu() const { return m_menu; }
    void setMenu(const QString &menu);
    /// By Krita's internal menu name ("Layer"), which is the same in every language.
    void setMenuByName(const QString &name);
    QStringList menus() const { return m_menus; }

    Q_INVOKABLE void run(int row);

Q_SIGNALS:
    void searchChanged();
    void menusChanged();

private:
    struct Entry {
        QPointer<QAction> action;
        QString id;
        QString text;
        QString path;
        QString top;
    };
    void collect(QMenu *menu, const QString &path, const QString &top, int depth);
    void refilter();

    QPointer<KisViewManager> m_view;
    QVector<Entry> m_all;
    QVector<int> m_shown;
    QString m_search;
    QString m_menu;
    QStringList m_menus;
    QHash<QString, QString> m_menuNames;
};

/**
 * The place where other Krita Studio plugins (paper, QuickShape, ColorDrop...)
 * put their controls, without linking against this plugin. On any KisAction:
 *
 *   action->setProperty("studioTouchSection", "Paper");       // required
 *   action->setProperty("studioTouchOrder", 10);              // optional
 *   action->setProperty("studioTouchPanel", QUrl("qrc:/paper/PaperPanel.qml"));
 *   action->setProperty("studioTouchObject", QVariant::fromValue<QObject *>(controller));
 *
 * Without a panel the action shows as a button (a switch if checkable). With a
 * panel, that QML file is loaded in its place, with the object as "feature".
 */
class StudioFeatureModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Roles { ActionIdRole = Qt::UserRole + 1, SectionRole, PanelRole, ObjectRole, CheckableRole };

    StudioFeatureModel(KisViewManager *view, QObject *parent);
    int count() const { return m_actions.size(); }
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role) const override;
    void rebuild();

Q_SIGNALS:
    void countChanged();

private:
    QPointer<KisViewManager> m_view;
    QVector<QPointer<QAction>> m_actions;
};

#endif

/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "StudioModels.h"
#include "StudioBridge.h"

#include <algorithm>

#include <QAction>
#include <QMenu>
#include <QMenuBar>

#include <kactioncollection.h>
#include <klocalizedstring.h>

#include <KoCanvasController.h>
#include <KisMainWindow.h>
#include <KisResourceModel.h>
#include <KisResourceTypes.h>
#include <KisTagFilterResourceProxyModel.h>
#include <KisTagModel.h>
#include <KisViewManager.h>
#include <KoToolManager.h>
#include <kis_paintop_preset.h>

// ---------------------------------------------------------------- presets

StudioPresetModel::StudioPresetModel(QObject *parent)
    : QIdentityProxyModel(parent)
    , m_filter(new KisTagFilterResourceProxyModel(ResourceType::PaintOpPresets, this))
{
    setSourceModel(m_filter);
}

QHash<int, QByteArray> StudioPresetModel::roleNames() const
{
    return {{NameRole, "name"}, {ResourceIdRole, "resourceId"}};
}

QVariant StudioPresetModel::data(const QModelIndex &index, int role) const
{
    if (role == NameRole) {
        return cleanName(QIdentityProxyModel::data(index, Qt::UserRole + KisAbstractResourceModel::Name).toString());
    }
    if (role == ResourceIdRole) {
        return QIdentityProxyModel::data(index, Qt::UserRole + KisAbstractResourceModel::Id);
    }
    return QIdentityProxyModel::data(index, role);
}

QString StudioPresetModel::cleanName(QString name)
{
    // Preset names look like "b)_Basic-1"; the prefix is only for sorting.
    const int bracket = name.indexOf(QLatin1Char(')'));
    if (bracket > 0 && bracket <= 2) {
        name = name.mid(bracket + 1);
    }
    return name.replace(QLatin1Char('_'), QLatin1Char(' ')).trimmed();
}

KisPaintOpPresetSP StudioPresetModel::presetAt(int row) const
{
    return m_filter->resourceForIndex(m_filter->index(row, 0)).dynamicCast<KisPaintOpPreset>();
}

void StudioPresetModel::setSearch(const QString &text)
{
    m_filter->setSearchText(text);
}

int StudioPresetModel::rowOf(int resourceId) const
{
    const QModelIndex index = m_filter->indexForResourceId(resourceId);
    return index.isValid() ? index.row() : -1;
}

// ------------------------------------------------------------------- tags

StudioTagModel::StudioTagModel(StudioPresetModel *presets, QObject *parent)
    : QIdentityProxyModel(parent)
    , m_tags(new KisTagModel(ResourceType::PaintOpPresets, this))
    , m_presets(presets)
{
    m_tags->sort(KisAllTagsModel::Name);
    setSourceModel(m_tags);
}

QHash<int, QByteArray> StudioTagModel::roleNames() const
{
    return {{Qt::DisplayRole, "name"}};
}

QVariant StudioTagModel::data(const QModelIndex &index, int role) const
{
    return QIdentityProxyModel::data(index, role);
}

void StudioTagModel::setCurrent(int row)
{
    if (row == m_current) {
        return;
    }
    m_current = row;
    m_presets->filter()->setTagFilter(m_tags->tagForIndex(m_tags->index(row, 0)));
    Q_EMIT currentChanged();
}

// ------------------------------------------------------------------ tools

StudioToolModel::StudioToolModel(QObject *parent)
    : QAbstractListModel(parent)
{
    connect(KoToolManager::instance(), &KoToolManager::changedTool, this, [this] {
        if (m_tools.isEmpty()) {
            rebuild();
        }
    });
}

namespace {
int sectionOrder(const QString &section)
{
    // ToolBoxSection ids start with their order number ("0 Krita/Shape").
    static const QStringList order {"0 Krita/Shape", "3 Krita/Fill", "5 Krita/Select", "2 Krita/Transform",
                                    "4 Krita/View", "main", "navigation"};
    const int i = order.indexOf(section);
    return i < 0 ? order.size() : i;
}
}

void StudioToolModel::rebuild()
{
    QVector<KoToolAction *> tools = QVector<KoToolAction *>::fromList(KoToolManager::instance()->toolActionList());
    std::stable_sort(tools.begin(), tools.end(), [](KoToolAction *a, KoToolAction *b) {
        const int sa = sectionOrder(a->section());
        const int sb = sectionOrder(b->section());
        return sa != sb ? sa < sb : a->priority() < b->priority();
    });
    if (tools == m_tools) {
        return;
    }
    beginResetModel();
    m_tools = tools;
    endResetModel();
}

int StudioToolModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_tools.size();
}

QHash<int, QByteArray> StudioToolModel::roleNames() const
{
    return {{ToolIdRole, "toolId"}, {TextRole, "text"}, {SectionRole, "section"}};
}

QString StudioToolModel::sectionTitle(const QString &section)
{
    if (section.endsWith(QLatin1String("Shape"))) return i18n("Paint and draw");
    if (section == QLatin1String("main")) return i18n("Vector and text");
    if (section.endsWith(QLatin1String("Transform"))) return i18n("Move and transform");
    if (section.endsWith(QLatin1String("Fill"))) return i18n("Fill and color");
    if (section.endsWith(QLatin1String("View"))) return i18n("Guides and references");
    if (section.endsWith(QLatin1String("Select"))) return i18n("Select");
    return i18n("Zoom and pan");
}

QVariant StudioToolModel::data(const QModelIndex &index, int role) const
{
    if (index.row() < 0 || index.row() >= m_tools.size()) {
        return QVariant();
    }
    KoToolAction *tool = m_tools.at(index.row());
    switch (role) {
    case ToolIdRole:
        return tool->id();
    case TextRole:
        return toolText(tool->id());
    case SectionRole:
        return sectionTitle(tool->section());
    default:
        return QVariant();
    }
}

KoToolAction *StudioToolModel::find(const QString &id) const
{
    // The list is empty until the first canvas exists.
    const QList<KoToolAction *> live = m_tools.isEmpty() ? KoToolManager::instance()->toolActionList()
                                                         : m_tools.toList();
    for (KoToolAction *tool : live) {
        if (tool->id() == id) {
            return tool;
        }
    }
    return nullptr;
}

bool StudioToolModel::contains(const QString &id) const
{
    return find(id);
}

QString StudioToolModel::toolText(const QString &id) const
{
    KoToolAction *tool = find(id);
    if (!tool) {
        return QString();
    }
    QString text = StudioCommandModel::cleanText(tool->toolTip()).section(QLatin1Char('\n'), 0, 0).section(QLatin1Char(':'), 0, 0).trimmed();
    if (id == QLatin1String("KisToolTransform")) {
        return i18n("Transform"); // its tooltip is a whole sentence
    }
    // The panel already says "tools" and "select"; short names fit the buttons.
    for (const QString &suffix : {QStringLiteral(" Tool"), QStringLiteral(" Selection")}) {
        if (text.endsWith(suffix)) {
            text.chop(suffix.size());
        }
    }
    return text;
}

QString StudioToolModel::toolIcon(const QString &id) const
{
    KoToolAction *tool = find(id);
    return tool ? tool->iconName() : QString();
}

// --------------------------------------------------------------- commands

StudioCommandModel::StudioCommandModel(KisViewManager *view, QObject *parent)
    : QAbstractListModel(parent)
    , m_view(view)
{
}

QString StudioCommandModel::cleanText(QString text)
{
    // "&File" -> "File", "Save && close" -> "Save & close"
    text.replace(QLatin1String("&&"), QString(QChar(1)));
    text.remove(QLatin1Char('&'));
    text.replace(QChar(1), QLatin1Char('&'));
    return text;
}

void StudioCommandModel::rebuild()
{
    KisMainWindow *window = m_view ? m_view->mainWindow() : nullptr;
    if (!window) {
        return;
    }
    m_all.clear();
    m_menus.clear();
    const QList<QAction *> tops = window->menuBar()->actions();
    for (QAction *top : tops) {
        if (top->menu()) {
            const QString title = cleanText(top->text());
            const int before = m_all.size();
            collect(top->menu(), title, title, 0);
            if (m_all.size() > before) {
                m_menus << title;
                m_menuNames.insert(top->menu()->objectName().toLower(), title);
            }
        }
    }
    m_search.clear();
    m_menu = m_menus.value(0);
    Q_EMIT menusChanged();
    Q_EMIT searchChanged();
    refilter();
}

void StudioCommandModel::collect(QMenu *menu, const QString &path, const QString &top, int depth)
{
    if (depth > 4) {
        return;
    }
    // Several Krita menus (Window, Recent) fill themselves when they open.
    Q_EMIT menu->aboutToShow();
    const QList<QAction *> actions = menu->actions();
    for (QAction *action : actions) {
        if (action->isSeparator() || !action->isVisible()) {
            continue;
        }
        const QString text = cleanText(action->text());
        if (action->menu()) {
            collect(action->menu(), path + QStringLiteral("  ›  ") + text, top, depth + 1);
        } else if (!text.isEmpty()) {
            m_all << Entry{action, action->objectName(), text, path, top};
        }
    }
    Q_EMIT menu->aboutToHide();
}

void StudioCommandModel::setSearch(const QString &text)
{
    if (m_search == text) {
        return;
    }
    m_search = text;
    Q_EMIT searchChanged();
    refilter();
}

void StudioCommandModel::setMenu(const QString &menu)
{
    m_menu = menu;
    m_search.clear();
    Q_EMIT searchChanged();
    refilter();
}

void StudioCommandModel::setMenuByName(const QString &name)
{
    const QString title = m_menuNames.value(name.toLower());
    if (!title.isEmpty()) {
        setMenu(title);
    }
}

void StudioCommandModel::refilter()
{
    beginResetModel();
    m_shown.clear();
    const QStringList words = m_search.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (int i = 0; i < m_all.size(); ++i) {
        const Entry &entry = m_all.at(i);
        if (words.isEmpty()) {
            if (entry.top == m_menu) {
                m_shown << i;
            }
            continue;
        }
        const QString haystack = entry.path + QLatin1Char(' ') + entry.text;
        const bool match = std::all_of(words.begin(), words.end(), [&](const QString &word) {
            return haystack.contains(word, Qt::CaseInsensitive);
        });
        if (match) {
            m_shown << i;
        }
    }
    if (!words.isEmpty()) {
        // Names that start with what was typed come first.
        std::stable_sort(m_shown.begin(), m_shown.end(), [&](int a, int b) {
            const bool sa = m_all.at(a).text.startsWith(words.first(), Qt::CaseInsensitive);
            const bool sb = m_all.at(b).text.startsWith(words.first(), Qt::CaseInsensitive);
            return sa && !sb;
        });
    }
    endResetModel();
}

int StudioCommandModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_shown.size();
}

QHash<int, QByteArray> StudioCommandModel::roleNames() const
{
    return {{CommandIdRole, "commandId"}, {TextRole, "text"}, {PathRole, "path"},
            {EnabledRole, "available"}, {CheckedRole, "ticked"}, {AssignableRole, "assignable"}};
}

QVariant StudioCommandModel::data(const QModelIndex &index, int role) const
{
    if (index.row() < 0 || index.row() >= m_shown.size()) {
        return QVariant();
    }
    const Entry &entry = m_all.at(m_shown.at(index.row()));
    switch (role) {
    case CommandIdRole:
        return entry.id;
    case TextRole:
        return entry.text;
    case PathRole:
        return entry.path;
    case EnabledRole:
        return entry.action && entry.action->isEnabled();
    case CheckedRole:
        return entry.action && entry.action->isCheckable() && entry.action->isChecked();
    case AssignableRole:
        // A button remembers a name, so the command must be findable by name.
        return !entry.id.isEmpty() && StudioBridge::instance()->findAction(entry.id) == entry.action;
    default:
        return QVariant();
    }
}

void StudioCommandModel::run(int row)
{
    if (row < 0 || row >= m_shown.size()) {
        return;
    }
    QPointer<QAction> action = m_all.at(m_shown.at(row)).action;
    StudioBridge::instance()->closePanel();
    if (action) {
        // Queued: many commands open a dialog, and the tap that started them
        // should be over by then.
        QMetaObject::invokeMethod(action.data(), "trigger", Qt::QueuedConnection);
    }
}

// --------------------------------------------------------------- features

StudioFeatureModel::StudioFeatureModel(KisViewManager *view, QObject *parent)
    : QAbstractListModel(parent)
    , m_view(view)
{
}

void StudioFeatureModel::rebuild()
{
    beginResetModel();
    m_actions.clear();
    if (m_view) {
        const QList<QAction *> actions = m_view->actionCollection()->actions();
        for (QAction *action : actions) {
            if (!action->property("studioTouchSection").toString().isEmpty()) {
                m_actions << action;
            }
        }
    }
    std::stable_sort(m_actions.begin(), m_actions.end(), [](const QPointer<QAction> &a, const QPointer<QAction> &b) {
        const QString sa = a->property("studioTouchSection").toString();
        const QString sb = b->property("studioTouchSection").toString();
        return sa != sb ? sa < sb
                        : a->property("studioTouchOrder").toInt() < b->property("studioTouchOrder").toInt();
    });
    endResetModel();
    Q_EMIT countChanged();
}

int StudioFeatureModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_actions.size();
}

QHash<int, QByteArray> StudioFeatureModel::roleNames() const
{
    return {{ActionIdRole, "featureId"}, {SectionRole, "section"}, {PanelRole, "panelUrl"},
            {ObjectRole, "panelObject"}, {CheckableRole, "checkable"}};
}

QVariant StudioFeatureModel::data(const QModelIndex &index, int role) const
{
    QAction *action = index.row() >= 0 && index.row() < m_actions.size() ? m_actions.at(index.row()).data() : nullptr;
    if (!action) {
        return QVariant();
    }
    switch (role) {
    case ActionIdRole:
        return action->objectName();
    case SectionRole:
        return action->property("studioTouchSection");
    case PanelRole:
        return action->property("studioTouchPanel").toUrl();
    case ObjectRole:
        return action->property("studioTouchObject");
    case CheckableRole:
        return action->isCheckable();
    default:
        return QVariant();
    }
}

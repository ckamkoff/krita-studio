/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISSTUDIOASSIGNMENTS_H
#define KISSTUDIOASSIGNMENTS_H

#include <QAbstractListModel>
#include <QPointer>
#include <QSize>
#include <QStringList>
#include <QVector>

class KisDocument;
class KisViewManager;

/**
 * The round trip with the learning app, through the folder
 * "Krita Studio/learning-exchange". docs/learning-exchange.md describes it.
 *
 * in/    what the learning app puts there: a folder for each assignment, or loose files
 * work/  the pictures being worked on
 * out/   what is handed in: a folder for each assignment with pictures and result.json
 */
class KisStudioAssignments : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(bool hasAccess READ hasAccess NOTIFY changed)
    Q_PROPERTY(bool hasDocument READ hasDocument NOTIFY changed)
    /// The open picture belongs to an assignment
    Q_PROPERTY(bool hasCurrent READ hasCurrent NOTIFY changed)
    Q_PROPERTY(QString currentTitle READ currentTitle NOTIFY changed)
    Q_PROPERTY(QString currentBrief READ currentBrief NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY changed)
public:
    enum Roles { TitleRole = Qt::UserRole + 1, BriefRole, StateRole };

    KisStudioAssignments(KisViewManager *view, QObject *parent);

    int count() const { return m_items.size(); }
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role) const override;

    bool hasAccess() const { return !folder(QString()).isEmpty(); }
    bool hasDocument() const;
    bool hasCurrent() const { return !m_currentId.isEmpty(); }
    QString currentTitle() const { return m_currentTitle; }
    QString currentBrief() const { return m_currentBrief; }
    QString message() const { return m_message; }

    Q_INVOKABLE void allowAccess();
    Q_INVOKABLE void open(int row);

public Q_SLOTS:
    /// Look into the folder again
    void refresh();
    /// Follow the picture that is shown now
    void update();
    void saveStage() { store(QStringLiteral("stage")); }
    void handIn() { store(QStringLiteral("final")); }
    void share();

Q_SIGNALS:
    void changed();

private:
    struct Item {
        QString id;
        QString title;
        QString brief;
        QString templateFile;
        QStringList references;
        QSize size;
        qreal resolution {300};
        QString state;
    };

    static QString folder(const QString &name);
    static Item read(const QString &id, const QStringList &files);
    static QString workFile(const QString &id);
    static bool exportPng(KisDocument *document, const QString &path);

    KisDocument *create(const Item &item, QString *error) const;
    void addReferences(KisDocument *document, const QStringList &files) const;
    void store(const QString &kind);
    void say(const QString &message);

private:
    QPointer<KisViewManager> m_view;
    QVector<Item> m_items;
    QString m_currentId;
    QString m_currentTitle;
    QString m_currentBrief;
    QString m_message;
};

#endif // KISSTUDIOASSIGNMENTS_H

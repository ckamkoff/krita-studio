/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISSTUDIOFOLDERS_H
#define KISSTUDIOFOLDERS_H

#include <QObject>
#include <QPointer>
#include <QStringList>

class KisDocument;
class KisViewManager;

/**
 * The folder "Krita Studio" that the file manager and a computer can see:
 * exports go into it without a question, and brushes, palettes and plugins
 * that were put there are taken in with one tap.
 */
class KisStudioFolders : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool hasAccess READ hasAccess NOTIFY changed)
    Q_PROPERTY(bool hasDocument READ hasDocument NOTIFY changed)
    /// Names of files in "resources" that were not added yet
    Q_PROPERTY(QStringList newResources READ newResources NOTIFY changed)
    /// Names of the zip files in "plugins" that were not installed yet
    Q_PROPERTY(QStringList newPlugins READ newPlugins NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
public:
    KisStudioFolders(KisViewManager *view, QObject *parent);

    bool hasAccess() const;
    bool hasDocument() const;
    QStringList newResources() const;
    QStringList newPlugins() const;
    QString message() const { return m_message; }

    /// Writes a copy of \p document with the visible paper on it, as Krita's own exports do.
    static bool exportCopy(KisDocument *document, const QString &path);

    Q_INVOKABLE void allowAccess();
    /// Look into the folders again
    Q_INVOKABLE void refresh();
    /// "png", "jpg" or "psd", next to earlier ones of the same picture
    Q_INVOKABLE void exportAs(const QString &extension);
    Q_INVOKABLE void addResources();
    /// Krita's own importer asks before it switches a plugin on
    Q_INVOKABLE void installPlugin(int index);

Q_SIGNALS:
    void changed();

private:
    static QString mark(const QString &file);
    static QStringList done();
    static void setDone(const QStringList &files);
    void say(const QString &message);

    QPointer<KisViewManager> m_view;
    QStringList m_resources;
    QStringList m_plugins;
    QString m_message;
};

#endif // KISSTUDIOFOLDERS_H

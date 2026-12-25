/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISSTUDIOBRUSHIMPORT_H
#define KISSTUDIOBRUSHIMPORT_H

#include <QVariantList>

#include <KisActionPlugin.h>

/// Adds "Import Procreate Brushes..." to the Tools menu
class KisStudioBrushImport : public KisActionPlugin
{
    Q_OBJECT
public:
    KisStudioBrushImport(QObject *parent, const QVariantList &);

    /// Import files and tag the new brushes. Returns a summary for the user.
    Q_INVOKABLE QString importFiles(const QStringList &fileNames);

private Q_SLOTS:
    void slotImport();
};

#endif // KISSTUDIOBRUSHIMPORT_H

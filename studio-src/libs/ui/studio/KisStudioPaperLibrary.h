/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISSTUDIOPAPERLIBRARY_H
#define KISSTUDIOPAPERLIBRARY_H

#include <QByteArray>
#include <QImage>
#include <QString>
#include <QVector>

#include <kis_types.h>

#include "kritaui_export.h"

/// Paper images: the ones that come with Krita Studio and the user's own
namespace KisStudioPaperLibrary
{
struct Entry {
    QString name;
    QString fileName;
    bool isImported {false};
};

KRITAUI_EXPORT QVector<Entry> entries();
KRITAUI_EXPORT QByteArray load(const Entry &entry);

/**
 * Turn a photo or scan of paper into a usable height map: grey, evenly lit,
 * using the full range, and seamless when repeated.
 */
KRITAUI_EXPORT QImage prepare(const QImage &source);

/// Prepare an image and add it to the user's papers. Returns its file name, empty on failure.
KRITAUI_EXPORT QString import(const QString &sourceFile, QString *errorMessage);
KRITAUI_EXPORT bool remove(const Entry &entry);

/// Draw on this paper, keeping the settings of the paper \p image has now
KRITAUI_EXPORT void use(KisImageSP image, const Entry &entry);
/// Import an image and draw on it. Returns what went wrong, if anything.
KRITAUI_EXPORT QString importAndUse(KisImageSP image, const QString &sourceFile);

/// Square sample of the paper in raking light, grain at its real size
KRITAUI_EXPORT QImage sample(const Entry &entry, int size);
}

#endif // KISSTUDIOPAPERLIBRARY_H

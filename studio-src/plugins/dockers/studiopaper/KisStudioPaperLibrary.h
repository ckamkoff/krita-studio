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

/// Paper images: the ones that come with Krita Studio and the user's own
namespace KisStudioPaperLibrary
{
struct Entry {
    QString name;
    QString fileName;
    bool isImported {false};
};

QVector<Entry> entries();
QByteArray load(const Entry &entry);

/**
 * Turn a photo or scan of paper into a usable height map: grey, evenly lit,
 * using the full range, and seamless when repeated.
 */
QImage prepare(const QImage &source);

/// Prepare an image and add it to the user's papers. Returns its file name, empty on failure.
QString import(const QString &sourceFile, QString *errorMessage);
bool remove(const Entry &entry);
}

#endif // KISSTUDIOPAPERLIBRARY_H

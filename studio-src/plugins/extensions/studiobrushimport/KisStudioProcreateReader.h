/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISSTUDIOPROCREATEREADER_H
#define KISSTUDIOPROCREATEREADER_H

#include <QImage>
#include <QSharedPointer>
#include <QString>
#include <QVariantMap>
#include <QVector>

class QIODevice;

/// A brush as it is stored by Procreate
struct KisStudioProcreateBrush {
    QString name;
    /// Numbers, switches and texts by Procreate's own names; pressure curves are lists of texts
    QVariantMap values;
    /// White paints. Null when the brush uses an image that only exists inside Procreate.
    QImage shape;
    QImage grain;
    /// The second tip of a dual brush, null for ordinary brushes
    QSharedPointer<KisStudioProcreateBrush> second;

    qreal number(const QString &key, qreal fallback) const;
};

/**
 * Reads .brush files (one brush) and .brushset files (several), which are
 * zip archives with a binary property list and images for each brush. A plain
 * .zip with such files inside works too.
 */
namespace KisStudioProcreateReader
{
/// Returns nothing and fills \p errorMessage when the file isn't usable
QVector<KisStudioProcreateBrush> read(QIODevice *device, const QString &fileName, QString *setName,
                                      QString *errorMessage);

/// Apple's binary property list. Invalid when damaged.
QVariant parsePropertyList(const QByteArray &data);
}

#endif // KISSTUDIOPROCREATEREADER_H

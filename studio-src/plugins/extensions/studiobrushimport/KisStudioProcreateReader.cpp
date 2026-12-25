/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisStudioProcreateReader.h"

#include <QBuffer>
#include <QFileInfo>
#include <QHash>
#include <QImageReader>
#include <QRegularExpression>
#include <QtEndian>
#include <QtNumeric>

#include <algorithm>
#include <cstring>

#include <klocalizedstring.h>

#include <quazip.h>
#include <quazipfile.h>

namespace
{
// These files come from the internet: nothing in them may make us use
// unreasonable amounts of memory or time
constexpr qint64 MaxFileSize = 64 * 1024 * 1024;
constexpr int MaxImageSide = 8192;
constexpr int MaxObjects = 200000;
constexpr int MaxDepth = 24;
constexpr int MaxBrushes = 2000;

const QString UidKey = QStringLiteral("$uid");

/// Reader for "bplist00"
class PropertyList
{
public:
    explicit PropertyList(const QByteArray &data)
        : m_data(data)
    {
    }

    QVariant parse()
    {
        constexpr int TrailerSize = 32;
        if (!m_data.startsWith("bplist") || m_data.size() < 8 + TrailerSize) return QVariant();

        const int trailer = m_data.size() - TrailerSize;
        m_offsetSize = quint8(m_data[trailer + 6]);
        m_refSize = quint8(m_data[trailer + 7]);
        const quint64 count = integer(trailer + 8, 8);
        const quint64 top = integer(trailer + 16, 8);
        const quint64 table = integer(trailer + 24, 8);

        if (m_offsetSize < 1 || m_offsetSize > 8 || m_refSize < 1 || m_refSize > 8 || count > quint64(MaxObjects)
            || top >= count || table > quint64(trailer) || table + count * m_offsetSize > quint64(trailer)) {
            return QVariant();
        }
        m_count = count;
        m_table = table;
        const QVariant result = object(top, 0);
        return m_failed ? QVariant() : result;
    }

private:
    bool available(quint64 pos, quint64 length) const
    {
        return length <= quint64(m_data.size()) && pos <= quint64(m_data.size()) - length;
    }

    quint64 integer(quint64 pos, int size)
    {
        if (!available(pos, size)) {
            m_failed = true;
            return 0;
        }
        quint64 value = 0;
        for (int i = 0; i < size; i++) {
            value = value << 8 | quint8(m_data[int(pos) + i]);
        }
        return value;
    }

    /// The length that follows an object's marker; moves \p pos to the contents
    quint64 length(quint64 &pos, int info)
    {
        if (info != 0xF) return info;
        const int marker = int(integer(pos, 1));
        if ((marker & 0xF0) != 0x10 || (marker & 0xF) > 3) {
            m_failed = true;
            return 0;
        }
        const int size = 1 << (marker & 0xF);
        const quint64 result = integer(pos + 1, size);
        pos += 1 + size;
        return result;
    }

    QVariant object(quint64 index, int depth)
    {
        // Objects can refer to each other, so a small file can describe a
        // huge tree: count what is visited, not what is stored
        if (m_failed || index >= m_count || depth > MaxDepth || ++m_visited > MaxObjects) {
            m_failed = true;
            return QVariant();
        }
        quint64 pos = integer(m_table + index * m_offsetSize, m_offsetSize);
        const int marker = int(integer(pos, 1));
        const int info = marker & 0xF;
        pos++;

        switch (marker >> 4) {
        case 0x0:
            if (info == 8) return false;
            if (info == 9) return true;
            return QVariant();
        case 0x1:
            if (info > 4) break;
            // 16 byte integers only occur for values beyond 2^63
            return info == 4 ? qint64(integer(pos + 8, 8)) : qint64(integer(pos, 1 << info));
        case 0x2:
            if (info == 2) {
                const quint32 bits = quint32(integer(pos, 4));
                float value;
                memcpy(&value, &bits, sizeof(value));
                return double(value);
            } else if (info == 3) {
                const quint64 bits = integer(pos, 8);
                double value;
                memcpy(&value, &bits, sizeof(value));
                return value;
            }
            break;
        case 0x3: // date: of no use here
            return QVariant();
        case 0x4: // data: of no use here either
            return QVariant();
        case 0x5: {
            const quint64 size = length(pos, info);
            if (!available(pos, size)) break;
            return QString::fromLatin1(m_data.constData() + pos, int(size));
        }
        case 0x6: {
            const quint64 size = length(pos, info);
            if (size > quint64(m_data.size()) || !available(pos, size * 2)) break;
            QString text(int(size), Qt::Uninitialized);
            for (int i = 0; i < int(size); i++) {
                text[i] = QChar(qFromBigEndian<quint16>(m_data.constData() + pos + 2 * i));
            }
            return text;
        }
        case 0x8:
            return QVariantMap {{UidKey, qint64(integer(pos, qMin(info + 1, 8)))}};
        case 0xA:
        case 0xC: {
            const quint64 size = length(pos, info);
            if (size > quint64(MaxObjects) || !available(pos, size * m_refSize)) break;
            QVariantList list;
            for (quint64 i = 0; i < size && !m_failed; i++) {
                list << object(integer(pos + i * m_refSize, m_refSize), depth + 1);
            }
            return list;
        }
        case 0xD: {
            const quint64 size = length(pos, info);
            if (size > quint64(MaxObjects) || !available(pos, size * 2 * m_refSize)) break;
            QVariantMap map;
            for (quint64 i = 0; i < size && !m_failed; i++) {
                const QString key = object(integer(pos + i * m_refSize, m_refSize), depth + 1).toString();
                map.insert(key, object(integer(pos + (size + i) * m_refSize, m_refSize), depth + 1));
            }
            return map;
        }
        default:
            break;
        }
        m_failed = true;
        return QVariant();
    }

    const QByteArray m_data;
    int m_offsetSize {0};
    int m_refSize {0};
    quint64 m_count {0};
    quint64 m_table {0};
    int m_visited {0};
    bool m_failed {false};
};

/// Undo NSKeyedArchiver, which stores objects in one list and lets them refer to each other
class Archive
{
public:
    explicit Archive(const QVariantMap &root)
        : m_objects(root.value("$objects").toList())
        , m_top(root.value("$top").toMap().value("root"))
    {
    }

    QVariantMap brush()
    {
        QVariantMap result;
        collect(resolve(m_top).toMap(), result, 0);
        return result;
    }

private:
    QVariant resolve(const QVariant &value) const
    {
        const QVariantMap map = value.toMap();
        if (!map.contains(UidKey)) return value;
        const QVariant target = m_objects.value(int(qBound(qint64(-1), map.value(UidKey).toLongLong(), qint64(MaxObjects))));
        return target.type() == QVariant::String && target.toString() == "$null" ? QVariant() : target;
    }

    void collect(const QVariantMap &object, QVariantMap &result, int depth) const
    {
        if (depth > 4) return;
        for (auto it = object.begin(); it != object.end(); ++it) {
            if (it.key().startsWith('$') || it.key().startsWith("NS.")) continue;
            const QVariant value = resolve(it.value());
            switch (int(value.type())) {
            case QVariant::Bool:
            case QVariant::LongLong:
            case QVariant::Double:
            case QVariant::String:
                if (depth == 0 || !result.contains(it.key())) result.insert(it.key(), value);
                break;
            case QVariant::Map: {
                const QVariantMap map = value.toMap();
                if (map.contains("points")) {
                    QVariant points = resolve(map.value("points"));
                    if (points.type() == QVariant::Map) points = points.toMap().value("NS.objects");
                    QVariantList texts;
                    for (const QVariant &point : points.toList()) texts << resolve(point);
                    result.insert(it.key(), texts);
                } else {
                    collect(map, result, depth + 1);
                }
                break;
            }
            default:
                break;
            }
        }
    }

    const QVariantList m_objects;
    const QVariant m_top;
};

QByteArray extract(QuaZip &zip, const QString &name)
{
    if (!zip.setCurrentFile(name)) return QByteArray();
    QuaZipFile file(&zip);
    if (!file.open(QIODevice::ReadOnly)) return QByteArray();
    const QByteArray data = file.read(MaxFileSize + 1);
    return data.size() > MaxFileSize ? QByteArray() : data;
}

QImage extractImage(QuaZip &zip, const QHash<QString, QString> &names, const QString &path)
{
    for (const char *suffix : {".png", ".jpg", ".jpeg"}) {
        const auto it = names.constFind((path + suffix).toLower());
        if (it == names.constEnd()) continue;
        QByteArray data = extract(zip, *it);
        QBuffer buffer(&data);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer);
        const QSize size = reader.size();
        if (size.width() > MaxImageSide || size.height() > MaxImageSide) return QImage();
        return reader.read();
    }
    return QImage();
}

/**
 * "Sub01", "Sub02" and so on. In a brush these hold the further tips of a
 * dual brush. Some sets that were exported through the share sheet have their
 * brushes in such folders instead, below one that only describes the set.
 */
bool isSubFolder(const QString &name)
{
    static const QRegularExpression pattern("^Sub\\d+$", QRegularExpression::CaseInsensitiveOption);
    return pattern.match(name).hasMatch();
}

KisStudioProcreateBrush readBrush(QuaZip &zip, const QHash<QString, QString> &names, const QString &archive)
{
    KisStudioProcreateBrush brush;
    brush.values = Archive(KisStudioProcreateReader::parsePropertyList(extract(zip, archive)).toMap()).brush();
    if (brush.values.isEmpty()) return brush;

    const QString folder = archive.left(archive.size() - int(strlen("Brush.archive")));
    brush.name = brush.values.value("name").toString().simplified();
    brush.shape = extractImage(zip, names, folder + "Shape");
    brush.grain = extractImage(zip, names, folder + "Grain");
    return brush;
}

QVector<KisStudioProcreateBrush> readArchive(QIODevice *device, const QString &fileName, QString *setName,
                                             QString *errorMessage, bool nested)
{
    QuaZip zip(device);
    if (!zip.open(QuaZip::mdUnzip)) {
        *errorMessage = i18n("%1 is not a Procreate brush file, or it is damaged.", fileName);
        return {};
    }

    QHash<QString, QString> names;
    QStringList archives;
    QStringList packed;
    for (const QString &name : zip.getFileNameList()) {
        // Copies made by macOS, and the state a brush can be reset to
        if (name.contains("__MACOSX") || name.contains("/Reset/", Qt::CaseInsensitive)
            || name.startsWith("Reset/", Qt::CaseInsensitive)) {
            continue;
        }
        const QString lower = name.toLower();
        names.insert(lower, name);
        if (lower == "brush.archive" || lower.endsWith("/brush.archive")) {
            archives << name;
        } else if (lower.endsWith(".brush") || lower.endsWith(".brushset")) {
            packed << name;
        }
    }

    QVector<KisStudioProcreateBrush> result;

    if (names.contains("brushset.plist")) {
        const QVariantMap listing =
            KisStudioProcreateReader::parsePropertyList(extract(zip, names.value("brushset.plist"))).toMap();
        *setName = listing.value("name").toString();
        QHash<QString, int> order;
        for (const QVariant &folder : listing.value("brushes").toList()) {
            order.insert(folder.toString(), order.size());
        }
        std::stable_sort(archives.begin(), archives.end(), [&order](const QString &a, const QString &b) {
            return order.value(a.section('/', 0, 0), order.size()) < order.value(b.section('/', 0, 0), order.size());
        });
    }

    // Brushes before the tips that belong to them
    std::stable_partition(archives.begin(), archives.end(),
                          [](const QString &path) { return !isSubFolder(path.section('/', -2, -2)); });

    QHash<QString, int> brushOfFolder;
    for (const QString &archive : qAsConst(archives)) {
        if (result.size() >= MaxBrushes) break;
        const QString folder = archive.section('/', 0, -2);

        const bool sub = isSubFolder(folder.section('/', -1));
        const int owner = sub ? brushOfFolder.value(folder.section('/', 0, -2), -1) : -1;
        // Krita knows two tips, more than two haven't been seen
        if (owner >= 0 && result[owner].second) continue;

        KisStudioProcreateBrush brush = readBrush(zip, names, archive);
        // What only describes a set has none of a brush's settings
        if (!brush.values.contains("plotSpacing") && !brush.values.contains("maxSize") && brush.shape.isNull()) continue;
        if (owner >= 0) {
            result[owner].second = QSharedPointer<KisStudioProcreateBrush>::create(brush);
            continue;
        }
        if (brush.name.isEmpty()) brush.name = QFileInfo(fileName).completeBaseName();
        brushOfFolder.insert(folder, result.size());
        result << brush;
    }

    if (!nested) {
        for (const QString &name : qAsConst(packed)) {
            if (result.size() >= MaxBrushes) break;
            QByteArray data = extract(zip, name);
            QBuffer buffer(&data);
            buffer.open(QIODevice::ReadOnly);
            QString ignored;
            result += readArchive(&buffer, name.section('/', -1), setName, &ignored, true);
        }
    }

    if (result.isEmpty()) {
        *errorMessage = i18n("There are no readable Procreate brushes in %1.", fileName);
    }
    return result;
}
}

qreal KisStudioProcreateBrush::number(const QString &key, qreal fallback) const
{
    const QVariant value = values.value(key);
    if (value.type() == QVariant::Bool) return value.toBool() ? 1.0 : 0.0;
    if (value.type() != QVariant::Double && value.type() != QVariant::LongLong) return fallback;
    const qreal result = value.toDouble();
    return qIsFinite(result) ? result : fallback;
}

QVariant KisStudioProcreateReader::parsePropertyList(const QByteArray &data)
{
    return PropertyList(data).parse();
}

QVector<KisStudioProcreateBrush> KisStudioProcreateReader::read(QIODevice *device, const QString &fileName,
                                                                QString *setName, QString *errorMessage)
{
    return readArchive(device, fileName, setName, errorMessage, false);
}

/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisStudioPaperLibrary.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QPainter>
#include <QUrl>

#include <klocalizedstring.h>

#include <KoResourcePaths.h>
#include <kis_image.h>

#include "KisStudioNotifier.h"
#include "KisStudioPaper.h"

#include <algorithm>
#include <cmath>

namespace
{
const int maxPaperSize = 2048;
const int minPaperSize = 64;

QString userFolder()
{
    return KoResourcePaths::saveLocation("data", "studio_papers/");
}

/// "04-cold-press-watercolor.png" -> "Cold press watercolor"
QString nameFromFile(const QString &fileName)
{
    QString name = QFileInfo(fileName).completeBaseName();
    int start = 0;
    while (start < name.size() && name[start].isDigit()) start++;
    if (start > 0 && start < name.size() && name[start] == '-') name = name.mid(start + 1);
    name = name.replace('-', ' ').replace('_', ' ').simplified();
    if (!name.isEmpty()) name[0] = name[0].toUpper();
    return name;
}

/// Mean difference between opposite borders compared to neighbouring rows
bool isSeamless(const QImage &grey)
{
    const int w = grey.width(), h = grey.height();
    auto at = [&](int x, int y) { return int(grey.constScanLine(y)[x]); };
    qreal seam = 0, inside = 1e-3;
    for (int x = 0; x < w; x++) {
        seam += qAbs(at(x, 0) - at(x, h - 1));
        inside += (qAbs(at(x, 0) - at(x, 1)) + qAbs(at(x, h - 1) - at(x, h - 2))) / 2.0;
    }
    for (int y = 0; y < h; y++) {
        seam += qAbs(at(0, y) - at(w - 1, y));
        inside += (qAbs(at(0, y) - at(1, y)) + qAbs(at(w - 1, y) - at(w - 2, y))) / 2.0;
    }
    return seam < 1.6 * inside;
}

/// Subtract the average brightness of the surroundings, which leaves values around zero
void removeLight(QVector<float> &values, int w, int h)
{
    constexpr int Cell = 64;
    const int columns = qMax(1, w / Cell), rows = qMax(1, h / Cell);
    QVector<float> sum(columns * rows, 0.0f), count(columns * rows, 0.0f);
    for (int y = 0; y < h; y++) {
        const int row = qMin(rows - 1, y * rows / h);
        for (int x = 0; x < w; x++) {
            const int cell = row * columns + qMin(columns - 1, x * columns / w);
            sum[cell] += values[y * w + x];
            count[cell] += 1.0f;
        }
    }
    for (int i = 0; i < sum.size(); i++) sum[i] /= count[i];

    // Straight lines between the centres of the cells, continued to the edges
    auto locate = [](int pos, int size, int cells, int *cell, float *part) {
        const float exact = (pos + 0.5f) * cells / size - 0.5f;
        *cell = qBound(0, int(std::floor(exact)), qMax(0, cells - 2));
        *part = cells > 1 ? exact - *cell : 0.0f;
    };
    for (int y = 0; y < h; y++) {
        int row;
        float partY;
        locate(y, h, rows, &row, &partY);
        const float *upper = sum.constData() + row * columns;
        const float *lower = rows > 1 ? upper + columns : upper;
        for (int x = 0; x < w; x++) {
            int column;
            float partX;
            locate(x, w, columns, &column, &partX);
            const int next = columns > 1 ? column + 1 : column;
            const float top = upper[column] + (upper[next] - upper[column]) * partX;
            const float bottom = lower[column] + (lower[next] - lower[column]) * partX;
            values[y * w + x] -= top + (bottom - top) * partY;
        }
    }
}
}

QVector<KisStudioPaperLibrary::Entry> KisStudioPaperLibrary::entries()
{
    QVector<Entry> result;
    const QString user = QDir(userFolder()).canonicalPath();
    QStringList files = KoResourcePaths::findAllAssets("data", "studio_papers/*.png", KoResourcePaths::NoSearchOptions);
    files.removeDuplicates();
    std::sort(files.begin(), files.end(), [](const QString &a, const QString &b) {
        return QFileInfo(a).fileName().compare(QFileInfo(b).fileName(), Qt::CaseInsensitive) < 0;
    });
    for (const QString &file : files) {
        const bool imported = !user.isEmpty() && QFileInfo(file).canonicalPath() == user;
        result << Entry {nameFromFile(file), file, imported};
    }
    // own papers after the ones that come with the app
    std::stable_partition(result.begin(), result.end(), [](const Entry &e) { return !e.isImported; });
    return result;
}

QByteArray KisStudioPaperLibrary::load(const Entry &entry)
{
    QFile file(entry.fileName);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QImage KisStudioPaperLibrary::prepare(const QImage &source)
{
    if (source.width() < minPaperSize || source.height() < minPaperSize) return QImage();

    QImage image = source;
    if (image.hasAlphaChannel()) {
        // Many packs come as black grain on transparency
        QImage flat(image.size(), QImage::Format_RGB32);
        flat.fill(Qt::white);
        QPainter(&flat).drawImage(0, 0, image);
        image = flat;
    }
    if (qMax(image.width(), image.height()) > maxPaperSize) {
        image = image.scaled(maxPaperSize, maxPaperSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    QImage grey = image.convertToFormat(QImage::Format_Grayscale8);
    const bool seamless = isSeamless(grey);

    int w = grey.width(), h = grey.height();

    // Take away uneven lighting: shadows of a scan are not tooth. A paper
    // that already repeats was prepared by somebody, so leave it alone.
    // All of this in floating point, because the grain of white paper is only
    // a few steps of grey deep.
    QVector<float> height(w * h);
    for (int y = 0; y < h; y++) {
        const uchar *row = grey.constScanLine(y);
        for (int x = 0; x < w; x++) height[y * w + x] = row[x];
    }
    if (!seamless) removeLight(height, w, h);

    if (!seamless) {
        // Blend the far edges into the near ones and cut them off. Weights
        // are chosen so that the grain keeps its contrast in the blend.
        const int bx = w / 8, by = h / 8;
        const int nw = w - bx, nh = h - by;
        QVector<float> tmp(nw * h);
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < nw; x++) {
                float v = height[y * w + x];
                if (x < bx) {
                    const float t = float(x) / bx * float(M_PI_2);
                    v = v * std::sin(t) + height[y * w + nw + x] * std::cos(t);
                }
                tmp[y * nw + x] = v;
            }
        }
        height.resize(nw * nh);
        for (int y = 0; y < nh; y++) {
            for (int x = 0; x < nw; x++) {
                float v = tmp[y * nw + x];
                if (y < by) {
                    const float t = float(y) / by * float(M_PI_2);
                    v = v * std::sin(t) + tmp[(nh + y) * nw + x] * std::cos(t);
                }
                height[y * nw + x] = v;
            }
        }
        w = nw;
        h = nh;
    }

    // Stretch the middle 98% over the full range: scans of white paper have
    // next to no contrast
    QVector<float> sorted = height;
    auto low = sorted.begin() + sorted.size() / 100;
    std::nth_element(sorted.begin(), low, sorted.end());
    const float lowest = *low;
    auto high = sorted.begin() + sorted.size() * 99 / 100;
    std::nth_element(sorted.begin(), high, sorted.end());
    const float highest = *high;
    if (highest - lowest < 1.0f) return QImage(); // a flat colour

    QImage result(w, h, QImage::Format_Grayscale8);
    for (int y = 0; y < h; y++) {
        uchar *row = result.scanLine(y);
        for (int x = 0; x < w; x++) {
            row[x] = uchar(qBound(0.0f, (height[y * w + x] - lowest) / (highest - lowest) * 255.0f, 255.0f) + 0.5f);
        }
    }
    return result;
}

QString KisStudioPaperLibrary::import(const QString &sourceFile, QString *errorMessage)
{
    QImageReader reader(sourceFile);
    reader.setAutoTransform(true);
    reader.setDecideFormatFromContent(true); // Android hands out names without extensions
    const QImage source = reader.read();
    if (source.isNull()) {
        *errorMessage = i18n("This file couldn't be read as an image: %1", reader.errorString());
        return QString();
    }
    const QImage paper = prepare(source);
    if (paper.isNull()) {
        *errorMessage = i18n("This image is too small or has no texture to use as paper.");
        return QString();
    }

    QString base = QFileInfo(QUrl::fromPercentEncoding(sourceFile.toUtf8())).completeBaseName();
    base = base.section(':', -1).section('/', -1).simplified();
    if (base.isEmpty()) base = QStringLiteral("paper");
    QString target = userFolder() + base + ".png";
    for (int i = 2; QFile::exists(target); i++) target = userFolder() + QStringLiteral("%1 %2.png").arg(base).arg(i);

    if (!paper.save(target, "PNG")) {
        *errorMessage = i18n("The paper couldn't be saved in the library.");
        return QString();
    }
    Q_EMIT KisStudioNotifier::instance()->sigPaperLibraryChanged();
    return target;
}

bool KisStudioPaperLibrary::remove(const Entry &entry)
{
    if (!entry.isImported || !QFile::remove(entry.fileName)) return false;
    Q_EMIT KisStudioNotifier::instance()->sigPaperLibraryChanged();
    return true;
}

void KisStudioPaperLibrary::use(KisImageSP image, const Entry &entry)
{
    if (!image) return;
    KisStudioPaper paper = KisStudioPaper::forImage(image);
    if (!paper.isValid()) {
        paper.shadow = 0.35;
        paper.highlight = 0.25;
    }
    paper.name = entry.name;
    paper.imageData = load(entry);
    paper.enabled = true;
    KisStudioPaper::setForImage(image, paper);
}

QString KisStudioPaperLibrary::importAndUse(KisImageSP image, const QString &sourceFile)
{
    QString error;
    const QString added = import(sourceFile, &error);
    if (added.isEmpty()) return error;
    for (const Entry &entry : entries()) {
        if (entry.isImported && QFileInfo(entry.fileName) == QFileInfo(added)) use(image, entry);
    }
    return QString();
}

QImage KisStudioPaperLibrary::sample(const Entry &entry, int size)
{
    KisStudioPaper paper;
    paper.imageData = load(entry);
    paper.shadow = 1.0;
    paper.highlight = 1.0;
    QImage result(size, size, QImage::Format_RGB32);
    result.fill(paper.color().isValid() ? paper.color() : QColor(206, 201, 190));
    const QImage tile = paper.visibleTile();
    if (!tile.isNull()) QPainter(&result).fillRect(result.rect(), QBrush(tile));
    return result;
}

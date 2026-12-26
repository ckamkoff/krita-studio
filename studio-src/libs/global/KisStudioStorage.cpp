/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KisStudioStorage.h"

#include "KisStudioTuning.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringList>
#include <QUrl>

#include <kis_debug.h>

#ifdef Q_OS_ANDROID
#include <QAndroidJniObject>
#include <KisAndroidUtils.h>
#endif

namespace
{

constexpr const char *BRIDGE = "org/krita/android/StudioBridge";

QString primaryStorage()
{
#ifdef Q_OS_ANDROID
    static const QString path =
        QAndroidJniObject::callStaticObjectMethod(BRIDGE, "primaryStorage", "()Ljava/lang/String;").toString();
    return path;
#else
    return QString();
#endif
}

void moveUnsavedWork(const QString &from, const QString &to)
{
    const QDir source(from);
    if (from.isEmpty() || !source.exists() || source == QDir(to)) return;

    const QStringList names = source.entryList({QStringLiteral("*-autosave.kr?"), QStringLiteral(".*-autosave.kr?")},
                                               QDir::Files | QDir::Hidden);
    for (const QString &name : names) {
        const QString target = to + QLatin1Char('/') + name;
        if (QFile::exists(target)) continue;
        // copy first: the original goes only after the copy is complete
        if (QFile::copy(source.filePath(name), target)
            && QFileInfo(target).size() == QFileInfo(source.filePath(name)).size()) {
            QFile::remove(source.filePath(name));
        } else {
            warnKrita << "Krita Studio: could not move unsaved work" << name;
            QFile::remove(target);
        }
    }
}

} // namespace

namespace KisStudioStorage
{

bool hasAllFilesAccess()
{
#ifdef Q_OS_ANDROID
    return QAndroidJniObject::callStaticMethod<jboolean>(BRIDGE, "hasAllFilesAccess", "()Z");
#else
    return false;
#endif
}

void requestAllFilesAccess()
{
#ifdef Q_OS_ANDROID
    QAndroidJniObject::callStaticMethod<void>(BRIDGE, "requestAllFilesAccess", "()V");
    KisAndroidUtils::clearJniException(QStringLiteral("requesting all-files access"));
#endif
}

QString rootFolder()
{
#ifndef Q_OS_ANDROID
    // For the tests on a desktop computer
    return qEnvironmentVariable("KRITA_STUDIO_FOLDER");
#endif
    if (!hasAllFilesAccess() || primaryStorage().isEmpty()) return QString();
    return primaryStorage() + QStringLiteral("/Krita Studio");
}

QString folder(const QString &name)
{
    const QString root = rootFolder();
    if (root.isEmpty()) return QString();
    const QString path = root + QLatin1Char('/') + name;
    return QDir().mkpath(path) ? path : QString();
}

QString newExport(const QString &name, const QString &extension)
{
    const QString exports = folder(QStringLiteral("exports"));
    if (exports.isEmpty() || !QFileInfo(exports).isWritable()) return QString();

    // What Android's shared storage refuses in a file name
    QString base = name.trimmed();
    base.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|\\x00-\\x1f]")), QStringLiteral("_"));
    if (base.isEmpty()) base = QStringLiteral("Untitled");
    const QString suffix = extension.isEmpty() ? QString() : QString(QLatin1Char('.') + extension);
    QString path = exports + QLatin1Char('/') + base + suffix;
    for (int i = 2; QFile::exists(path); ++i) {
        path = exports + QLatin1Char('/') + base + QLatin1Char(' ') + QString::number(i) + suffix;
    }
    return path;
}

QString recordingsFolder()
{
    const QString path = folder(QStringLiteral("recordings"));
    // Thousands of pictures of the same painting are not for the gallery
    QFile hide(path + QStringLiteral("/.nomedia"));
    if (!path.isEmpty() && !hide.exists() && hide.open(QIODevice::WriteOnly)) hide.close();
    return path;
}

bool createFolders()
{
    for (const char *name : {"resources", "plugins", "autosave", "references", "exports", "recordings",
                             "learning-exchange/in", "learning-exchange/out"}) {
        if (folder(QLatin1String(name)).isEmpty()) return false;
    }
    recordingsFolder();
    return true;
}

QString autosaveFolder(const QString &stockLocation)
{
    const QString ours = folder(QStringLiteral("autosave"));
    const bool useOurs = KisStudioTuning::isEnabled(KisStudioTuning::VisibleAutosave) && !ours.isEmpty()
        && QFileInfo(ours).isWritable();
    const QString location = useOurs ? ours : stockLocation;

    // Krita only looks in one place for unsaved work, so take it along when
    // the place changes (access allowed later, switch turned on or off).
    static QString current;
    if (location != current) {
        current = location;
        moveUnsavedWork(useOurs ? stockLocation : ours, location);
    }
    return location;
}

QString pathFromContentUrl(const QString &url, const QString &primaryStorage)
{
    // content://<provider>/document/<id>, or content://<provider>/tree/<id>/document/<id>
    static const QRegularExpression pattern(
        QStringLiteral("^content://(com\\.android\\.(?:externalstorage|providers\\.downloads)\\.documents)/"
                       "(?:tree/[^/]+/)?document/([^/?#]+)$"));
    const QRegularExpressionMatch match = pattern.match(url);
    if (!match.hasMatch()) return QString();

    const QString id = QUrl::fromPercentEncoding(match.captured(2).toUtf8());
    const int colon = id.indexOf(QLatin1Char(':'));
    if (colon <= 0) return QString();
    const QString volume = id.left(colon);
    const QString rest = id.mid(colon + 1);

    QString path;
    if (match.captured(1).endsWith(QLatin1String("downloads.documents"))) {
        // "raw:/storage/..." is a path; "msf:123" and others are database ids
        if (volume != QLatin1String("raw") || !rest.startsWith(QLatin1Char('/'))) return QString();
        path = rest;
    } else if (volume == QLatin1String("primary")) {
        if (primaryStorage.isEmpty()) return QString();
        path = primaryStorage + QLatin1Char('/') + rest;
    } else {
        // memory card or USB drive, e.g. "1A2B-3C4D"
        static const QRegularExpression volumeId(QStringLiteral("^[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}$"));
        if (!volumeId.match(volume).hasMatch()) return QString();
        path = QStringLiteral("/storage/") + volume + QLatin1Char('/') + rest;
    }

    // Never let ".." lead somewhere else than the picker showed.
    return rest.isEmpty() || QDir::cleanPath(path) != path ? QString() : path;
}

QString resolvePickedFile(const QString &url)
{
    if (!url.startsWith(QLatin1String("content://")) || !KisStudioTuning::isEnabled(KisStudioTuning::RealFilePaths)
        || !hasAllFilesAccess()) {
        return url;
    }
    const QString path = pathFromContentUrl(url, primaryStorage());
    const QFileInfo info(path);
    return !path.isEmpty() && info.isFile() && info.isReadable() && info.isWritable() ? path : url;
}

} // namespace KisStudioStorage

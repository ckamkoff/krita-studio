/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisStudioFolders.h"

#include <memory>

#include <QAction>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QMap>
#include <QSet>

#include <kactioncollection.h>
#include <kconfiggroup.h>
#include <klocalizedstring.h>
#include <ksharedconfig.h>

#include <KisCursorOverrideLock.h>
#include <KisDocument.h>
#include <KisResourceLocator.h>
#include <KisResourceModel.h>
#include <KisResourceTypes.h>
#include <KisStorageModel.h>
#include <KisStudioStorage.h>
#include <KisViewManager.h>
#include <kis_image.h>
#include <kis_properties_configuration.h>
#include <studio/KisStudioPaper.h>
#include <studio/KisStudioPaperLibrary.h>

namespace
{
const QStringList Collections {"bundle", "abr", "asl"};
const QStringList Procreate {"brush", "brushset"};
const QStringList Pictures {"png", "jpg", "jpeg"};

/// What a single file is, by its ending. A plain picture can be anything, so
/// there its folder has to say it: papers, patterns or tips.
QString resourceType(const QFileInfo &file)
{
    static const QMap<QString, QString> types {
        {"kpp", ResourceType::PaintOpPresets}, {"gbr", ResourceType::Brushes}, {"gih", ResourceType::Brushes},
        {"pat", ResourceType::Patterns}, {"ggr", ResourceType::Gradients},
        {"kpl", ResourceType::Palettes}, {"gpl", ResourceType::Palettes}, {"aco", ResourceType::Palettes},
        {"ase", ResourceType::Palettes}, {"act", ResourceType::Palettes}, {"acb", ResourceType::Palettes},
        {"sbz", ResourceType::Palettes}};
    const QString suffix = file.suffix().toLower();
    if (Pictures.contains(suffix)) {
        const QString folder = file.dir().dirName().toLower();
        if (folder == "patterns") return ResourceType::Patterns;
        if (folder == "tips" && suffix == "png") return ResourceType::Brushes;
        return QString();
    }
    return types.value(suffix);
}

bool isPaper(const QFileInfo &file)
{
    return Pictures.contains(file.suffix().toLower()) && file.dir().dirName().toLower() == "papers";
}

bool isKnown(const QFileInfo &file)
{
    const QString suffix = file.suffix().toLower();
    return Collections.contains(suffix) || Procreate.contains(suffix) || isPaper(file) || !resourceType(file).isEmpty();
}

QStringList names(const QStringList &files)
{
    QStringList result;
    for (const QString &file : files) result << QFileInfo(file).fileName();
    return result;
}

KConfigGroup config()
{
    return KSharedConfig::openConfig()->group("StudioFolders");
}
}

KisStudioFolders::KisStudioFolders(KisViewManager *view, QObject *parent)
    : QObject(parent)
    , m_view(view)
{
    setObjectName("KisStudioFolders");
}

bool KisStudioFolders::hasAccess() const
{
    return !KisStudioStorage::rootFolder().isEmpty();
}

bool KisStudioFolders::hasDocument() const
{
    return m_view && m_view->document();
}

void KisStudioFolders::allowAccess()
{
    KisStudioStorage::requestAllFilesAccess();
}

QStringList KisStudioFolders::newResources() const
{
    return names(m_resources);
}

QStringList KisStudioFolders::newPlugins() const
{
    return names(m_plugins);
}

void KisStudioFolders::say(const QString &message)
{
    m_message = message;
    Q_EMIT changed();
}

// A file that is replaced by a newer one counts as new again
QString KisStudioFolders::mark(const QString &file)
{
    const QFileInfo info(file);
    return QString("%1|%2|%3").arg(info.fileName()).arg(info.size()).arg(info.lastModified().toSecsSinceEpoch());
}

QStringList KisStudioFolders::done()
{
    return config().readEntry("done", QStringList());
}

void KisStudioFolders::setDone(const QStringList &files)
{
    QStringList marks = done();
    for (const QString &file : files) marks << mark(file);
    marks.removeDuplicates();
    config().writeEntry("done", marks);
    config().sync(); // Android may end the app at any time
}

void KisStudioFolders::refresh()
{
    m_resources.clear();
    m_plugins.clear();
    m_message.clear();
    if (hasAccess()) {
        KisStudioStorage::createFolders();
        const QStringList before = done();
        const QSet<QString> known(before.begin(), before.end());
        QDirIterator resources(KisStudioStorage::folder("resources"), QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
        while (resources.hasNext()) {
            const QString file = resources.next();
            if (isKnown(QFileInfo(file)) && !known.contains(mark(file))) m_resources << file;
        }
        const QDir plugins(KisStudioStorage::folder("plugins"));
        for (const QFileInfo &file : plugins.entryInfoList({"*.zip"}, QDir::Files | QDir::Readable, QDir::Name)) {
            if (!known.contains(mark(file.filePath()))) m_plugins << file.filePath();
        }
        m_resources.sort();
    }
    Q_EMIT changed();
}

bool KisStudioFolders::exportCopy(KisDocument *document, const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    QByteArray type = "image/png";
    KisPropertiesConfigurationSP config = new KisPropertiesConfiguration();
    if (suffix == "jpg") {
        type = "image/jpeg";
        config->setProperty("quality", 95);
        config->setProperty("smoothing", 0);
        config->setProperty("subsampling", 3); // colors as sharp as the rest
        config->setProperty("optimize", true);
        config->setProperty("forceSRGB", true);
        config->setProperty("saveProfile", true);
    } else if (suffix == "psd") {
        type = "image/vnd.adobe.photoshop";
    } else {
        config->setProperty("alpha", true);
        config->setProperty("compression", 3);
        config->setProperty("forceSRGB", true);
        config->setProperty("saveSRGBProfile", true);
    }

    // Krita refuses to copy the picture while it is still being saved
    document->waitForSavingToComplete();
    // From a copy, like Krita's own exports: with the paper if it is meant to show, and without touching the picture
    const std::unique_ptr<KisDocument> copy(document->lockAndCloneForSaving());
    if (!copy) return false;
    KisStudioPaper::addToImageForExport(copy->image());
    copy->image()->waitForDone();
    copy->setInfiniteAutoSaveInterval();
    copy->setFileBatchMode(true);
    return copy->exportDocumentSync(path, type, config) && QFileInfo(path).size() > 0;
}

void KisStudioFolders::exportAs(const QString &extension)
{
    KisDocument *document = m_view ? m_view->document() : nullptr;
    if (!document) return;
    const QString path = KisStudioStorage::newExport(QFileInfo(document->path()).completeBaseName(), extension);
    if (path.isEmpty()) {
        say(i18n("Krita Studio can't reach its folder. Allow access to all files first."));
        return;
    }
    KisCursorOverrideLock cursor(Qt::BusyCursor);
    if (exportCopy(document, path)) {
        say(i18n("Saved in Krita Studio, exports: %1", QFileInfo(path).fileName()));
    } else {
        QFile::remove(path);
        say(i18n("The picture can't be exported as %1.", extension.toUpper()));
    }
}

void KisStudioFolders::addResources()
{
    if (m_resources.isEmpty()) return;
    int added = 0;
    QStringList existing;
    QStringList failed;
    QStringList procreate;
    {
        KisCursorOverrideLock cursor(Qt::BusyCursor);
        for (const QString &path : qAsConst(m_resources)) {
            const QFileInfo file(path);
            const QString suffix = file.suffix().toLower();
            if (Procreate.contains(suffix)) {
                procreate << path;
            } else if (Collections.contains(suffix)) {
                if (KisResourceLocator::instance()->hasStorage(file.fileName())) {
                    existing << file.fileName();
                } else if (KisStorageModel::instance()->importStorage(path, KisStorageModel::None)) {
                    added++;
                } else {
                    failed << file.fileName();
                }
            } else if (isPaper(file)) {
                QString error;
                KisStudioPaperLibrary::import(path, &error).isEmpty() ? void(failed << file.fileName()) : void(added++);
            } else {
                KisResourceModel model(resourceType(file));
                if (model.importResourceFile(path, false)) {
                    added++;
                } else if (!model.resourcesForFilename(file.fileName()).isEmpty()) {
                    existing << file.fileName();
                } else {
                    failed << file.fileName();
                }
            }
        }
    }
    // Also what failed: trying again would only fail again, until the file is replaced
    setDone(m_resources);

    // Another plugin reads those; it says itself what came of it
    QAction *importer = m_view->actionCollection()->action("studio_import_procreate");
    if (!procreate.isEmpty() && importer) {
        importer->setProperty("studioFiles", procreate);
        QMetaObject::invokeMethod(importer, "trigger", Qt::QueuedConnection);
    }

    QStringList lines;
    if (added) lines << i18np("1 file added.", "%1 files added.", added);
    if (!existing.isEmpty()) lines << i18n("Already there: %1", existing.join(", "));
    if (!failed.isEmpty()) lines << i18n("Can't be read: %1", failed.join(", "));
    refresh();
    say(lines.join('\n'));
}

void KisStudioFolders::installPlugin(int index)
{
    QAction *importer = m_view ? m_view->actionCollection()->action("plugin_importer_file") : nullptr;
    if (index < 0 || index >= m_plugins.size()) return;
    if (!importer) {
        say(i18n("Python plugins are not available here."));
        return;
    }
    const QString file = m_plugins.at(index);
    setDone({file});
    refresh();
    importer->setProperty("studioFile", file);
    // Queued: it asks questions, which should not open inside the tap
    QMetaObject::invokeMethod(importer, "trigger", Qt::QueuedConnection);
}

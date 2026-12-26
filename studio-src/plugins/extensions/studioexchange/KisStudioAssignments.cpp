/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisStudioAssignments.h"
#include "KisStudioFolders.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>

#include <algorithm>
#include <memory>

#include <klocalizedstring.h>

#include <KisCursorOverrideLock.h>
#include <KisDocument.h>
#include <KisMainWindow.h>
#include <KisPart.h>
#include <KisReferenceImage.h>
#include <KisReferenceImagesLayer.h>
#include <KisStudioStorage.h>
#include <KisView.h>
#include <KisViewManager.h>
#include <KoColorSpaceRegistry.h>
#include <kis_annotation.h>
#include <kis_canvas2.h>
#include <kis_canvas_controller.h>
#include <kis_config.h>
#include <kis_coordinates_converter.h>
#include <kis_image.h>
#include <kis_properties_configuration.h>
#include <kundo2command.h>
#include <studio/KisStudioPaper.h>

#ifdef Q_OS_ANDROID
#include <QAndroidJniObject>
#endif

namespace
{
/// Kept in the picture, so that it is known again after it was closed or moved
const QString AnnotationType = QStringLiteral("krita_studio_assignment");
const QByteArray KraType = "application/x-krita";
constexpr qint64 MaxTextSize = 256 * 1024;
constexpr int MaxReferences = 8;
constexpr int MaxAssignments = 500;
constexpr int MaxSide = 20000;

QByteArray readSmall(const QString &path)
{
    QFile file(path);
    if (file.size() > MaxTextSize || !file.open(QIODevice::ReadOnly)) return QByteArray();
    return file.readAll();
}

bool isPicture(const QString &suffix)
{
    return QStringList {"png", "jpg", "jpeg", "webp", "bmp", "gif", "tif", "tiff"}.contains(suffix);
}

/// Files that only a painting app writes: always something to work in
bool isWorkFile(const QString &suffix)
{
    return QStringList {"kra", "krz", "ora", "psd"}.contains(suffix);
}
}

KisStudioAssignments::KisStudioAssignments(KisViewManager *view, QObject *parent)
    : QAbstractListModel(parent)
    , m_view(view)
{
    setObjectName("KisStudioAssignments");
}

QString KisStudioAssignments::folder(const QString &name)
{
    // For the self test, which has no shared storage
    const QString test = qEnvironmentVariable("KRITA_STUDIO_EXCHANGE");
    if (!test.isEmpty()) {
        const QString path = QDir(test).filePath(name.isEmpty() ? QStringLiteral("in") : name);
        return QDir().mkpath(path) ? path : QString();
    }
    return KisStudioStorage::folder("learning-exchange/" + (name.isEmpty() ? QStringLiteral("in") : name));
}

QString KisStudioAssignments::workFile(const QString &id)
{
    const QString work = folder("work");
    return work.isEmpty() ? QString() : work + '/' + id + ".kra";
}

int KisStudioAssignments::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_items.size();
}

QHash<int, QByteArray> KisStudioAssignments::roleNames() const
{
    return {{TitleRole, "title"}, {BriefRole, "brief"}, {StateRole, "status"}};
}

QVariant KisStudioAssignments::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size()) return QVariant();
    const Item &item = m_items[index.row()];
    switch (role) {
    case TitleRole: return item.title;
    case BriefRole: return item.brief;
    case StateRole: return item.state;
    default: return QVariant();
    }
}

void KisStudioAssignments::allowAccess()
{
    KisStudioStorage::requestAllFilesAccess();
}

bool KisStudioAssignments::hasDocument() const
{
    return m_view && m_view->document();
}

KisStudioAssignments::Item KisStudioAssignments::read(const QString &id, const QStringList &files)
{
    Item item;
    item.id = id;
    item.title = QString(id).replace('_', ' ');

    QJsonObject settings;
    QMap<QString, QString> byName;
    for (const QString &path : files) {
        const QFileInfo info(path);
        const QString suffix = info.suffix().toLower();
        byName.insert(info.fileName(), path);
        if (suffix == "json") {
            settings = QJsonDocument::fromJson(readSmall(path)).object();
        } else if (suffix == "md" || suffix == "txt") {
            const QString text = QString::fromUtf8(readSmall(path)).trimmed();
            if (item.brief.isEmpty() || info.completeBaseName().compare("brief", Qt::CaseInsensitive) == 0) item.brief = text;
        } else if (isWorkFile(suffix) || (isPicture(suffix) && info.fileName().startsWith("template", Qt::CaseInsensitive))) {
            // A file made for painting wins over a plain picture
            if (item.templateFile.isEmpty() || isWorkFile(suffix)) item.templateFile = path;
        } else if (isPicture(suffix)) {
            item.references << path;
        }
    }

    // What the learning app says explicitly. Only names of files that are there, never paths.
    if (settings.value("title").isString()) item.title = settings.value("title").toString().simplified();
    if (settings.value("brief").isString()) item.brief = settings.value("brief").toString().trimmed();
    const QString chosen = byName.value(settings.value("template").toString());
    if (!chosen.isEmpty()) {
        item.templateFile = chosen;
        item.references.removeAll(chosen);
    }
    if (settings.value("references").isArray()) {
        item.references.clear();
        for (const QJsonValue &name : settings.value("references").toArray()) {
            const QString path = byName.value(name.toString());
            if (!path.isEmpty()) item.references << path;
        }
    }
    item.references = item.references.mid(0, MaxReferences);
    item.size = QSize(qBound(0, settings.value("width").toInt(), MaxSide), qBound(0, settings.value("height").toInt(), MaxSide));
    item.resolution = qBound(30.0, settings.value("resolution").toDouble(300), 1200.0);
    if (item.title.isEmpty()) item.title = id;

    const QJsonArray results =
        QJsonDocument::fromJson(readSmall(folder("out") + '/' + id + "/result.json")).object().value("files").toArray();
    const bool handedIn = std::any_of(results.begin(), results.end(), [](const QJsonValue &file) {
        return file.toObject().value("kind").toString() == "final";
    });
    item.state = handedIn ? i18n("Handed in") : QFile::exists(workFile(id)) ? i18n("Started") : i18n("New");
    return item;
}

void KisStudioAssignments::refresh()
{
    beginResetModel();
    m_items.clear();
    const QString in = folder("in");
    if (!in.isEmpty()) {
        QMap<QString, QStringList> files;
        const QFileInfoList entries = QDir(in).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::Time);
        QStringList order;
        for (const QFileInfo &entry : entries) {
            // Loose files with the same name belong together: "Study 3.kra", "Study 3.txt"
            const QString id = entry.isDir() ? entry.fileName() : entry.completeBaseName();
            if (id.isEmpty() || (!files.contains(id) && files.size() >= MaxAssignments)) continue;
            if (!order.contains(id)) order << id;
            if (entry.isDir()) {
                for (const QFileInfo &file : QDir(entry.filePath()).entryInfoList(QDir::Files, QDir::Name)) {
                    files[id] << file.filePath();
                }
            } else {
                files[id] << entry.filePath();
            }
        }
        // Newest first
        for (const QString &id : qAsConst(order)) {
            if (!files.value(id).isEmpty()) m_items << read(id, files.value(id));
        }
    }
    endResetModel();
    update();
}

void KisStudioAssignments::update()
{
    KisImageSP image = m_view ? m_view->image() : KisImageWSP();
    const KisAnnotationSP annotation = image ? image->annotation(AnnotationType) : KisAnnotationSP();
    const QJsonObject current = annotation ? QJsonDocument::fromJson(annotation->annotation()).object() : QJsonObject();
    m_currentId = current.value("id").toString();
    // It names a folder: a picture from elsewhere must not lead out of ours
    if (m_currentId.contains('/') || m_currentId.contains('\\') || m_currentId.startsWith('.')) m_currentId.clear();
    m_currentTitle = current.value("title").toString();
    m_currentBrief = current.value("brief").toString();
    Q_EMIT changed();
}

void KisStudioAssignments::say(const QString &message)
{
    m_message = message;
    Q_EMIT changed();
}

void KisStudioAssignments::open(int row)
{
    if (row < 0 || row >= m_items.size() || !m_view) return;
    const Item item = m_items[row];
    const QString path = workFile(item.id);
    if (path.isEmpty()) return;
    m_message.clear();
    KisMainWindow *window = m_view->mainWindow();

    if (QFile::exists(path)) {
        for (const QPointer<KisView> &view : KisPart::instance()->views()) {
            if (view && view->document() && view->document()->path() == path && view->mainWindow() == window) {
                window->showView(view);
                update();
                return;
            }
        }
        if (!window->openDocument(path, KisMainWindow::None)) say(i18n("%1 can't be opened.", item.title));
        update();
        return;
    }

    KisCursorOverrideLock cursor(Qt::BusyCursor);
    QString error;
    KisDocument *document = create(item, &error);
    if (!document) {
        say(error);
        return;
    }
    KisPart::instance()->addDocument(document);
    KisView *view = window->addViewAndNotifyLoadingCompleted(document);
    // Krita fits the page itself to the screen once the view has its size
    QTimer::singleShot(600, view, [view] { showWithReferences(view); });
    refresh();
}

/// The page and the pictures beside it, with a margin for the toolbars
void KisStudioAssignments::showWithReferences(KisView *view)
{
    const KisReferenceImagesLayerSP layer = view->document() ? view->document()->referenceImagesLayer() : nullptr;
    if (!layer || !view->canvasBase() || !view->canvasController()) return;
    const KisCoordinatesConverter *converter = view->canvasBase()->coordinatesConverter();
    QRectF all = converter->imageToDocument(QRectF(view->image()->bounds()));
    for (const KisReferenceImage *reference : layer->referenceImages()) all |= reference->boundingRect();
    const qreal margin = 0.09 * qMax(all.width(), all.height());
    all.adjust(-margin, -margin, margin, margin);
    view->canvasController()->zoomTo(converter->documentToWidget(all).toAlignedRect());
}

KisDocument *KisStudioAssignments::create(const Item &item, QString *error) const
{
    std::unique_ptr<KisDocument> document(KisPart::instance()->createDocument());
    bool ready = false;
    if (!item.templateFile.isEmpty()) {
        document->setFileBatchMode(true);
        ready = document->openPath(item.templateFile, KisDocument::DontAddToRecent);
        document->setFileBatchMode(false);
        if (!ready) *error = i18n("The template %1 can't be read.", QFileInfo(item.templateFile).fileName());
    } else {
        // Without a word from the learning app: a sheet the shape of the tablet
        const QSize size = item.size.isEmpty() ? QSize(3200, 2000) : item.size;
        const KoColorSpace *cs = KoColorSpaceRegistry::instance()->rgb8();
        // Resolutions are in pixels per point here
        ready = document->newImage(item.title, size.width(), size.height(), cs, KoColor(Qt::white, cs),
                                   KisConfig::CANVAS_COLOR, 1, QString(), item.resolution / 72.0);
        if (!ready) *error = i18n("Krita couldn't make a new picture.");
    }
    if (!ready || !document->image()) return nullptr;

    const QJsonObject link {{"id", item.id}, {"title", item.title}, {"brief", item.brief}};
    document->image()->addAnnotation(
        new KisAnnotation(AnnotationType, i18n("Assignment"), QJsonDocument(link).toJson(QJsonDocument::Compact)));
    addReferences(document.get(), item.references);

    // Its own file from the start, so the template stays as it is
    if (!document->saveAs(workFile(item.id), KraType, false)) {
        *error = i18n("The picture can't be saved in the exchange folder.");
        return nullptr;
    }
    document->waitForSavingToComplete();
    return document.release();
}

/// Beside the picture on the right, one below the other
void KisStudioAssignments::addReferences(KisDocument *document, const QStringList &files) const
{
    KisCoordinatesConverter converter;
    converter.setImage(document->image());
    const QRectF page = converter.imageToDocument(QRectF(document->image()->bounds()));
    const qreal gap = page.height() * 0.03;

    QList<KisReferenceImage *> loaded;
    for (const QString &file : files) {
        if (KisReferenceImage *reference = KisReferenceImage::fromFile(file, converter, nullptr)) loaded << reference;
    }
    if (loaded.isEmpty()) return;

    const qreal room = (page.height() - gap * (loaded.size() - 1)) / loaded.size();
    qreal y = page.top();
    QList<KoShape *> shapes;
    for (KisReferenceImage *reference : qAsConst(loaded)) {
        const QSizeF size = reference->size().scaled(QSizeF(page.width(), room), Qt::KeepAspectRatio);
        reference->setSize(size);
        reference->setPosition(QPointF(page.right() + gap, y));
        y += size.height() + gap;
        shapes << reference;
    }
    // Part of how the picture starts, so not a step to undo
    const std::unique_ptr<KUndo2Command> add(KisReferenceImagesLayer::addReferenceImages(document, shapes));
    add->redo();
}

void KisStudioAssignments::store(const QString &kind)
{
    KisDocument *document = m_view ? m_view->document() : nullptr;
    const QString out = folder("out");
    if (!document || !hasCurrent()) return;
    if (out.isEmpty()) {
        say(i18n("Krita Studio can't reach its folder. Allow access to all files first."));
        return;
    }
    KisCursorOverrideLock cursor(Qt::BusyCursor);
    const QDir directory(out + '/' + m_currentId);
    if (!directory.mkpath(".")) {
        say(i18n("The picture can't be saved in the exchange folder."));
        return;
    }

    const QString listPath = directory.filePath("result.json");
    QJsonObject result = QJsonDocument::fromJson(readSmall(listPath)).object();
    QJsonArray files = result.value("files").toArray();
    // Earlier ones stay: the learning app may compare them
    QString name;
    int number = 1;
    do {
        name = QString("%1-%2.png").arg(kind).arg(number++, 2, 10, QChar('0'));
    } while (directory.exists(name));

    if (!KisStudioFolders::exportCopy(document, directory.filePath(name))) {
        say(i18n("The picture can't be saved in the exchange folder."));
        return;
    }
    const QSize size = document->image()->bounds().size();
    files.append(QJsonObject {{"file", name},
                              {"kind", kind},
                              {"saved", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                              {"width", size.width()},
                              {"height", size.height()}});
    result.insert("version", 1);
    result.insert("assignment", m_currentId);
    result.insert("title", m_currentTitle);
    result.insert("files", files);

    // Written last and in one go: whoever watches for it finds the picture complete
    QSaveFile list(listPath);
    if (!list.open(QIODevice::WriteOnly) || list.write(QJsonDocument(result).toJson()) < 0 || !list.commit()) {
        say(i18n("The picture can't be saved in the exchange folder."));
        return;
    }
    if (document->isModified()) document->save(false, nullptr);

    m_message = kind == "final" ? i18n("Handed in as %1.", name) : i18n("Stage saved as %1.", name);
    refresh();
}

void KisStudioAssignments::share()
{
    KisDocument *document = m_view ? m_view->document() : nullptr;
    if (!document) return;
    KisCursorOverrideLock cursor(Qt::BusyCursor);

    // StudioShareProvider.java gives other apps read access to this folder and nothing else
    QDir directory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/share");
    directory.removeRecursively();
    directory.mkpath(".");

    QString name = QFileInfo(document->path()).completeBaseName();
    name.replace(QRegularExpression("[\\\\/:*?\"<>|\\x00-\\x1f]"), "_");
    if (name.isEmpty() || name.startsWith("content")) name = i18n("Picture");
    const QString path = directory.filePath(name.left(80) + ".png");
    if (!KisStudioFolders::exportCopy(document, path)) {
        say(i18n("The picture couldn't be prepared for sharing."));
        return;
    }
#ifdef Q_OS_ANDROID
    QAndroidJniObject::callStaticMethod<void>("org/krita/android/StudioShareProvider", "share", "(Ljava/lang/String;)V",
                                              QAndroidJniObject::fromString(path).object<jstring>());
#endif
}

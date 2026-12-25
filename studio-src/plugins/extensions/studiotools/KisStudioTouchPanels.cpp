/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisStudioTouchPanels.h"

#include <QBuffer>
#include <QImage>
#include <QMessageBox>
#include <QStandardPaths>

#include <klocalizedstring.h>

#include <KisViewManager.h>
#include <KoFileDialog.h>
#include <kis_image.h>

#include <studio/KisStudioNotifier.h>
#include <studio/KisStudioQuickShape.h>

namespace
{
const int pictureSize = 176; // 88 units on a screen with two pixels per unit
}

KisStudioPaperPanel::KisStudioPaperPanel(KisViewManager *view, QObject *parent)
    : QObject(parent)
    , m_view(view)
    , m_applyCompressor(60, KisSignalCompressor::FIRST_ACTIVE)
{
    m_papers.setItemRoleNames({{NameRole, "name"}, {PictureRole, "picture"}, {ImportedRole, "imported"}});
    connect(&m_applyCompressor, &KisSignalCompressor::timeout, this, &KisStudioPaperPanel::slotApply);
    connect(&m_pictureTimer, &QTimer::timeout, this, &KisStudioPaperPanel::slotNextPicture);
    connect(KisStudioNotifier::instance(), &KisStudioNotifier::sigPaperChanged, this,
            &KisStudioPaperPanel::slotPaperChanged);
    connect(KisStudioNotifier::instance(), &KisStudioNotifier::sigPaperLibraryChanged, this,
            &KisStudioPaperPanel::slotLibraryChanged);
    update();
}

bool KisStudioPaperPanel::hasDocument() const
{
    return m_image.isValid();
}

bool KisStudioPaperPanel::currentImported() const
{
    return m_current > 0 && m_entries[m_current - 1].isImported;
}

void KisStudioPaperPanel::update()
{
    slotApply(); // a pending change belongs to the document that is being left
    m_image = m_view ? KisImageWSP(m_view->image()) : KisImageWSP();
    m_paper = KisStudioPaper::forImage(m_image.toStrongRef());
    updateCurrent();
}

void KisStudioPaperPanel::updateCurrent()
{
    m_current = 0;
    if (m_paper.isActive()) {
        m_current = -1; // from somebody else's library
        for (int i = 0; i < m_entries.size(); i++) {
            if (m_entries[i].name == m_paper.name) m_current = i + 1;
        }
    }
    Q_EMIT changed();
}

void KisStudioPaperPanel::slotApply()
{
    if (!m_pending) return;
    m_pending = false;
    m_applyCompressor.stop();
    m_applying = true; // the panel shows this already
    KisStudioPaper::setForImage(m_image.toStrongRef(), m_paper);
    m_applying = false;
}

void KisStudioPaperPanel::slotPaperChanged(KisImageSP image)
{
    if (m_applying || image != m_image.toStrongRef()) return;
    m_pending = false;
    m_paper = KisStudioPaper::forImage(image);
    updateCurrent();
}

void KisStudioPaperPanel::open()
{
    if (!m_libraryLoaded) {
        m_libraryLoaded = true;
        slotLibraryChanged();
    }
    update();
}

void KisStudioPaperPanel::slotLibraryChanged()
{
    if (!m_libraryLoaded) return;
    m_entries = KisStudioPaperLibrary::entries();
    m_papers.clear();
    QHash<QString, QString> pictures; // keep only those of papers that still exist
    for (const KisStudioPaperLibrary::Entry &entry : m_entries) {
        if (m_pictures.contains(entry.fileName)) pictures.insert(entry.fileName, m_pictures.value(entry.fileName));
    }
    m_pictures = pictures;
    auto addRow = [this](const QString &name, const QString &picture, bool imported) {
        QStandardItem *item = new QStandardItem;
        item->setData(name, NameRole);
        item->setData(picture, PictureRole);
        item->setData(imported, ImportedRole);
        m_papers.appendRow(item);
    };
    addRow(i18n("No paper"), QString(), false);
    for (const KisStudioPaperLibrary::Entry &entry : m_entries) addRow(entry.name, m_pictures.value(entry.fileName), entry.isImported);
    updateCurrent();

    // One picture at a time, so that the panel opens at once
    m_nextPicture = 0;
    m_pictureTimer.start(0);
}

void KisStudioPaperPanel::slotNextPicture()
{
    while (m_nextPicture < m_entries.size() && m_pictures.contains(m_entries[m_nextPicture].fileName)) m_nextPicture++;
    if (m_nextPicture >= m_entries.size()) {
        m_pictureTimer.stop();
        return;
    }
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    KisStudioPaperLibrary::sample(m_entries[m_nextPicture], pictureSize).save(&buffer, "PNG");
    const QString picture = QStringLiteral("data:image/png;base64,") + QString::fromLatin1(png.toBase64());
    m_pictures.insert(m_entries[m_nextPicture].fileName, picture);
    m_nextPicture++;
    m_papers.item(m_nextPicture)->setData(picture, PictureRole); // row 0 is "No paper"
}

void KisStudioPaperPanel::use(int row)
{
    if (!hasDocument() || row < 0 || row > m_entries.size()) return;
    slotApply();
    const KisImageSP image = m_image.toStrongRef();
    if (row == 0) {
        KisStudioPaper::setForImage(image, KisStudioPaper());
    } else {
        KisStudioPaperLibrary::use(image, m_entries[row - 1]);
    }
}

void KisStudioPaperPanel::rotate()
{
    edit(&KisStudioPaper::rotation, (m_paper.rotation + 90) % 360);
}

QString KisStudioPaperPanel::paperColor() const
{
    const QColor color = m_paper.isValid() ? m_paper.color() : QColor();
    return color.isValid() ? color.name() : QString();
}

void KisStudioPaperPanel::colorBackground()
{
    slotApply();
    KisStudioPaper::colorBackground(m_image.toStrongRef());
}

// Dialogs run their own event loop, which mustn't happen inside a QML handler

void KisStudioPaperPanel::importPaper()
{
    QTimer::singleShot(0, this, &KisStudioPaperPanel::slotImport);
}

void KisStudioPaperPanel::removeCurrent()
{
    QTimer::singleShot(0, this, &KisStudioPaperPanel::slotRemove);
}

void KisStudioPaperPanel::slotImport()
{
    if (!m_view) return;
    KoFileDialog dialog(m_view->mainWindowAsQWidget(), KoFileDialog::OpenFile, "StudioPaperImport");
    dialog.setCaption(i18n("Import Paper"));
    dialog.setDefaultDir(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
    dialog.setMimeTypeFilters({"image/png", "image/jpeg", "image/webp", "image/tiff"}, "image/png");
    const QString source = dialog.filename();
    if (source.isEmpty() || !m_view) return;

    slotApply();
    const QString error = KisStudioPaperLibrary::importAndUse(m_image.toStrongRef(), source);
    if (!error.isEmpty()) {
        QMessageBox::warning(m_view->mainWindowAsQWidget(), i18nc("@title:window", "Krita"), error);
    }
}

void KisStudioPaperPanel::slotRemove()
{
    if (!m_view || !currentImported()) return;
    const KisStudioPaperLibrary::Entry entry = m_entries[m_current - 1];
    const auto answer = QMessageBox::question(
        m_view->mainWindowAsQWidget(), i18nc("@title:window", "Delete Paper"),
        i18n("Delete \"%1\" from the library? Pictures that use it keep their copy.", entry.name));
    if (answer == QMessageBox::Yes) KisStudioPaperLibrary::remove(entry);
}

KisStudioShapePanel::KisStudioShapePanel(QObject *parent)
    : QObject(parent)
{
    connect(KisStudioNotifier::instance(), &KisStudioNotifier::sigQuickShapeConfigChanged, this,
            &KisStudioShapePanel::changed);
}

bool KisStudioShapePanel::quickShape() const
{
    return KisStudioQuickShapeConfig::load().enabled;
}

void KisStudioShapePanel::setQuickShape(bool value)
{
    KisStudioQuickShapeConfig config = KisStudioQuickShapeConfig::load();
    config.enabled = value;
    config.save();
}

qreal KisStudioShapePanel::holdTime() const
{
    return KisStudioQuickShapeConfig::load().holdTime / 1000.0;
}

void KisStudioShapePanel::setHoldTime(qreal value)
{
    KisStudioQuickShapeConfig config = KisStudioQuickShapeConfig::load();
    const int time = qBound(3, qRound(value * 10), 20) * 100;
    if (config.holdTime == time) return;
    config.holdTime = time;
    config.save();
}

bool KisStudioShapePanel::perfect() const
{
    return KisStudioQuickShapeConfig::load().perfect;
}

void KisStudioShapePanel::setPerfect(bool value)
{
    KisStudioQuickShapeConfig config = KisStudioQuickShapeConfig::load();
    config.perfect = value;
    config.save();
}

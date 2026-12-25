/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisStudioBrushImport.h"

#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QMessageBox>

#include <klocalizedstring.h>
#include <kpluginfactory.h>

#include <KisCursorOverrideLock.h>
#include <KisMainWindow.h>
#include <KisResourceTypes.h>
#include <KisTagModel.h>
#include <KisTagResourceModel.h>
#include <KisViewManager.h>
#include <KoFileDialog.h>
#include <kis_action.h>

#include "KisStudioProcreateConverter.h"
#include "KisStudioProcreateReader.h"

K_PLUGIN_FACTORY_WITH_JSON(KisStudioBrushImportFactory, "kritastudiobrushimport.json",
                           registerPlugin<KisStudioBrushImport>();)

KisStudioBrushImport::KisStudioBrushImport(QObject *parent, const QVariantList &)
    : KisActionPlugin(parent)
{
    setObjectName("KisStudioBrushImport");
    KisAction *action = createAction("studio_import_procreate");
    // Its heading in the Studio panel of the touch interface
    action->setProperty("studioTouchSection", i18n("Brushes"));
    connect(action, SIGNAL(triggered()), SLOT(slotImport()));
}

void KisStudioBrushImport::slotImport()
{
    // The panel for the Krita Studio folder names the files, once
    const QStringList given = sender() ? sender()->property("studioFiles").toStringList() : QStringList();
    if (!given.isEmpty()) {
        sender()->setProperty("studioFiles", QVariant());
        QMessageBox::information(viewManager()->mainWindowAsQWidget(), i18n("Import Procreate Brushes"), importFiles(given));
        return;
    }

    KoFileDialog dialog(viewManager()->mainWindowAsQWidget(), KoFileDialog::OpenFiles, "StudioProcreateImport");
    dialog.setCaption(i18n("Import Procreate Brushes"));
#ifndef Q_OS_ANDROID
    // Android's file picker doesn't know these file types and would grey them out
    dialog.setNameFilter(i18n("Procreate brushes") + " (*.brush *.brushset *.zip)");
#endif
    const QStringList fileNames = dialog.filenames();
    if (fileNames.isEmpty()) return;

    const QString summary = importFiles(fileNames);
    QMessageBox::information(viewManager()->mainWindowAsQWidget(), i18n("Import Procreate Brushes"), summary);
}

QString KisStudioBrushImport::importFiles(const QStringList &fileNames)
{
    KisCursorOverrideLock cursor(Qt::BusyCursor);

    int imported = 0;
    QStringList problems;
    QMap<QString, int> notes;
    QStringList tags;

    for (const QString &fileName : fileNames) {
        const QString shortName = QFileInfo(fileName).fileName();
        QFile file(fileName);
        if (!file.open(QIODevice::ReadOnly)) {
            problems << i18n("%1 can't be opened.", shortName);
            continue;
        }
        QString setName;
        QString error;
        const QVector<KisStudioProcreateBrush> brushes =
            KisStudioProcreateReader::read(&file, shortName, &setName, &error);
        if (brushes.isEmpty()) {
            problems << error;
            continue;
        }

        QVector<KoResourceSP> added;
        for (const KisStudioProcreateBrush &brush : brushes) {
            QStringList brushNotes;
            QString brushError;
            const KisPaintOpPresetSP preset = KisStudioProcreateConverter::import(brush, &brushNotes, &brushError);
            if (!preset) {
                problems << QString("%1: %2").arg(brush.name, brushError);
                continue;
            }
            added << preset;
            for (const QString &note : qAsConst(brushNotes)) notes[note]++;
        }
        imported += added.size();

        if (!added.isEmpty()) {
            const QString tag = setName.isEmpty() ? i18n("Procreate") : setName;
            KisTagModel tagModel(ResourceType::PaintOpPresets);
            if (!tagModel.addTag(tag, false, added)) {
                // There is one of that name already
                QVector<int> ids;
                for (const KoResourceSP &resource : qAsConst(added)) ids << resource->resourceId();
                const KisTagSP existing = tagModel.tagForUrl(tag);
                if (existing) KisTagResourceModel(ResourceType::PaintOpPresets).tagResources(existing, ids);
            }
            if (!tags.contains(tag)) tags << tag;
        }
    }

    QStringList lines;
    if (imported > 0) {
        lines << i18np("Added 1 brush. You find it in the brush list under the tag %2.",
                       "Added %1 brushes. You find them in the brush list under the tag %2.", imported, tags.join(", "));
        lines << i18n("Krita's brush engine works differently, so expect them to feel similar, not the same.");
    }
    if (!notes.isEmpty()) {
        QStringList details;
        for (auto it = notes.constBegin(); it != notes.constEnd(); ++it) {
            details << i18np("1 brush: %2", "%1 brushes: %2", it.value(), it.key());
        }
        lines << details.join('\n');
    }
    if (!problems.isEmpty()) {
        const int hidden = problems.size() - 10;
        problems = problems.mid(0, 10);
        if (hidden > 0) problems << i18n("... and %1 more", hidden);
        lines << problems.join('\n');
    }
    return lines.join("\n\n");
}

#include "KisStudioBrushImport.moc"

/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "StudioTuning.h"

#include "KisStudioTuningPage.h"

#include <QMessageBox>
#include <QTimer>

#include <kconfiggroup.h>
#include <klocalizedstring.h>
#include <kpluginfactory.h>
#include <ksharedconfig.h>

#include <KisStudioStorage.h>
#include <KisViewManager.h>

K_PLUGIN_FACTORY_WITH_JSON(StudioTuningFactory, "kritastudiotuning.json", registerPlugin<StudioTuning>();)

StudioTuning::StudioTuning(QObject *parent, const QVariantList &)
    : KisActionPlugin(parent)
{
    KisPreferenceSetRegistry *registry = KisPreferenceSetRegistry::instance();
    if (!registry->contains("KisStudioTuningPageFactory")) {
        registry->add("KisStudioTuningPageFactory", new KisStudioTuningPageFactory());
    }

#ifdef Q_OS_ANDROID
    // once the main window is up
    QTimer::singleShot(3000, this, &StudioTuning::offerFileAccess);
#endif
}

void StudioTuning::offerFileAccess()
{
    KConfigGroup cfg = KSharedConfig::openConfig()->group("KritaStudioTuning");
    if (KisStudioStorage::hasAllFilesAccess() || cfg.readEntry("fileAccessOffered", false)) return;
    cfg.writeEntry("fileAccessOffered", true);
    cfg.sync();

    const auto answer = QMessageBox::question(
        viewManager()->mainWindowAsQWidget(), i18nc("@title:window", "Krita Studio folder"),
        i18n("Krita Studio can keep autosaves in a visible \"Krita Studio\" folder and open your files directly. "
             "Android asks you to allow access to all files for this.\n\n"
             "You can also do this later in Configure Krita, under Krita Studio."),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
    if (answer == QMessageBox::Yes) {
        KisStudioStorage::requestAllFilesAccess();
    }
}

#include "StudioTuning.moc"

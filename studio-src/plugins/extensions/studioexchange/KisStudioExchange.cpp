/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisStudioExchange.h"

#include <QUrl>

#include <klocalizedstring.h>
#include <kpluginfactory.h>

#include <KisViewManager.h>
#include <kis_action.h>

#include "KisStudioAssignments.h"
#include "KisStudioFolders.h"

K_PLUGIN_FACTORY_WITH_JSON(KisStudioExchangeFactory, "kritastudioexchange.json", registerPlugin<KisStudioExchange>();)

KisStudioExchange::KisStudioExchange(QObject *parent, const QVariantList &)
    : KisActionPlugin(parent)
    , m_share(createAction("studio_share"))
    , m_stage(createAction("studio_save_stage"))
    , m_handIn(createAction("studio_hand_in"))
    , m_export(createAction("studio_quick_export"))
    , m_assignments(new KisStudioAssignments(viewManager(), this))
    , m_folders(new KisStudioFolders(viewManager(), this))
{
    // One panel for all three in the Studio panel of the touch interface
    m_share->setProperty("studioTouchSection", i18n("Assignments and sharing"));
    m_share->setProperty("studioTouchPanel", QUrl("qrc:/studioexchange/qml/ExchangePanel.qml"));
    m_share->setProperty("studioTouchObject", QVariant::fromValue<QObject *>(m_assignments));
    m_share->setProperty("studioTouchOrder", 20);

    connect(m_share, &QAction::triggered, m_assignments, &KisStudioAssignments::share);
    connect(m_stage, &QAction::triggered, m_assignments, &KisStudioAssignments::saveStage);
    connect(m_handIn, &QAction::triggered, m_assignments, &KisStudioAssignments::handIn);
    connect(m_assignments, &KisStudioAssignments::changed, this, &KisStudioExchange::slotUpdateActions);
    connect(viewManager(), SIGNAL(viewChanged()), m_assignments, SLOT(update()));
    slotUpdateActions();

    m_export->setProperty("studioTouchSection", i18n("Folder and export"));
    m_export->setProperty("studioTouchPanel", QUrl("qrc:/studioexchange/qml/FoldersPanel.qml"));
    m_export->setProperty("studioTouchObject", QVariant::fromValue<QObject *>(m_folders));
    connect(m_export, &QAction::triggered, this, &KisStudioExchange::slotQuickExport);
    connect(viewManager(), SIGNAL(viewChanged()), m_folders, SIGNAL(changed()));
}

void KisStudioExchange::slotQuickExport()
{
    // From a menu or a button there is no panel that shows how it went
    m_folders->exportAs("png");
    viewManager()->showFloatingMessage(m_folders->message(), QIcon());
}

void KisStudioExchange::slotUpdateActions()
{
#ifndef Q_OS_ANDROID
    // There is nothing to share with outside of Android
    m_share->setVisible(false);
#endif
    m_stage->setVisible(m_assignments->hasCurrent());
    m_handIn->setVisible(m_assignments->hasCurrent());
}

#include "KisStudioExchange.moc"

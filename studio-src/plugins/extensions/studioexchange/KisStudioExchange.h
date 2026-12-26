/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISSTUDIOEXCHANGE_H
#define KISSTUDIOEXCHANGE_H

#include <QVariantList>

#include <KisActionPlugin.h>

class KisStudioAssignments;
class KisStudioFolders;

/// Assignments from the learning app, and sharing pictures with other apps
class KisStudioExchange : public KisActionPlugin
{
    Q_OBJECT
public:
    KisStudioExchange(QObject *parent, const QVariantList &);

private Q_SLOTS:
    void slotUpdateActions();
    void slotQuickExport();

private:
    KisAction *m_share;
    KisAction *m_stage;
    KisAction *m_handIn;
    KisAction *m_export;
    KisStudioAssignments *m_assignments;
    KisStudioFolders *m_folders;
};

#endif // KISSTUDIOEXCHANGE_H

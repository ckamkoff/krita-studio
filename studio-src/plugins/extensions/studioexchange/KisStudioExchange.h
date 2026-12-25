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

/// Assignments from the learning app, and sharing pictures with other apps
class KisStudioExchange : public KisActionPlugin
{
    Q_OBJECT
public:
    KisStudioExchange(QObject *parent, const QVariantList &);

private Q_SLOTS:
    void slotUpdateActions();

private:
    KisAction *m_share;
    KisAction *m_stage;
    KisAction *m_handIn;
    KisStudioAssignments *m_assignments;
};

#endif // KISSTUDIOEXCHANGE_H

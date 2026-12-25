/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef STUDIOTUNING_H
#define STUDIOTUNING_H

#include <QVariant>

#include <KisActionPlugin.h>

/// Adds the Krita Studio settings page and offers file access once.
class StudioTuning : public KisActionPlugin
{
    Q_OBJECT
public:
    StudioTuning(QObject *parent, const QVariantList &);

private Q_SLOTS:
    void offerFileAccess();
};

#endif // STUDIOTUNING_H

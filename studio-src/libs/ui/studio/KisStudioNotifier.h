/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISSTUDIONOTIFIER_H
#define KISSTUDIONOTIFIER_H

#include <QObject>

#include <kis_types.h>

#include "kritaui_export.h"

/// Keeps every button, panel and canvas that shows a Krita Studio setting up to date
class KRITAUI_EXPORT KisStudioNotifier : public QObject
{
    Q_OBJECT
public:
    static KisStudioNotifier *instance();

Q_SIGNALS:
    /// The paper of \p image was set, changed or removed
    void sigPaperChanged(KisImageSP image);
    /// A paper was added to the library or deleted from it
    void sigPaperLibraryChanged();
    /// KisStudioQuickShapeConfig was saved
    void sigQuickShapeConfigChanged();
};

#endif // KISSTUDIONOTIFIER_H

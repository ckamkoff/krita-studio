/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisStudioNotifier.h"

#include <QGlobalStatic>

#include <kis_image.h>

Q_GLOBAL_STATIC(KisStudioNotifier, s_notifier)

KisStudioNotifier *KisStudioNotifier::instance()
{
    return s_notifier;
}

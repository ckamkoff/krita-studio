/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISSTUDIOPROCREATECONVERTER_H
#define KISSTUDIOPROCREATECONVERTER_H

#include <QStringList>

#include <brushengine/kis_paintop_preset.h>

struct KisStudioProcreateBrush;

/**
 * Makes a Krita brush that behaves like a Procreate one, as far as the two
 * engines allow, and adds it with its tip and grain to the user's resources.
 *
 * \p notes receives what couldn't be carried over.
 * Returns null and fills \p errorMessage on failure.
 */
namespace KisStudioProcreateConverter
{
KisPaintOpPresetSP import(const KisStudioProcreateBrush &brush, QStringList *notes, QString *errorMessage);
}

#endif // KISSTUDIOPROCREATECONVERTER_H

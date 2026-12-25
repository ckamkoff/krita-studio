/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KISSTUDIOTHERMAL_H
#define KISSTUDIOTHERMAL_H

#include <QString>

#include <kritaglobal_export.h>

/**
 * Eases off background previews before Android has to slow the processor down.
 *
 * Every 15 seconds Krita asks Android how close the tablet will be to
 * throttling 15 seconds from now ("headroom": 1.0 = severe throttling). From
 * that follows one of three levels. Painting and the canvas are never touched,
 * only work that Krita does on the side: layer thumbnails, overview, histogram
 * and channel previews wait for a longer pause in painting, and animation
 * frames are not rendered ahead.
 *
 * Without Android 11+, or with the SaveHeat switch off, the level is Normal.
 */
namespace KisStudioThermal
{

enum Level {
    Normal = 0,
    Warm,
    Hot
};

/// Safe from any thread, one atomic read.
KRITAGLOBAL_EXPORT Level level();

/// How long the user must have paused before side previews are calculated.
KRITAGLOBAL_EXPORT int previewDelayMs();

/// GUI thread only. Starts or stops watching, depending on the switch.
KRITAGLOBAL_EXPORT void applySwitches();

/// One line for the measurements on the settings page. GUI thread only.
KRITAGLOBAL_EXPORT QString report();
/// Forgets the highest value. GUI thread only.
KRITAGLOBAL_EXPORT void resetReport();

/**
 * The next level.
 * @param status Android's thermal status (0 none ... 3 severe ... 6 shutdown), negative if unknown
 * @param headroom Android's thermal headroom; NaN if unknown
 */
KRITAGLOBAL_EXPORT Level nextLevel(Level current, int status, float headroom);

} // namespace KisStudioThermal

#endif // KISSTUDIOTHERMAL_H

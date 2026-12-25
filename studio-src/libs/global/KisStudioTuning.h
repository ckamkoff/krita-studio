/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KISSTUDIOTUNING_H
#define KISSTUDIOTUNING_H

#include <QString>
#include <QVariant>
#include <QVector>

#include <kritaglobal_export.h>

/**
 * Krita Studio's tuning switches for the Galaxy Tab S11 Ultra.
 *
 * Every tuning change is one switch, so each can be measured on its own and
 * turned off again. There are two kinds:
 *
 *  - Setting switches write ordinary Krita settings (e.g. "fpsLimit").
 *    applySettings() writes them only while the user has not chosen a value,
 *    remembers what it wrote, and removes exactly that when the switch is
 *    turned off. A value the user sets in Krita's own dialogs always wins.
 *  - Feature switches turn code of ours on or off. isEnabled() is an atomic
 *    read, safe from any thread and cheap enough for hot paths.
 */
namespace KisStudioTuning
{

enum Switch {
    // Setting switches
    FrameRate120 = 0,
    UndoMemory,
    LargeTextures,
    InstantPreview,
    ShortDisplayDelay,
    // Feature switches
    HighRefreshDisplay,
    PerformanceHints,
    SaveHeat,
    LateTextPanel,
    ParallelLiquify,
    VisibleAutosave,
    RealFilePaths,
    UnbufferedPen,
    PredictedOutline,
    SwitchCount
};

struct Setting {
    QString key;
    QVariant value;
};

struct SwitchInfo {
    Switch id;
    QString configName;
    bool enabledByDefault;
    bool needsRestart;
    QString title;
    QString description;
    QVector<Setting> settings;   // empty for feature switches
};

KRITAGLOBAL_EXPORT const QVector<SwitchInfo> &switches();

KRITAGLOBAL_EXPORT bool isEnabled(Switch id);

/// GUI thread only. Saves the choice; call applySettings() after a batch.
KRITAGLOBAL_EXPORT void setEnabled(Switch id, bool enabled);

/// GUI thread only. Loads the switches and brings Krita's settings in line.
/// Called once at startup, before anything reads those settings.
KRITAGLOBAL_EXPORT void applySettings();

} // namespace KisStudioTuning

#endif // KISSTUDIOTUNING_H

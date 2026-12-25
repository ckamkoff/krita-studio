/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "KisStudioTuning.h"

#include <array>
#include <atomic>

#include <QMap>

#include <kconfiggroup.h>
#include <klocalizedstring.h>
#include <ksharedconfig.h>

namespace
{

constexpr const char *GROUP = "KritaStudioTuning";

// Off until applySettings() has run, so nothing of ours is active in tools
// and tests that never load the switches.
std::array<std::atomic<bool>, KisStudioTuning::SwitchCount> s_enabled{};

QString switchKey(const KisStudioTuning::SwitchInfo &info)
{
    return QStringLiteral("switch_") + info.configName;
}

QString appliedKey(const QString &settingKey)
{
    return QStringLiteral("applied_") + settingKey;
}

} // namespace

namespace KisStudioTuning
{

const QVector<SwitchInfo> &switches()
{
    static const QVector<SwitchInfo> list = {
        {FrameRate120, "frameRate120", true, true,
         i18n("Update the canvas up to 120 times a second"),
         i18n("Stock Krita stops at 100."),
         {{"fpsLimit", 120}}},
        {UndoMemory, "undoMemory", true, true,
         i18n("Keep more undo steps in memory"),
         i18n("500 steps instead of 200. Undo data stays in memory up to about 3 GB before it moves to storage "
              "(stock: about 150 MB), and storage for swapping grows from 4 to 16 GB."),
         {{"undoStackLimit", 500}, {"memorySoftLimitPercent", 40.0}, {"maxSwapSize", 16384}}},
        {LargeTextures, "largeTextures", true, true,
         i18n("Larger canvas tiles on the graphics chip"),
         i18n("512 pixel tiles instead of 256: fewer pieces to draw, more to upload for each small change."),
         {{"textureSize", 512}}},
        {InstantPreview, "instantPreview", true, true,
         i18n("Instant preview for large brushes"),
         i18n("Shows big strokes at lower resolution first, then fills in full detail."),
         {{"levelOfDetailEnabled", true}}},
        {ShortDisplayDelay, "shortDisplayDelay", false, true,
         i18n("Trial: shorter wait between stroke and screen"),
         i18n("Halves Krita's internal waiting time before each canvas update. May cost battery and heat."),
         {{"fpsLimit", 240}, {"tabletEventsDelay", 4}}},
        {HighRefreshDisplay, "highRefreshDisplay", true, false,
         i18n("Ask the display to stay at 120 Hz"),
         i18n("Otherwise the tablet may lower the rate by itself. Uses more battery."),
         {}},
        {PerformanceHints, "performanceHints", true, false,
         i18n("Tell Android when painting needs speed"),
         i18n("Lets the processor speed up when the pen comes near, before the stroke starts."),
         {}},
        {SaveHeat, "saveHeat", true, false,
         i18n("Ease off side work when the tablet gets hot"),
         i18n("Layer thumbnails, overview, histogram and animation frames wait until you pause, so painting stays "
              "smooth for longer. Nothing you paint is affected."),
         {}},
        {LateTextPanel, "lateTextPanel", true, true,
         i18n("Start faster: load the text panel when it is first opened"),
         i18n("The Text Properties panel takes a large share of the start, even while it is hidden. "
              "It opens with a short delay the first time instead."),
         {}},
        {ParallelLiquify, "parallelLiquify", true, false,
         i18n("Liquify on all processor cores"),
         i18n("Same result as stock Krita, calculated in parallel."),
         {}},
        {VisibleAutosave, "visibleAutosave", true, false,
         i18n("Autosave into the Krita Studio folder"),
         i18n("Needs all-files access."),
         {}},
        {RealFilePaths, "realFilePaths", true, false,
         i18n("Open and save files directly"),
         i18n("Uses the file itself instead of Android's file broker, when it is on the tablet or the memory card. "
              "Needs all-files access."),
         {}},
        {UnbufferedPen, "unbufferedPen", false, false,
         i18n("Trial: receive pen movement immediately"),
         i18n("Android normally delivers pen movement once per screen refresh. Can cause jitter."),
         {}},
        {PredictedOutline, "predictedOutline", false, false,
         i18n("Trial: brush outline runs slightly ahead"),
         i18n("Moves only the outline to where the pen is about to be. The painted stroke is not changed."),
         {}},
    };
    return list;
}

bool isEnabled(Switch id)
{
    return s_enabled[id].load(std::memory_order_relaxed);
}

void setEnabled(Switch id, bool enabled)
{
    KConfigGroup cfg = KSharedConfig::openConfig()->group(GROUP);
    cfg.writeEntry(switchKey(switches().at(id)), enabled);
    s_enabled[id].store(enabled, std::memory_order_relaxed);
}

void applySettings()
{
    KConfigGroup studio = KSharedConfig::openConfig()->group(GROUP);
    KConfigGroup krita = KSharedConfig::openConfig()->group("");

    // Every setting any switch manages -> the value wanted now (invalid = none).
    // Later switches win, so ShortDisplayDelay overrides FrameRate120.
    QMap<QString, QVariant> wanted;
    Q_FOREACH (const SwitchInfo &info, switches()) {
        const bool enabled = studio.readEntry(switchKey(info), info.enabledByDefault);
        s_enabled[info.id].store(enabled, std::memory_order_relaxed);
        Q_FOREACH (const Setting &setting, info.settings) {
            QVariant &value = wanted[setting.key];
            if (enabled) {
                value = setting.value;
            }
        }
    }

    for (auto it = wanted.constBegin(); it != wanted.constEnd(); ++it) {
        const QString current = krita.readEntry(it.key(), QString());
        const QString applied = studio.readEntry(appliedKey(it.key()), QString());

        const bool isOurs = !applied.isEmpty() && current == applied;
        const bool isUnset = !krita.hasKey(it.key());

        if (!isUnset && !isOurs) {
            // The user chose this value. Leave it and forget ours.
            studio.deleteEntry(appliedKey(it.key()));
            continue;
        }

        if (it.value().isValid()) {
            krita.writeEntry(it.key(), it.value());
            studio.writeEntry(appliedKey(it.key()), krita.readEntry(it.key(), QString()));
        } else if (isOurs) {
            krita.deleteEntry(it.key());
            studio.deleteEntry(appliedKey(it.key()));
        }
    }

    // Android ends the app without a clean exit, so write now.
    KSharedConfig::openConfig()->sync();
}

} // namespace KisStudioTuning

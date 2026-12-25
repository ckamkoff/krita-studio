/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KISSTUDIOPERF_H
#define KISSTUDIOPERF_H

#include <QString>
#include <QtGlobal>

#include <kritaglobal_export.h>

/**
 * Frame, stroke and pen timing for Krita Studio.
 *
 * Two uses:
 *  - Android performance hints (ADPF): one hint session for the thread that
 *    draws the canvas and one for the stroke worker threads, with a 120 Hz
 *    (8.3 ms) target. No core pinning; Android picks the cores.
 *  - Measurements the user can read on the tablet, without a computer.
 *
 * The scoped timers cost two clock reads. Without Android 13+ the hint part
 * does nothing.
 */
namespace KisStudioPerf
{

/// Around the canvas paint, in the GUI thread.
class KRITAGLOBAL_EXPORT FrameTimer
{
public:
    FrameTimer();
    ~FrameTimer();
private:
    Q_DISABLE_COPY(FrameTimer)
    qint64 m_start;
};

/// Around one job of the image update scheduler, in its worker thread.
class KRITAGLOBAL_EXPORT JobTimer
{
public:
    JobTimer();
    ~JobTimer();
private:
    Q_DISABLE_COPY(JobTimer)
    qint64 m_start;
};

/// For each pen event on the canvas, in the GUI thread.
/// @param timestampMs when Android read the pen (milliseconds, monotonic clock)
/// @param drawing true while the pen touches the screen
KRITAGLOBAL_EXPORT void penEvent(quint64 timestampMs, bool drawing);

/// The pen was lifted.
KRITAGLOBAL_EXPORT void penReleased();

/// Plain-text measurements since the last reset. GUI thread only.
KRITAGLOBAL_EXPORT QString report();
KRITAGLOBAL_EXPORT void resetReport();

} // namespace KisStudioPerf

#endif // KISSTUDIOPERF_H

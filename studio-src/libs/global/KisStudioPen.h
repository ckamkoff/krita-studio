/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KISSTUDIOPEN_H
#define KISSTUDIOPEN_H

#include <QPointF>

#include <kritaglobal_export.h>

/**
 * Pen and display switches that live on the Android side (StudioBridge.java).
 */
namespace KisStudioPen
{

/// Passes the current switches on to Android. GUI thread only.
KRITAGLOBAL_EXPORT void applySwitches();

/**
 * How far ahead of the last pen reading the pen is expected to be, in physical
 * screen pixels. Null while the pen is up or the switch is off.
 *
 * Only for things drawn on top of the canvas. Never feed this into a stroke:
 * a wrong guess would stay in the painting.
 */
KRITAGLOBAL_EXPORT QPointF predictedOffset();

} // namespace KisStudioPen

#endif // KISSTUDIOPEN_H

/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef KISSTUDIOSTORAGE_H
#define KISSTUDIOSTORAGE_H

#include <QString>

#include <kritaglobal_export.h>

/**
 * The visible "Krita Studio" folder in the tablet's shared storage, and
 * direct file access. Both need Android's all-files access; without it (or on
 * other platforms) Krita behaves as stock.
 */
namespace KisStudioStorage
{

/// Whether Android lets us use shared storage directly.
KRITAGLOBAL_EXPORT bool hasAllFilesAccess();

/// Opens Android's settings page where the user can allow it.
KRITAGLOBAL_EXPORT void requestAllFilesAccess();

/// ".../Krita Studio", or an empty string without access.
KRITAGLOBAL_EXPORT QString rootFolder();

/// A subfolder of rootFolder(), created if missing. Known names: resources,
/// plugins, autosave, references, exports, learning-exchange/in,
/// learning-exchange/out. Empty without access.
KRITAGLOBAL_EXPORT QString folder(const QString &name);

/// Creates the whole folder layout. Returns false without access.
KRITAGLOBAL_EXPORT bool createFolders();

/// The path of a new file (or folder, without an extension) in "exports" that
/// doesn't exist yet. Empty if there is no access, so that Krita has to ask.
KRITAGLOBAL_EXPORT QString newExport(const QString &name, const QString &extension);

/// Where the time-lapse recorder keeps its pictures. Empty if there is no access.
KRITAGLOBAL_EXPORT QString recordingsFolder();

/// Where autosaves and backups go: our folder if switched on and allowed,
/// otherwise @p stockLocation. Unsaved work in the other of the two is moved
/// over, so it is still offered for recovery. GUI thread only.
KRITAGLOBAL_EXPORT QString autosaveFolder(const QString &stockLocation);

/// Turns the content:// address of a picked file into its real path when we
/// can read and write that file directly; otherwise returns @p url unchanged.
KRITAGLOBAL_EXPORT QString resolvePickedFile(const QString &url);

/// The path a content:// address stands for, or an empty string if it doesn't
/// name a plain file. Pure text conversion, does not look at the disk.
KRITAGLOBAL_EXPORT QString pathFromContentUrl(const QString &url, const QString &primaryStorage);

} // namespace KisStudioStorage

#endif // KISSTUDIOSTORAGE_H

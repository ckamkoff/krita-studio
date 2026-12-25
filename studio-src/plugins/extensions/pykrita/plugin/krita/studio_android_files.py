# SPDX-FileCopyrightText: 2026 Krita Studio
# SPDX-License-Identifier: GPL-3.0-or-later
"""Give Python plugins ordinary file paths on Android.

Android's file picker answers with content:// addresses. Krita can read those,
but Python's open(), os.listdir() and zipfile cannot. Once the app has
all-files access, most of them name a real place under /storage; this module
turns the picker's answers into that path. An answer without a reachable path
is passed on unchanged.

Files picked through Krita's own FileDialog are already converted in C++
(KisStudioStorage). This covers folders, and plugins that use Qt's QFileDialog
directly. The matching rules are the same as there.
"""
import os
import posixpath
import re
from urllib.parse import unquote

PRIMARY = "/storage/emulated/0"
_PATTERN = re.compile(
    r"^content://(com\.android\.(?:externalstorage|providers\.downloads)\.documents)/"
    r"(?:tree/([^/?#]+)/?)?(?:document/([^/?#]+))?$")


def path_from_content_url(url, primary=PRIMARY):
    """The /storage path a picker address stands for, or None."""
    m = _PATTERN.match(url)
    if not m or not (m.group(2) or m.group(3)):
        return None
    volume, colon, rest = unquote(m.group(3) or m.group(2)).partition(":")
    if not colon:
        return None
    if m.group(1).endswith("downloads.documents"):
        if volume != "raw" or not rest.startswith("/"):
            return None
        path = rest
    elif volume == "primary":
        path = primary + "/" + rest
    elif re.fullmatch(r"[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}", volume):
        path = "/storage/" + volume + "/" + rest
    else:
        return None
    path = path.rstrip("/")
    # Never let ".." lead somewhere else than the picker showed.
    return path if posixpath.normpath(path) == path else None


def real_path(url):
    """url as a usable path when there is one; anything else unchanged."""
    if not isinstance(url, str) or not url.startswith("content://"):
        return url
    path = path_from_content_url(url)
    return path if path and os.access(path, os.R_OK | os.W_OK) else url


def install(file_dialog, qfile_dialog):
    """Wrap the pickers of libkis' FileDialog and Qt's QFileDialog."""
    def static(cls, name, convert):
        original = getattr(cls, name)

        def picked(*args, **kwargs):
            return convert(original(*args, **kwargs))
        picked.__name__ = name
        setattr(cls, name, staticmethod(picked))

    def one(answer):
        return real_path(answer)

    def many(answer):
        return [real_path(a) for a in answer]

    static(file_dialog, "getExistingDirectory", one)
    static(qfile_dialog, "getExistingDirectory", one)
    # QFileDialog's static functions return (answer, chosen filter).
    static(qfile_dialog, "getOpenFileName", lambda a: (one(a[0]), a[1]))
    static(qfile_dialog, "getSaveFileName", lambda a: (one(a[0]), a[1]))
    static(qfile_dialog, "getOpenFileNames", lambda a: (many(a[0]), a[1]))

    selected = qfile_dialog.selectedFiles
    qfile_dialog.selectedFiles = lambda self: many(selected(self))

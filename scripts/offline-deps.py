#!/usr/bin/env python3
"""Let KDE's Package.Registry work from the local package cache alone.

invent.kde.org refuses GitHub Actions runners, and Registry always contacts it,
even when every package is already cached. This edits the pinned copy of
krita-ci-utilities/components/Package.py so that it never does. Used together
with KDECI_ALLOW_PACKAGE_OVERRIDE_BY_CACHE=1, KDE's own switch for preferring
cached packages. Fails loudly if the file no longer looks as expected.

Usage: offline-deps.py <path to Package.py>
"""
import sys

path = sys.argv[1]
text = open(path).read()
anchor = "        # Now we reach out to the remote registry...\n"
if text.count(anchor) != 1:
    sys.exit(f"offline-deps: {path} changed upstream; re-check this edit")
text = text.replace(
    anchor,
    "        # Krita Studio: offline, use only the packages found above\n"
    "        self.remoteRegistry = None\n"
    "        print(f'## Offline: {len(self.cachedPackages)} cached packages')\n"
    "        return\n\n" + anchor)
open(path, "w").write(text)

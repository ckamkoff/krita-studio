#!/usr/bin/env bash
# Hook 80: build the plugin for the learning app's assignments and for sharing
# (studio-src/plugins/extensions/studioexchange).
#
# Usage: hooks/80-exchange-plugin.sh <krita-source-dir>
set -euo pipefail
KRITA_SRC="${1:?krita source dir}"
LIST="$KRITA_SRC/plugins/extensions/CMakeLists.txt"
LINE="add_subdirectory(studioexchange)"

[ -f "$KRITA_SRC/plugins/extensions/studioexchange/CMakeLists.txt" ] || {
  echo "hook 80: studioexchange missing; copy studio-src/ before running hooks" >&2; exit 1; }
grep -qxF "$LINE" "$LIST" || printf '%s\n' "$LINE" >> "$LIST"
echo "hook 80: applied"

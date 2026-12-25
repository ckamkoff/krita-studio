#!/usr/bin/env bash
# Hook 40: build the touch interface plugin (studio-src/plugins/extensions/studiotouch).
#
# Usage: hooks/40-touch-plugin.sh <krita-source-dir>
set -euo pipefail
KRITA_SRC="${1:?krita source dir}"
LIST="$KRITA_SRC/plugins/extensions/CMakeLists.txt"
LINE="add_subdirectory( studiotouch )  # Krita Studio hook (hooks/40-touch-plugin.sh)"

[ -f "$KRITA_SRC/plugins/extensions/studiotouch/CMakeLists.txt" ] || {
  echo "hook 40: studiotouch missing; copy studio-src/ before running hooks" >&2; exit 1; }
# The plugin leans on Krita's canvas-only mode and on this plugin version.
grep -q 'view_show_canvas_only' "$KRITA_SRC/libs/ui/KisViewManager.cpp" || {
  echo "hook 40: Krita's canvas-only action is gone; re-check StudioTouchPlugin.cpp" >&2; exit 1; }

grep -qF "$LINE" "$LIST" || printf '\n%s\n' "$LINE" >> "$LIST"
echo "hook 40: applied"

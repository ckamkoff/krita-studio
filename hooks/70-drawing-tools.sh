#!/usr/bin/env bash
# Hook 70: ship the drawing tools bundle (made by drawing-tools/make_tools.py).
#
# Usage: hooks/70-drawing-tools.sh <krita-source-dir>
set -euo pipefail
KRITA_SRC="${1:?krita source dir}"
LIST="$KRITA_SRC/krita/data/bundles/CMakeLists.txt"
BUNDLE=Krita_Studio_Drawing_Tools.bundle

[ -f "$KRITA_SRC/krita/data/bundles/$BUNDLE" ] || { echo "hook 70: $BUNDLE missing; copy studio-src/ first" >&2; exit 1; }
if ! grep -qF "$BUNDLE" "$LIST"; then
  grep -qE '^ +RGBA_brushes\.bundle$' "$LIST" || { echo "hook 70: Krita's bundle list changed" >&2; exit 1; }
  sed -i "s/^\( *\)RGBA_brushes\.bundle\$/&\n\1$BUNDLE/" "$LIST"
fi
echo "hook 70: applied"

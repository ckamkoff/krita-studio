#!/usr/bin/env bash
# Hook 70: ship our brush bundles, the drawing tools (drawing-tools/make_tools.py)
# and the art styles (drawing-tools/make_styles.py).
#
# Usage: hooks/70-drawing-tools.sh <krita-source-dir>
set -euo pipefail
KRITA_SRC="${1:?krita source dir}"
LIST="$KRITA_SRC/krita/data/bundles/CMakeLists.txt"

for BUNDLE in Krita_Studio_Drawing_Tools.bundle Krita_Studio_Art_Styles.bundle; do
  [ -f "$KRITA_SRC/krita/data/bundles/$BUNDLE" ] || { echo "hook 70: $BUNDLE missing; copy studio-src/ first" >&2; exit 1; }
  if ! grep -qF "$BUNDLE" "$LIST"; then
    grep -qE '^ +RGBA_brushes\.bundle$' "$LIST" || { echo "hook 70: Krita's bundle list changed" >&2; exit 1; }
    sed -i "s/^\( *\)RGBA_brushes\.bundle\$/&\n\1$BUNDLE/" "$LIST"
  fi
done
echo "hook 70: applied"

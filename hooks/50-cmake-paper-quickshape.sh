#!/usr/bin/env bash
# Hook 50 (M5): add paper, QuickShape, ColorDrop and brush import to Krita's build lists.
#
# Appended by script, not by patch, so it can't conflict with other themes
# that add their own plugins to the same lists.
#
# Usage: hooks/50-cmake-paper-quickshape.sh <krita-source-dir>
set -euo pipefail
KRITA_SRC="${1:?krita source dir}"

append() { # <file> <line>
  [ -f "$KRITA_SRC/$1" ] || { echo "hook 50: $1 not found" >&2; exit 1; }
  grep -qxF "$2" "$KRITA_SRC/$1" || printf '%s\n' "$2" >> "$KRITA_SRC/$1"
}

append krita/data/CMakeLists.txt         'add_subdirectory(studio_papers)'
append plugins/dockers/CMakeLists.txt    'add_subdirectory(studiopaper)'
append plugins/extensions/CMakeLists.txt 'add_subdirectory(studiotools)'
append plugins/extensions/CMakeLists.txt 'add_subdirectory(studiobrushimport)'

# Sources of libkritaui: right after the opening of its source list
UI="$KRITA_SRC/libs/ui/CMakeLists.txt"
if ! grep -q 'studio/KisStudioPaper.cpp' "$UI"; then
  grep -qxF 'set(kritaui_LIB_SRCS' "$UI" || { echo "hook 50: kritaui_LIB_SRCS changed upstream" >&2; exit 1; }
  sed -i '/^set(kritaui_LIB_SRCS$/a\
    studio/KisStudioColorDrop.cpp\
    studio/KisStudioNotifier.cpp\
    studio/KisStudioPaper.cpp\
    studio/KisStudioPaperDecoration.cpp\
    studio/KisStudioPaperLibrary.cpp\
    studio/KisStudioQuickShape.cpp\
    studio/KisStudioShapeRecognizer.cpp' "$UI"
fi
echo "hook 50: applied"

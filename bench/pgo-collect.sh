#!/usr/bin/env bash
# Fetch the recorded profile from the tablet after painting with a
# "pgo-record" build, and merge it for a STUDIO_PGO=use build.
#
# Usage: bench/pgo-collect.sh <output.profdata>
# Needs: adb connected to the tablet, ANDROID_NDK_ROOT (NDK 27.3, the same
#        clang that built the app).
set -euo pipefail
OUT="${1:?output file}"
PACKAGE="${STUDIO_APPLICATION_ID:-krita.studio}"
: "${ANDROID_NDK_ROOT:?set ANDROID_NDK_ROOT}"
TMP="$(mktemp -d)"
adb pull "/storage/emulated/0/Android/data/$PACKAGE/files/pgo" "$TMP/pgo"
"$ANDROID_NDK_ROOT"/toolchains/llvm/prebuilt/*/bin/llvm-profdata merge -o "$OUT" "$TMP"/pgo/*.profraw
ls -l "$OUT"
echo "Raw files are still in $TMP/pgo"

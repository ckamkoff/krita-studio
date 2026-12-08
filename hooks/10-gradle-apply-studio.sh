#!/usr/bin/env bash
# Hook 10: make Krita's APK build.gradle load our studio.gradle.
#
# Why a scripted hook and not a .patch: this is a one-line append at the end
# of build.gradle, and a diff would need the file's last lines as context,
# which change between Krita releases (dependency versions live there).
# Appending is stable across releases; the check below fails loudly if it
# ever stops working.
#
# Usage: hooks/10-gradle-apply-studio.sh <krita-source-dir>
set -euo pipefail
KRITA_SRC="${1:?krita source dir}"
GRADLE="$KRITA_SRC/packaging/android/apk/build.gradle"
LINE="apply from: 'studio.gradle'  // Krita Studio hook (hooks/10-gradle-apply-studio.sh)"

[ -f "$GRADLE" ] || { echo "hook 10: $GRADLE not found" >&2; exit 1; }
[ -f "$KRITA_SRC/packaging/android/apk/studio.gradle" ] || {
  echo "hook 10: studio.gradle missing; copy studio-src/ before running hooks" >&2; exit 1; }

# Upstream contract this hook relies on. If any of these disappear, stop and
# re-check the hook against the new Krita version instead of building blind.
grep -q 'namespace = "org.krita"' "$GRADLE" || { echo "hook 10: namespace line changed upstream" >&2; exit 1; }
grep -q 'buildTypes'               "$GRADLE" || { echo "hook 10: buildTypes block missing" >&2; exit 1; }

if ! grep -qF "apply from: 'studio.gradle'" "$GRADLE"; then
  printf '\n%s\n' "$LINE" >> "$GRADLE"
fi
grep -qF "apply from: 'studio.gradle'" "$GRADLE"
echo "hook 10: applied"

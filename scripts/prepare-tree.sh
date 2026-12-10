#!/usr/bin/env bash
# Pin and overlay: fetch Krita at KRITA_REF, verify it, apply patches/,
# copy studio-src/ over the tree, run hooks/.
#
# Result: $STUDIO_SRC is a git repo at the pinned commit with one extra
# commit ("Krita Studio overlay") holding all our changes, so
# `git -C $STUDIO_SRC show --stat HEAD` lists exactly what we touch.
. "$(dirname "$0")/lib.sh"

echo "== Krita $KRITA_TAG ($KRITA_COMMIT) -> $STUDIO_SRC"
rm -rf "$STUDIO_SRC"
mkdir -p "$(dirname "$STUDIO_SRC")"

git init -q "$STUDIO_SRC"
git config --global --get-all safe.directory | grep -qxF "$STUDIO_SRC" \
  || git config --global --add safe.directory "$STUDIO_SRC"
git -C "$STUDIO_SRC" remote add origin "$KRITA_REPO"
# Fetch the tag itself and check it peels to the pin.
if ! git -C "$STUDIO_SRC" fetch -q --depth=1 origin "refs/tags/$KRITA_TAG:refs/tags/$KRITA_TAG"; then
  echo "::error::tag $KRITA_TAG not found in $KRITA_REPO. Tags that look like ${KRITA_TAG#v}:" >&2
  git ls-remote --tags "$KRITA_REPO" | grep -F "${KRITA_TAG#v}" >&2 || echo "(none)" >&2
  echo "Branches named like ${KRITA_TAG#v} or 5.3:" >&2
  git ls-remote --heads "$KRITA_REPO" | grep -E "${KRITA_TAG#v}|5\.3" >&2 || echo "(none)" >&2
  echo "Refs pointing at KRITA_COMMIT $KRITA_COMMIT:" >&2
  git ls-remote "$KRITA_REPO" | grep "^$KRITA_COMMIT" >&2 || echo "(none)" >&2
  exit 1
fi
TAG_COMMIT="$(git -C "$STUDIO_SRC" rev-parse "refs/tags/$KRITA_TAG^{commit}")"
if [ "$TAG_COMMIT" != "$KRITA_COMMIT" ]; then
  echo "::error::KRITA_REF mismatch: tag $KRITA_TAG is $TAG_COMMIT but KRITA_COMMIT is $KRITA_COMMIT." >&2
  echo "If the tag is right, set KRITA_COMMIT=$TAG_COMMIT in KRITA_REF." >&2
  exit 1
fi
git -C "$STUDIO_SRC" -c advice.detachedHead=false checkout -q "$KRITA_COMMIT"
echo "== pin verified: $KRITA_TAG = $KRITA_COMMIT"

# The source must define KRITA_VERSION for its Qt5 build (the Qt6 build
# defines a 6.x string next to it).
if ! grep -qF "set(KRITA_VERSION_STRING \"$KRITA_VERSION\")" "$STUDIO_SRC/CMakeLists.txt"; then
  echo "::error::$KRITA_TAG does not define Krita $KRITA_VERSION. Versions in its CMakeLists.txt:" >&2
  grep -F 'set(KRITA_VERSION_STRING' "$STUDIO_SRC/CMakeLists.txt" >&2
  exit 1
fi
echo "== $KRITA_TAG defines Krita $KRITA_VERSION (Qt5 build)"

# Upstream toolchain contract: our SDK/NDK must match what Krita asks for.
GRADLE="$STUDIO_SRC/packaging/android/apk/build.gradle"
grep -q "ndkVersion \"$STUDIO_NDK_VERSION\"" "$GRADLE" \
  || { echo "::error::Krita's ndkVersion differs from STUDIO_NDK_VERSION ($STUDIO_NDK_VERSION); update scripts/lib.sh" >&2; grep -n ndkVersion "$GRADLE" >&2; exit 1; }
grep -q "buildToolsVersion \"$STUDIO_BUILD_TOOLS\"" "$GRADLE" \
  || { echo "::error::Krita's buildToolsVersion differs from STUDIO_BUILD_TOOLS ($STUDIO_BUILD_TOOLS); update scripts/lib.sh" >&2; grep -n buildToolsVersion "$GRADLE" >&2; exit 1; }

git -C "$STUDIO_SRC" config user.name  "Krita Studio build"
git -C "$STUDIO_SRC" config user.email "build@localhost"

# 1. Hook patches (git am, in version order).
shopt -s nullglob
patches=( "$REPO_ROOT"/patches/*.patch )
if [ ${#patches[@]} -gt 0 ]; then
  printf '%s\n' "${patches[@]}" | sort -V | while read -r p; do
    echo "== patch $(basename "$p")"
    git -C "$STUDIO_SRC" am --3way -q "$p"
  done
fi

# 2. Overlay: our own files, copied over the tree.
cp -a "$REPO_ROOT/studio-src/." "$STUDIO_SRC/"

# 3. Scripted hooks (tiny edits that are more stable as scripts than diffs).
for h in "$REPO_ROOT"/hooks/*.sh; do
  echo "== hook $(basename "$h")"
  bash "$h" "$STUDIO_SRC"
done

git -C "$STUDIO_SRC" add -A
git -C "$STUDIO_SRC" commit -q -m "Krita Studio overlay" || true
echo "== overlay commit:"
git -C "$STUDIO_SRC" show --stat --format='%h %s' HEAD

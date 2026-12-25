#!/usr/bin/env bash
# Build an unsigned release APK of the prepared tree with Krita's own CI
# tooling, the same sequence as upstream's build-tools/ci-scripts/android.yml.
#
# Usage: scripts/build-apk.sh <build-number>
# Needs: scripts/prepare-tree.sh already run; JDK 17; Python 3.10+;
#        ANDROID_SDK_ROOT with the packages from scripts/setup-toolchain.sh.
# Optional env: STUDIO_LOGCAT=1 adds -DANDROID_ENABLE_STDIO_FORWARDING=ON
#               (forwards qDebug/stdio to logcat; for measurement builds).
. "$(dirname "$0")/lib.sh"
BUILD_NUMBER="${1:?build number}"
studio_version "$BUILD_NUMBER"

: "${ANDROID_SDK_ROOT:?set ANDROID_SDK_ROOT}"
export ANDROID_HOME="$ANDROID_SDK_ROOT"
export ANDROID_NDK_ROOT="$ANDROID_SDK_ROOT/ndk/$STUDIO_NDK_VERSION"
export ANDROID_NDK_HOME="$ANDROID_NDK_ROOT"
export KDECI_ANDROID_SDK_ROOT="$ANDROID_SDK_ROOT"
export KDECI_ANDROID_NDK_ROOT="$ANDROID_NDK_ROOT"
[ -d "$ANDROID_NDK_ROOT" ] || { echo "NDK $STUDIO_NDK_VERSION not installed; run scripts/setup-toolchain.sh" >&2; exit 1; }

# Read the dependency branches from the pinned tree's own CI config, so the
# deps always match the Krita version we build (falls back to master).
ci_var() {
  local v
  v="$(grep -E "^\s*$1:" "$STUDIO_SRC/.gitlab-ci.yml" 2>/dev/null | head -1 | sed -E "s/^[^:]+:\s*['\"]?([^'\"]+)['\"]?\s*$/\1/")"
  echo "${v:-master}"
}
DEPS_BRANCH="$(ci_var DEPS_BRANCH_NAME_ANDROID)"

# Upstream CI variables (android.yml: .android-base, -release, arm64 mixin).
export KDECI_ANDROID_ABI="$STUDIO_ABI"
export KDECI_BUILD_TYPE=Release
export KDECI_GITLAB_SERVER=https://invent.kde.org/
export KDECI_PACKAGE_PROJECT="teams/ci-artifacts/krita-android-$STUDIO_ABI"
export KDECI_COMPRESS_PACKAGES_ON_DOWNLOAD=False
export KDECI_SKIP_ECM_ANDROID_TOOLCHAIN=True
export KDECI_REPO_METADATA_PATH="$STUDIO_SRC/krita-deps-management/repo-metadata"
export KDECI_EXTRA_CMAKE_ARGS="-DHIDE_SAFE_ASSERTS=ON -DBUILD_TESTING=OFF"
if [ "${STUDIO_LOGCAT:-0}" = 1 ]; then
  KDECI_EXTRA_CMAKE_ARGS="$KDECI_EXTRA_CMAKE_ARGS -DANDROID_ENABLE_STDIO_FORWARDING=ON"
fi
# Extra CMake arguments, one file per theme so parallel branches never edit the
# same line: every non-comment line of cmake-args.d/*.args is appended.
# Lines may use $STUDIO_SRC (expanded here).
shopt -s nullglob
for f in "$REPO_ROOT"/cmake-args.d/*.args; do
  while IFS= read -r line || [ -n "$line" ]; do
    case "$line" in ''|\#*) continue ;; esac
    KDECI_EXTRA_CMAKE_ARGS="$KDECI_EXTRA_CMAKE_ARGS ${line//\$STUDIO_SRC/$STUDIO_SRC}"
  done < "$f"
done
shopt -u nullglob
echo "== extra CMake args: $KDECI_EXTRA_CMAKE_ARGS"
export CMAKE_TOOLCHAIN_FILE="$STUDIO_SRC/krita-deps-management/tools/android-toolchain-krita.cmake"
export KRITACI_ANDROID_PACKAGE_TYPE=release      # assembleRelease, no SHA suffix
export KRITACI_SKIP_UPLOAD_NIGHTLY_PACKAGE=True
export KRITACI_ARCHIVE_ARTIFACTS=False
export KRITACI_SKIP_COMMON_ARTIFACTS=False
export CI_COMMIT_SHORT_SHA="${KRITA_COMMIT:0:7}"
mkdir -p "$KDECI_WORKDIR_PATH" "$KDECI_CACHE_PATH" "$KDECI_CC_CACHE"

# Our identity, read by studio-src/packaging/android/apk/studio.gradle.
export STUDIO_APPLICATION_ID STUDIO_VERSION_CODE STUDIO_VERSION_NAME

echo "== Krita Studio $STUDIO_VERSION_NAME (code $STUDIO_VERSION_CODE) id=$STUDIO_APPLICATION_ID"
echo "== deps branch: $DEPS_BRANCH"

cd "$STUDIO_SRC" || exit 1
rm -rf krita-deps-management venv
fetch_pinned() {   # repo commit dir
  git init -q "$3"
  git -C "$3" fetch -q --depth=1 "$1" "$2"
  git -C "$3" -c advice.detachedHead=false checkout -q FETCH_HEAD
}
fetch_pinned "$KDE_DEPS_REPO" "$KDE_DEPS_COMMIT" krita-deps-management
fetch_pinned "$KDE_CI_REPO" "$KDE_CI_COMMIT" krita-deps-management/ci-utilities
# KDE's prebuilt Qt and libraries live only on invent.kde.org. Use the copies
# in KDECI_CACHE_PATH when they are there, without asking the server.
if compgen -G "$KDECI_CACHE_PATH/ext_qt-*.tar" >/dev/null && [ "${STUDIO_ONLINE_DEPS:-0}" != 1 ]; then
  python3 "$REPO_ROOT/scripts/offline-deps.py" krita-deps-management/ci-utilities/components/Package.py
  export KDECI_ALLOW_PACKAGE_OVERRIDE_BY_CACHE=1
fi
echo "== krita-deps-management $(git -C krita-deps-management rev-parse --short HEAD), ci-utilities $(git -C krita-deps-management/ci-utilities rev-parse --short HEAD)"

python3 -m venv venv --upgrade-deps
. venv/bin/activate
pip install -q -r krita-deps-management/requirements.txt
. venv/bin/activate   # re-activate so the venv's meson wins (as upstream does)
unset VIRTUAL_ENV

python3 -u krita-deps-management/tools/replace-branch-in-seed-file.py \
  krita-deps-management/latest/krita-deps.yml -p -o branch-corrected-deps.yml -d "$DEPS_BRANCH"
python3 -u krita-deps-management/tools/generate-deps-file.py -s branch-corrected-deps.yml -o .kde-ci.yml

# KDE's build in two steps, so our own dependencies (deps.d/*.sh, e.g. Python)
# can be built against KDE's prebuilt Qt before Krita is configured. Each
# script gets the install prefix as its first argument.
run_ci_build() {
  python3 -u krita-deps-management/ci-utilities/run-ci-build.py --project krita \
    --branch "$DEPS_BRANCH" --platform "Android/$KDECI_ANDROID_ABI/Qt5/Shared" "$@"
}
run_ci_build --only-deps
shopt -s nullglob
for f in "$REPO_ROOT"/deps.d/*.sh; do
  echo "== deps.d/$(basename "$f")"
  bash "$f" "$KDECI_WORKDIR_PATH/krita/_install"
done
shopt -u nullglob
# Used by .github/workflows/python.yml to test the Python layer on its own.
[ "${STUDIO_ONLY_DEPS:-0}" != 1 ] || { echo "== STUDIO_ONLY_DEPS: stopping before Krita"; exit 0; }
run_ci_build --only-build --skip-dependencies-fetch --skip-publishing

python3 -u build-tools/ci-scripts/build-android-package.py

PKG_DIR="$KDECI_WORKDIR_PATH/krita/_packaging"
shopt -s nullglob
apks=( "$PKG_DIR"/*.apk )
[ ${#apks[@]} -eq 1 ] || { echo "expected exactly one APK in $PKG_DIR, found ${#apks[@]}" >&2; ls -la "$PKG_DIR" >&2; exit 1; }
mkdir -p "$STUDIO_OUT"
UNSIGNED="$STUDIO_OUT/krita-studio-$STUDIO_VERSION_NAME-$STUDIO_ABI-unsigned.apk"
cp "${apks[0]}" "$UNSIGNED"

# Check the identity actually landed in the APK before anyone installs it.
AAPT2="$ANDROID_SDK_ROOT/build-tools/$STUDIO_BUILD_TOOLS/aapt2"
BADGING="$("$AAPT2" dump badging "$UNSIGNED" | head -3)"
echo "$BADGING"
echo "$BADGING" | grep -q "package: name='$STUDIO_APPLICATION_ID' versionCode='$STUDIO_VERSION_CODE' versionName='$STUDIO_VERSION_NAME'" \
  || { echo "::error::APK identity is not what studio.gradle should set" >&2; exit 1; }
echo "== unsigned APK: $UNSIGNED"

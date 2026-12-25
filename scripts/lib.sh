# shellcheck shell=bash
# Shared helpers. Source me: . "$(dirname "$0")/lib.sh"
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# Read KEY=VALUE lines (no quotes, no spaces around =) from a file into env.
load_kv() {
  local f="$1" line key val
  while IFS= read -r line || [ -n "$line" ]; do
    case "$line" in ''|\#*) continue ;; esac
    key="${line%%=*}"; val="${line#*=}"
    export "$key=$val"
  done < "$f"
}

load_kv "$REPO_ROOT/KRITA_REF"
load_kv "$REPO_ROOT/DEPS_REF"
_abi_override="${STUDIO_ABI:-}"
load_kv "$REPO_ROOT/studio.env"
# The ABI alone may be overridden from the environment (x86_64 emulator tests).
[ -z "$_abi_override" ] || export STUDIO_ABI="$_abi_override"
unset _abi_override

# Toolchain versions. Must match Krita's packaging/android/apk/build.gradle
# (ndkVersion, buildToolsVersion, targetSdkVersion) at the pinned commit;
# scripts/prepare-tree.sh checks this.
export STUDIO_NDK_VERSION=27.3.13750724
export STUDIO_BUILD_TOOLS=36.0.0
export STUDIO_PLATFORM=android-36

# Work locations (overridable). CI puts them on /mnt, which has the space.
export STUDIO_SRC="${STUDIO_SRC:-$REPO_ROOT/_work/src/krita}"
export KDECI_WORKDIR_PATH="${KDECI_WORKDIR_PATH:-$REPO_ROOT/_work/wd}"
export KDECI_CACHE_PATH="${KDECI_CACHE_PATH:-$REPO_ROOT/_work/cache/artifacts/}"
export KDECI_CC_CACHE="${KDECI_CC_CACHE:-$REPO_ROOT/_work/cache/ccache/}"
export STUDIO_OUT="${STUDIO_OUT:-$REPO_ROOT/_out}"

# Krita's Qt5 version from KRITA_REF, e.g. 5.3.5 -> 5 3 5. Krita's occasional
# fourth part (5.3.5.1) is left out: our own fourth part is the build number.
krita_version_parts() {
  local v="$KRITA_VERSION"
  IFS=. read -r KRITA_V_MAJOR KRITA_V_MINOR KRITA_V_PATCH _ <<<"$v"
  export KRITA_V_MAJOR KRITA_V_MINOR KRITA_V_PATCH
}

# Build number -> versionName and versionCode.
#   versionName 5.3.5.<build>          (Git tag is v<versionName>)
#   versionCode MMmmpp<build:4 digits> e.g. 5.3.5 build 12 -> 503050012
# Always rises: later Krita versions and later builds both give larger codes.
studio_version() {
  local build="$1"
  krita_version_parts
  [ "$build" -lt 10000 ] || { echo "build number $build too large" >&2; return 1; }
  export STUDIO_BUILD="$build"
  export STUDIO_VERSION_NAME="${KRITA_V_MAJOR}.${KRITA_V_MINOR}.${KRITA_V_PATCH}.${build}"
  export STUDIO_VERSION_CODE=$(( KRITA_V_MAJOR*100000000 + KRITA_V_MINOR*1000000 + KRITA_V_PATCH*10000 + build ))
}

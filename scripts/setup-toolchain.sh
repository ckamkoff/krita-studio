#!/usr/bin/env bash
# Install the Android SDK packages and NDK Krita needs.
# Used by docker/Dockerfile and by the CI workflow, so both build the same way.
#
# Expects ANDROID_SDK_ROOT. If sdkmanager is not there yet (fresh container),
# installs the command-line tools first.
. "$(dirname "$0")/lib.sh"

: "${ANDROID_SDK_ROOT:?set ANDROID_SDK_ROOT}"
SDKMANAGER="$ANDROID_SDK_ROOT/cmdline-tools/latest/bin/sdkmanager"

if [ ! -x "$SDKMANAGER" ]; then
  # Google's command-line tools. Pick the newest Linux archive listed in the
  # SDK repository index unless CMDLINE_TOOLS_ZIP pins one.
  tmp="$(mktemp -d)"
  if [ -z "${CMDLINE_TOOLS_ZIP:-}" ]; then
    curl -fsSL -o "$tmp/repo.xml" https://dl.google.com/android/repository/repository2-3.xml
    CMDLINE_TOOLS_ZIP="$(grep -oE 'commandlinetools-linux-[0-9]+_latest\.zip' "$tmp/repo.xml" | sort -t- -k3 -n | tail -1)"
    [ -n "$CMDLINE_TOOLS_ZIP" ] || { echo "could not find cmdline-tools in SDK index" >&2; exit 1; }
  fi
  curl -fsSL -o "$tmp/tools.zip" "https://dl.google.com/android/repository/$CMDLINE_TOOLS_ZIP"
  mkdir -p "$ANDROID_SDK_ROOT/cmdline-tools"
  unzip -q "$tmp/tools.zip" -d "$tmp"
  mv "$tmp/cmdline-tools" "$ANDROID_SDK_ROOT/cmdline-tools/latest"
  rm -rf "$tmp"
fi

yes | "$SDKMANAGER" --licenses >/dev/null || true
"$SDKMANAGER" --install \
  "platform-tools" \
  "platforms;$STUDIO_PLATFORM" \
  "build-tools;$STUDIO_BUILD_TOOLS" \
  "ndk;$STUDIO_NDK_VERSION"

echo "SDK ready: $ANDROID_SDK_ROOT (ndk $STUDIO_NDK_VERSION, build-tools $STUDIO_BUILD_TOOLS)"

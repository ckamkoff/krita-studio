#!/usr/bin/env bash
# Build in the Docker container on your own Linux machine (x86_64).
# Output: _out/krita-studio-<version>-arm64-v8a-unsigned.apk
# Sign it yourself with scripts/sign-apk.sh if you want to install it.
#
# Usage: scripts/local-build.sh [build-number]   (default 0 = local test)
set -euo pipefail
cd "$(dirname "$0")/.."
docker build -t krita-studio-toolchain -f docker/Dockerfile .
docker run --rm -t \
  -v "$PWD:/work" \
  -e STUDIO_LOGCAT="${STUDIO_LOGCAT:-0}" \
  krita-studio-toolchain \
  bash -c "bash scripts/prepare-tree.sh && bash scripts/build-apk.sh ${1:-0}"

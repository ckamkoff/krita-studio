#!/usr/bin/env bash
# Start Android in a container (redroid) on an arm64 Linux machine and wait
# until it is ready. The app's own arm64 code runs natively, no translation.
# Source me: . tests/python/container.sh; start_container
# Android 14, because redroid's Android 16 image needs a graphics chip.
# REDROID_IMAGE may list several images; the first one that boots is used.
REDROID_IMAGE="${REDROID_IMAGE:-redroid/redroid:14.0.0_64only-latest}"
export ANDROID_SERIAL=localhost:5555

_reconnect() { adb connect "$ANDROID_SERIAL" >/dev/null 2>&1 || true; }

start_container() {
  sudo modprobe binder_linux
  local img i
  for img in $REDROID_IMAGE; do
    docker rm -f android >/dev/null 2>&1 || true
    # 2960x1848 in landscape at 320 dpi, like the Tab S11 Ultra.
    docker run -d --name android --privileged -p 5555:5555 "$img" \
      androidboot.redroid_width=2960 androidboot.redroid_height=1848 androidboot.redroid_dpi=320 \
      androidboot.redroid_gpu_mode=guest androidboot.use_memfd=1 >/dev/null || continue
    for i in $(seq 50); do
      _reconnect
      [ "$(timeout 10 adb shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ] && break 2
      sleep 3
    done
    echo "$img did not start:"; docker logs android 2>&1 | tail -5
    docker exec android logcat -d 2>/dev/null | grep -E " F " | head -20 || true
    adb disconnect >/dev/null 2>&1 || true
  done
  [ "$(timeout 10 adb shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ] || { echo "no Android container started" >&2; return 1; }
  adb root >/dev/null 2>&1 || true; sleep 3; _reconnect
  adb shell settings put global window_animation_scale 0
  adb shell settings put secure immersive_mode_confirmations confirmed
  echo "Android $(adb shell getprop ro.build.version.release) in $img, $(adb shell getprop ro.product.cpu.abilist), $(adb shell id -un)"
}

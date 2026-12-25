#!/usr/bin/env bash
# Start a headless Android 16 emulator (x86_64) and wait until it is ready.
# Source me: . tests/python/emulator.sh; start_emulator
SDK="${ANDROID_SDK_ROOT:?}"
export PATH="$SDK/platform-tools:$SDK/emulator:$PATH"
EMU_IMAGE="${EMU_IMAGE:-system-images;android-36;google_apis;x86_64}"

start_emulator() {
  # Hardware acceleration for the runner user.
  echo 'KERNEL=="kvm", GROUP="kvm", MODE="0666", OPTIONS+="static_node=kvm"' \
    | sudo tee /etc/udev/rules.d/99-kvm4all.rules >/dev/null
  sudo udevadm control --reload-rules; sudo udevadm trigger --name-match=kvm; sleep 1
  local sm="$SDK/cmdline-tools/latest/bin"
  yes | "$sm/sdkmanager" --licenses >/dev/null || true
  "$sm/sdkmanager" --install emulator platform-tools "$EMU_IMAGE" >/dev/null
  # 2960x1848 like the Tab S11 Ultra; 8 GB because Krita is not a small app.
  echo no | "$sm/avdmanager" create avd -f -n studio -k "$EMU_IMAGE" -d pixel_tablet >/dev/null
  local cfg="${ANDROID_AVD_HOME:-$HOME/.android/avd}/studio.avd/config.ini"
  [ -f "$cfg" ] || cfg="$(find "$HOME" -path '*studio.avd/config.ini' 2>/dev/null | head -1)"
  printf 'hw.lcd.width=2960\nhw.lcd.height=1848\nhw.lcd.density=320\nhw.ramSize=6144\ndisk.dataPartition.size=8G\n' >> "$cfg"
  emulator -avd studio -no-window -no-audio -no-boot-anim -no-snapshot -no-metrics \
    -gpu swiftshader_indirect -accel on -cores 4 >"${EMU_LOG:-/tmp/emulator.log}" 2>&1 &
  timeout 120 adb wait-for-device
  local i
  for i in $(seq 1 180); do
    [ "$(adb shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ] && break
    sleep 2
  done
  [ "$(adb shell getprop sys.boot_completed | tr -d '\r')" = 1 ] || { echo "emulator did not boot" >&2; return 1; }
  adb root >/dev/null; sleep 2; timeout 60 adb wait-for-device
  adb shell settings put global window_animation_scale 0
  adb shell input keyevent 82
  adb shell getprop ro.build.version.release
}

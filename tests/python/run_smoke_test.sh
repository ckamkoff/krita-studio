#!/usr/bin/env bash
# Install an APK on Android and run the plugin smoke tests inside Krita.
# Usage: tests/python/run_smoke_test.sh <apk (unsigned)> <out dir>
# On an arm64 machine Android runs in a container and the app natively; on
# x86_64 it runs in the emulator, which translates the app's arm64 code.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$HERE/../.."; APK="$1"; OUT="$2"; mkdir -p "$OUT"
. "$ROOT/studio.env"; PKG="$STUDIO_APPLICATION_ID"
arm=; [ "$(uname -m)" != aarch64 ] || arm=1
# Without the Android SDK (arm64 machines) use Ubuntu's zipalign and apksigner.
[ -n "$arm" ] || export PATH="$(ls -d "$ANDROID_SDK_ROOT"/build-tools/* | sort -V | tail -1):$PATH"
# A throwaway key, made here and deleted with the machine. Never the real one.
T="$(mktemp -d)"
keytool -genkeypair -keystore "$T/k" -storepass throwaway -alias t -keyalg RSA -keysize 2048 -validity 2 -dname CN=smoke-test 2>/dev/null
zipalign -f -p 4 "$APK" "$T/a.apk"
apksigner sign --ks "$T/k" --ks-pass pass:throwaway --ks-key-alias t "$T/a.apk"

if [ -n "$arm" ]; then . "$HERE/container.sh"; start_container
else . "$HERE/emulator.sh"; start_emulator; fi
adb logcat -G 16M; adb logcat -c; adb logcat -v time > "$OUT/logcat.txt" & LC=$!
snap() { adb exec-out screencap -p > "$OUT/$1.png" || true; }
trap 'snap last-screen; kill $LC 2>/dev/null || true' EXIT
adb install -g --no-streaming "$T/a.apk"
adb shell appops set --uid "$PKG" MANAGE_EXTERNAL_STORAGE allow || true
UI="$(adb shell cmd package resolve-activity --brief "$PKG" | tail -1 | tr -d '\r')"; echo "activity: $UI"
F="/data/data/$PKG/files"

# First start: Krita unpacks its files. That also creates the settings.
adb shell am start -W -n "$UI" || true
for i in $(seq 1 150); do
  adb shell "[ -f $F/share/krita/pykrita/libkritapykrita/__init__.py ] || [ -f $F/share/krita-python-libs/krita/__init__.py ]" && break; sleep 2
done
sleep "${FIRST_START_WAIT:-60}"; snap first-start
adb shell "ls $F $F/share | head -60; ls $F/settings 2>/dev/null; du -sh $F"
adb shell am force-stop "$PKG"; sleep 2

# Add the test plugin and switch every plugin on, in the unpacked copy only.
# The owner must be the app, or it cannot read them.
own="$(adb shell stat -c %u "$F" | tr -d '\r')"
adb shell "mkdir -p $F/krita/pykrita"
adb push "$HERE/studio_smoke" "$HERE/studio_smoke.desktop" "$F/share/krita/pykrita/" >/dev/null
RC="$F/settings/kritarc"
adb pull "$RC" "$T/kritarc" 2>/dev/null || : > "$T/kritarc"
mods="$(adb shell "cat $F/share/krita/pykrita/*.desktop" | tr -d '\r' | sed -n 's/^X-KDE-Library=//p' | sort -u)"
python3 - "$T/kritarc" $mods <<'P'
import sys
p, mods = sys.argv[1], sys.argv[2:]
lines = open(p).read().splitlines()
if "[python]" not in lines: lines += ["", "[python]"]
lines = [l for l in lines if not (l.startswith("enable_") and l.split("=")[0][7:] in mods)]
i = lines.index("[python]") + 1
lines[i:i] = ["enable_%s=true" % m for m in mods]
# No question about the interface size at every start; it would cover the tests.
lines = ["androidScalingAskOnStartup=false"] + [l for l in lines if not l.startswith("androidScalingAskOnStartup")]
open(p, "w").write("\n".join(lines) + "\n")
P
adb push "$T/kritarc" "$RC" >/dev/null
adb shell "chown -R $own:$own $F/share/krita/pykrita/studio_smoke* $F/krita $F/settings; restorecon -R $F" || true

adb logcat -c || true
adb shell am start -W -n "$UI"
end=$((SECONDS + ${SMOKE_MINUTES:-25} * 60)); state=running
while [ $SECONDS -lt $end ]; do
  sleep 10
  if grep -q 'SMOKE FINISHED' "$OUT/logcat.txt"; then state=finished; break; fi
  adb shell pidof "$PKG" >/dev/null || { state="app is gone (crash)"; break; }
done
echo "state: $state"; snap after-tests
R="$(adb shell "find $F /data/user/0/$PKG -name studio-smoke -type d 2>/dev/null | head -1" | tr -d '\r')"
[ -z "$R" ] || { adb shell "rm -rf $R/work"; adb pull "$R" "$OUT/" >/dev/null || true; }
if [ "$state" != finished ]; then
  grep -E 'FATAL|DEBUG  |Fatal|python\.std|krita\.scripting' "$OUT/logcat.txt" | tail -80
fi
python3 "$HERE/smoke_report.py" "$OUT/studio-smoke/results.json"

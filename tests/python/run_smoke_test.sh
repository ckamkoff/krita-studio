#!/usr/bin/env bash
# Install an APK on Android and run the plugin smoke tests inside Krita.
# Usage: tests/python/run_smoke_test.sh <apk (unsigned)> <out dir>
# Needs an arm64 Linux machine with adb, zipalign, apksigner and Java.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$HERE/../.."; APK="$1"; OUT="$2"; mkdir -p "$OUT"
. "$ROOT/studio.env"; PKG="$STUDIO_APPLICATION_ID"
# A throwaway key, made here and deleted with the machine. Never the real one.
T="$(mktemp -d)"
keytool -genkeypair -keystore "$T/k" -storepass throwaway -alias t -keyalg RSA -keysize 2048 -validity 2 -dname CN=smoke-test 2>/dev/null
zipalign -f -p 4 "$APK" "$T/a.apk"
apksigner sign --ks "$T/k" --ks-pass pass:throwaway --ks-key-alias t "$T/a.apk"

. "$HERE/container.sh"; start_container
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
sleep "${FIRST_START_WAIT:-40}"; snap first-start
# Answer Android's start-up dialogs (support Krita, interface size), then send
# Krita to the background, which makes it save its settings.
tap() {
  local b
  adb shell uiautomator dump /data/local/tmp/ui.xml >/dev/null 2>&1 || true
  b="$(adb shell cat /data/local/tmp/ui.xml 2>/dev/null | tr '>' '\n' | grep -iE "text=\"($1)\"" | sed -n 's/.*bounds="\[\([0-9]*\),\([0-9]*\)\]\[\([0-9]*\),\([0-9]*\)\]".*/\1 \2 \3 \4/p' | head -1)" || true
  [ -n "$b" ] || return 1
  set -- $b; echo "tap $((($1 + $3) / 2)) $((($2 + $4) / 2))"
  adb shell input tap $((($1 + $3) / 2)) $((($2 + $4) / 2)); sleep 3
}
tap close || true; tap ok || true; tap ok || true; snap first-start-ready
adb shell input keyevent HOME; sleep 5
adb shell "ls $F $F/share | head -60; ls $F/settings 2>/dev/null; du -sh $F"
adb shell am force-stop "$PKG"; sleep 2

# Add the test plugin and switch every plugin on, in the unpacked copy only.
# The owner must be the app, or it cannot read them.
own="$(adb shell stat -c %u "$F" | tr -d '\r')"
adb shell "mkdir -p $F/krita/pykrita"
adb push "$HERE/studio_smoke" "$HERE/studio_smoke.desktop" "$F/share/krita/pykrita/" >/dev/null
# KDE's Qt keeps the settings in the app's folder on shared storage.
X="/data/media/0/Android/data/$PKG/files"; RC="$X/settings/kritarc"
adb shell "ls -la $X/settings" || true
adb pull "$RC" "$T/kritarc" 2>/dev/null || : > "$T/kritarc"
mods="$(adb shell "cat $F/share/krita/pykrita/*.desktop" | tr -d '\r' | sed -n 's/^X-KDE-Library=//p' | sort -u)"
# These must be on in a fresh install (Krita's kritarc and hooks/21-plugin-pack.sh).
# Nothing is written for them, so their tests also prove that they are.
defaults="colorspace comics_project_management_tools documenttools exportlayers filtermanager
  lastdocumentsdocker mutator quick_settings_docker scripter tenbrushes tenscripts plugin_importer
  workflow_buttons batch_exporter $(python3 -c 'import json,sys; print(*[p["module"] for p in json.load(open(sys.argv[1]))["plugins"]])' "$ROOT/python/plugins.json")"
for m in $defaults; do mods="$(grep -vx "$m" <<<"$mods")"; done
echo "switched on by the test:" $mods
python3 - "$T/kritarc" $mods <<'P'
import sys
p, mods = sys.argv[1], sys.argv[2:]
lines = open(p).read().splitlines()
if "[python]" not in lines: lines += ["", "[python]"]
lines = [l for l in lines if not l.startswith("enable_")]
i = lines.index("[python]") + 1
lines[i:i] = ["enable_%s=true" % m for m in mods]
# No question about the interface size at every start; it would cover the tests.
lines = ["androidScalingAskOnStartup=false"] + [l for l in lines if not l.startswith("androidScalingAskOnStartup")]
open(p, "w").write("\n".join(lines) + "\n")
P
adb push "$T/kritarc" /data/local/tmp/kritarc >/dev/null
# cat keeps the file's owner and rights
adb shell "[ -f $RC ] && cat /data/local/tmp/kritarc > $RC"
adb shell "chown -R $own:$own $F/share/krita/pykrita/studio_smoke* $F/krita; restorecon -R $F" || true

adb shell am start -W -n "$UI"
end=$((SECONDS + ${SMOKE_MINUTES:-25} * 60)); state=running
while [ $SECONDS -lt $end ]; do
  sleep 3
  # The tests ask for help with what they cannot see or press themselves.
  if [ -z "${went:-}" ] && go="$(sed -n 's/.*SMOKE READY //p' "$OUT/logcat.txt" | tail -1 | tr -d '\r')" && [ -n "$go" ]; then
    went=1; sleep 5; tap close || true; tap ok || true; sleep 2; snap before-tests; adb shell "touch '$go'"
  fi
  b="$(grep -c 'SMOKE NATIVE BOX' "$OUT/logcat.txt" || true)"
  if [ "$b" != "${boxes:-0}" ]; then
    boxes="$b"; snap "message-box-$b"
    label="$(sed -n 's/.*SMOKE NATIVE BOX //p' "$OUT/logcat.txt" | tail -1 | tr -d '\r')"; echo "message box $b: $label"
    # a long message scrolls, with its buttons at the end
    tap "$label" || { adb shell input swipe 1480 1500 1480 300 300; sleep 1; snap "message-box-$b-scrolled"; tap "$label"; } || echo "no such button"
  fi
  k="$(grep -c 'SMOKE STUCK' "$OUT/logcat.txt" || true)"; [ "$k" = "${stuck:-0}" ] || { stuck="$k"; snap "stuck-$k"; }
  if grep -q 'SMOKE FINISHED' "$OUT/logcat.txt"; then state=finished; break; fi
  # The tests begin about 10 s after Krita is up; each prints its result.
  if [ $((SECONDS - ${quiet:=$SECONDS})) -gt 240 ]; then state="no progress for 4 minutes"; break; fi
  n="$(grep -c 'SMOKE' "$OUT/logcat.txt" || true)"; [ "$n" = "${seen:-0}" ] || { seen="$n"; quiet=$SECONDS; }
  adb shell pidof "$PKG" >/dev/null || { state="app is gone (crash)"; break; }
done
echo "state: $state"; snap after-tests
R="$(adb shell "find $F $X -name studio-smoke -type d 2>/dev/null | head -1" | tr -d '\r')"
[ -z "$R" ] || { adb shell "rm -rf $R/work"; adb pull "$R" "$OUT/" >/dev/null || true; }
if [ "$state" != finished ]; then
  echo "== settings now"; adb shell "cat $RC" | grep -A60 '^\[python\]' | head -70 || true
  echo "== crash or Python output"
  grep -E 'FATAL|DEBUG  |Fatal|python\.std|krita\.scripting' "$OUT/logcat.txt" | tail -200 || true
  echo "== everything Krita wrote"
  pids="$(sed -nE 's/.*Start proc ([0-9]+):krita\.studio.*/\1/p' "$OUT/logcat.txt" | sort -u | paste -sd'|' -)"
  grep -E "\( *(${pids:-0})\):" "$OUT/logcat.txt" | grep -vE 'Unpack|Copying|SwiftShader|Compat|NOT COOL|db.migration|vulkan|System.err' | cut -c1-300 | tail -250 || true
fi
python3 "$HERE/smoke_report.py" "$OUT/studio-smoke/results.json"

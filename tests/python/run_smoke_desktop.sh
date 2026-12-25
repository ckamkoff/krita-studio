#!/usr/bin/env bash
# Run the plugin smoke tests in a desktop Krita, to debug the tests themselves
# without an emulator. The tablet result is what counts: run_smoke_test.sh.
#
# Usage: tests/python/run_smoke_desktop.sh <krita source tree> <plugin pack dir> <out dir>
#   STUDIO_TOUCH_PLUGINS=1: also try the tablet's finger-sized controls (needs the
#   two lines at the end of krita/__init__.py that load studio_android)
#   plugin pack dir: a folder with pykrita/ and actions/ from hooks/21-plugin-pack.sh
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; SRC="$1"; PACK="$2"; OUT="$3"
H="$(mktemp -d)"; D="$H/.local/share/krita"; mkdir -p "$D/pykrita" "$D/actions" "$H/.config" "$OUT"
for p in "$SRC"/plugins/python/*/; do
  n="$(basename "$p")"; [ -f "$p/kritapykrita_$n.desktop" ] || continue
  cp -r "$p" "$D/pykrita/$n"; cp "$p/kritapykrita_$n.desktop" "$D/pykrita/"
  cp "$p"/*.action "$D/actions/" 2>/dev/null || true
done
cp -r "$SRC"/plugins/python/libkritapykrita "$D/pykrita/" 2>/dev/null || true
cp -r "$PACK"/pykrita/. "$D/pykrita/"; cp -r "$PACK"/actions/. "$D/actions/"
cp -r "$HERE/studio_smoke" "$HERE/studio_smoke.desktop" "$D/pykrita/"
{ echo "[python]"; for f in "$D"/pykrita/*.desktop; do
    m="$(sed -n 's/^X-KDE-Library=//p' "$f")"; case "$m" in highpass|selectionsbagdocker|scriptdocker) continue;; esac
    echo "enable_$m=true"; done; } > "$H/.config/kritarc"
export HOME="$H" XDG_CONFIG_HOME="$H/.config" XDG_DATA_HOME="$H/.local/share" XDG_RUNTIME_DIR="$H" LANG=C.UTF-8 \
  STUDIO_SMOKE_OUT="$OUT" STUDIO_SMOKE_QUIT=1 STUDIO_SMOKE_DELAY=3000 STUDIO_SMOKE_TIMEOUT="${STUDIO_SMOKE_TIMEOUT:-10}" PYTHONUNBUFFERED=1
timeout "${TIMEOUT:-170}" xvfb-run -a -s "-screen 0 1480x924x24" bash -c 'openbox & exec krita --nosplash' > "$OUT.log" 2>&1 || true
grep '^SMOKE' "$OUT.log" || tail -30 "$OUT.log"

#!/usr/bin/env bash
# Hook 21: bundle the plugin pack (python/plugins.json) and switch it on.
#
# Usage: hooks/21-plugin-pack.sh <krita-source-dir>
set -euo pipefail
KRITA_SRC="${1:?krita source dir}"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
python3 "$HERE/python/fetch_plugins.py" "$KRITA_SRC"

CM="$KRITA_SRC/plugins/python/CMakeLists.txt"
RC="$KRITA_SRC/krita/data/kritarc"
if ! grep -q 'Krita Studio plugin pack' "$CM"; then
  cat >> "$CM" <<'C'

# Krita Studio plugin pack (hooks/21-plugin-pack.sh)
install(DIRECTORY studio/pykrita/ DESTINATION ${KDE_INSTALL_DATADIR}/krita/pykrita)
install(DIRECTORY studio/actions/ DESTINATION ${KDE_INSTALL_DATADIR}/krita/actions)
install(DIRECTORY studio/licenses/ DESTINATION ${KDE_INSTALL_DATADIR}/krita-python/licenses)
C
fi

# kritarc's [python] group is Krita's list of plugins that start switched on.
grep -q '^\[python\]$' "$RC" || { echo "hook 21: no [python] group in kritarc" >&2; exit 1; }
for d in "$KRITA_SRC"/plugins/python/studio/pykrita/*.desktop; do
  m="$(basename "$d" .desktop)"
  grep -q "^enable_$m=" "$RC" || sed -i "/^\[python\]$/a enable_$m=true" "$RC"
done
# Ships with Krita but starts switched off there; the design's pack wants it.
grep -q "^enable_batch_exporter=" "$RC" || sed -i "/^\[python\]$/a enable_batch_exporter=true" "$RC"
echo "hook 21: applied"

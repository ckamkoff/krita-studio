#!/usr/bin/env bash
# Align (if needed) and sign the APK with the Krita Studio key.
#
# Usage: scripts/sign-apk.sh <unsigned.apk> <signed.apk>
# Env:   STUDIO_KEYSTORE        path to the keystore (.p12 or .jks)
#        STUDIO_KEYSTORE_PASSWORD
#        STUDIO_KEY_ALIAS
#        STUDIO_KEY_PASSWORD    (optional; defaults to the keystore password,
#                                which is how PKCS12 keystores work)
#        STUDIO_CERT_SHA256     (optional; if set, the signed APK's certificate
#                                digest must equal it. Guards against ever
#                                shipping with a different key.)
. "$(dirname "$0")/lib.sh"
IN="${1:?unsigned apk}"; OUT="${2:?signed apk}"
: "${STUDIO_KEYSTORE:?}" "${STUDIO_KEYSTORE_PASSWORD:?}" "${STUDIO_KEY_ALIAS:?}"
BT="$ANDROID_SDK_ROOT/build-tools/$STUDIO_BUILD_TOOLS"

ALIGNED="$(mktemp --suffix=.apk)"
if "$BT/zipalign" -c -p 4 "$IN" >/dev/null 2>&1; then
  cp "$IN" "$ALIGNED"
else
  "$BT/zipalign" -f -p 4 "$IN" "$ALIGNED"
fi

# Passwords go through env: references, never the command line.
export STUDIO_KEY_PASSWORD="${STUDIO_KEY_PASSWORD:-$STUDIO_KEYSTORE_PASSWORD}"
"$BT/apksigner" sign \
  --ks "$STUDIO_KEYSTORE" --ks-key-alias "$STUDIO_KEY_ALIAS" \
  --ks-pass env:STUDIO_KEYSTORE_PASSWORD --key-pass env:STUDIO_KEY_PASSWORD \
  --out "$OUT" "$ALIGNED"
rm -f "$ALIGNED" "$OUT.idsig"

"$BT/apksigner" verify --verbose --print-certs "$OUT" | tee "$OUT.verify.txt" | grep -E "Verified using|Signer #1 certificate (DN|SHA-256)"
if [ -n "${STUDIO_CERT_SHA256:-}" ]; then
  want="$(echo "$STUDIO_CERT_SHA256" | tr -d ': ' | tr 'A-F' 'a-f')"
  got="$(grep -m1 'Signer #1 certificate SHA-256 digest' "$OUT.verify.txt" | awk '{print $NF}')"
  [ "$got" = "$want" ] || { echo "::error::signing certificate $got is not the expected $want" >&2; exit 1; }
  echo "== certificate matches STUDIO_CERT_SHA256"
fi
rm -f "$OUT.verify.txt"
echo "== signed: $OUT"

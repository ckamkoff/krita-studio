#!/usr/bin/env bash
# Usage: tests/python/run_layer_test.sh <install-prefix> <python-layer-out-dir>
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; PREFIX="$1"; OUT="$2"
. "$HERE/emulator.sh"; start_emulator
S="$(mktemp -d)/py"; mkdir -p "$S/lib"
cp -a "$OUT/apk/share/krita-python" "$S/home"
cp -L "$OUT"/apk/lib/*.so "$S/lib/"
cp -L "$PREFIX"/lib/libQt5*_arm64-v8a.so "$S/lib/"
for l in libc++_shared.so libssl.so libcrypto.so; do [ ! -f "$PREFIX/lib/$l" ] || cp -L "$PREFIX/lib/$l" "$S/lib/"; done
[ -f "$S/lib/libc++_shared.so" ] || cp "$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so" "$S/lib/"
# Whatever else the Qt libraries need from KDE's package.
for _ in 1 2 3; do
  for need in $("$ANDROID_NDK_ROOT"/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-readelf -d "$S"/lib/*.so | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | sort -u); do
    [ -f "$S/lib/$need" ] || [ ! -f "$PREFIX/lib/$need" ] || cp -L "$PREFIX/lib/$need" "$S/lib/"
  done
done
cp -L "$OUT"/target/bin/python3.13 "$S/"; cp "$HERE/layer_test.py" "$S/"
adb push "$S" /data/local/tmp/ >/dev/null
adb shell getprop ro.product.cpu.abilist
# arm64 program on an x86_64 image: normally started through binfmt_misc; if
# that is not set up for the shell, call the translator directly.
adb shell 'cd /data/local/tmp/py && chmod 755 python3.13
  export LD_LIBRARY_PATH=$PWD/lib PYTHONHOME=$PWD/home TMPDIR=/data/local/tmp HOME=/data/local/tmp
  run=; ./python3.13 -c "print(1)" >/dev/null 2>&1 || run=$(ls /system/bin/*program_runner*arm64* 2>/dev/null | head -1)
  echo "runner: ${run:-binfmt_misc}"; $run ./python3.13 layer_test.py' 2>&1 | tee /tmp/layer.txt
grep -q 'LAYER_TEST PASSED' /tmp/layer.txt

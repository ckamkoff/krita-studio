#!/usr/bin/env bash
# Try the bare Python layer on Android, without Krita.
# On the build machine:  run_layer_test.sh pack <install-prefix> <python-layer-out-dir> <file.tar.gz>
# On an arm64 machine:   run_layer_test.sh run <file.tar.gz>
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
if [ "$1" = run ]; then
  . "$HERE/container.sh"; start_container
  adb push "$2" /data/local/tmp/py.tar.gz >/dev/null
  adb shell 'cd /data/local/tmp && tar -xzf py.tar.gz && cd py && chmod 755 python3.13
    LD_LIBRARY_PATH=$PWD/lib PYTHONHOME=$PWD/home TMPDIR=/data/local/tmp HOME=/data/local/tmp ./python3.13 layer_test.py' 2>&1 | tee /tmp/layer.txt
  grep -q 'LAYER_TEST PASSED' /tmp/layer.txt
  exit
fi
PREFIX="$2"; OUT="$3"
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
tar -czf "$4" -C "${S%/py}" py

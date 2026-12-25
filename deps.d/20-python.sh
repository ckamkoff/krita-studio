#!/usr/bin/env bash
# Python for Android: CPython, PyQt5.sip and PyQt5, built against the Qt that
# KDE prebuilds for Krita. Runs after KDE's dependencies are unpacked and
# before Krita is configured (scripts/build-apk.sh).
#
# Usage: deps.d/20-python.sh <install-prefix>
#
# What Krita gets:
#   <prefix>/lib/lib{python3.13,crypto_python,ssl_python,sqlite3_python}.so
#       packed into the APK as native libraries
#   <prefix>/share/krita-python/lib/...
#       packed as assets; Krita copies them to its private files on first start
#   $STUDIO_SRC/.studio-python -> host Python, SIP, headers and .sip files that
#       Krita's CMake uses (studio-src/cmake/studio/StudioPythonAndroid.cmake)
. "$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/scripts/lib.sh"
PREFIX="$(realpath "${1:?install prefix}")"
load_kv "$REPO_ROOT/python/versions.env"
: "${ANDROID_SDK_ROOT:?}" "${ANDROID_NDK_ROOT:?}"
export ANDROID_HOME="$ANDROID_SDK_ROOT"
JOBS="$(nproc)"

case "$STUDIO_ABI" in
  arm64-v8a) HOST=aarch64-linux-android ;;
  x86_64)    HOST=x86_64-linux-android ;;
  *) echo "::error::no Python build for ABI $STUDIO_ABI" >&2; exit 1 ;;
esac

# The finished layer is kept next to KDE's downloads, keyed by everything that
# goes into it, so later builds skip straight to the install step.
KEY="$(cat "$REPO_ROOT"/python/versions.env "$REPO_ROOT"/python/requirements-*.txt \
           "$REPO_ROOT"/python/build_pyqt5.py "${BASH_SOURCE[0]}" "$PREFIX/lib/libQt5Core_$STUDIO_ABI.so" \
       | sha256sum | cut -c1-16)"
CACHE_DIR="${STUDIO_PY_CACHE:-$KDECI_CACHE_PATH/studio-python}"
WORK="${STUDIO_PY_WORK:-$KDECI_WORKDIR_PATH/studio-python-$STUDIO_ABI}"
TARBALL="$CACHE_DIR/python-$STUDIO_ABI-$KEY.tar.gz"
OUT="$WORK/out"        # host/ tools, target/ headers + libs + .sip, apk/ files
mkdir -p "$CACHE_DIR" "$WORK"

fetch() { # url sha256 file
  [ -f "$3" ] || curl -fsSL --retry 5 -o "$3" "$1"
  echo "$2  $3" | sha256sum -c -
}

build_cpython() {
  local src="$WORK/cpython"
  rm -rf "$src"
  git -c advice.detachedHead=false clone -q --depth 1 -b "$CPYTHON_TAG" https://github.com/python/cpython "$src"
  [ "$(git -C "$src" rev-parse HEAD)" = "$CPYTHON_COMMIT" ] \
    || { echo "::error::CPython tag $CPYTHON_TAG is not $CPYTHON_COMMIT" >&2; exit 1; }
  export ANDROID_API_LEVEL="$PY_API_LEVEL"
  # The host environment must not leak KDE's flags into CPython's configure.
  local clean=(env -u CMAKE_TOOLCHAIN_FILE -u CFLAGS -u CXXFLAGS -u LDFLAGS)
  # The build machine's Python 3.13, in the place android.py looks for it. It
  # then runs android.py, which needs a newer Python than Ubuntu 22.04 has.
  mkdir -p "$src/cross-build/build"
  (cd "$src/cross-build/build" \
    && "${clean[@]}" ../../configure --prefix="$OUT/host" \
    && "${clean[@]}" make -j"$JOBS" \
    && "${clean[@]}" make install) >"$WORK/python-host.log" 2>&1 \
    || { tail -50 "$WORK/python-host.log" >&2; exit 1; }
  local hostpy="$OUT/host/bin/python$PY_SHORT"
  (cd "$src" && "${clean[@]}" "$hostpy" Android/android.py configure-host "$HOST" \
    && "${clean[@]}" "$hostpy" Android/android.py make-host "$HOST") >"$WORK/python-android.log" 2>&1 \
    || { tail -80 "$WORK/python-android.log" >&2; exit 1; }
  grep -A12 'necessary bits to build\|Failed to build' "$WORK/python-android.log" || true
  rm -rf "$OUT/target"; mkdir -p "$OUT/target"
  cp -a "$src/cross-build/$HOST/prefix/." "$OUT/target/"
}

build_pyqt() {
  local hostpy="$OUT/host/bin/python$PY_SHORT"
  local hostsite="$OUT/host/lib/python$PY_SHORT/site-packages"
  local site="$OUT/target/lib/python$PY_SHORT/site-packages"
  local inc="$OUT/target/include/python$PY_SHORT"
  local tc="$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin"
  local flags=(-D__BIONIC_NO_PAGE_SIZE_MACRO -fPIC -O2)
  local ldflags=(-Wl,--no-undefined -Wl,-z,max-page-size=16384 -Wl,--build-id=sha1
                 "-L$OUT/target/lib" "-lpython$PY_SHORT" -lm)
  mkdir -p "$site"

  python3 -m pip install -q --no-deps --require-hashes --only-binary :all: \
    --python-version "$PY_SHORT" --upgrade --target "$hostsite" \
    -r "$REPO_ROOT/python/requirements-host.txt"
  "$hostpy" -c 'import sipbuild, pyqtbuild, sys; print("host tools:", sys.version, sipbuild.version.SIP_VERSION_STR)'

  # PyQt5.sip: plain C, compiled directly.
  fetch https://files.pythonhosted.org/packages/01/79/086b50414bafa71df494398ad277d72e58229a3d1c1b1c766d12b14c2e6d/pyqt5_sip-12.17.0.tar.gz \
    682dadcdbd2239af9fdc0c0628e2776b820e128bec88b49b8d692fe682f90b4f "$WORK/pyqt5_sip.tar.gz"
  rm -rf "$WORK/pyqt5_sip"; mkdir -p "$WORK/pyqt5_sip" "$site/PyQt5"
  tar xf "$WORK/pyqt5_sip.tar.gz" -C "$WORK/pyqt5_sip" --strip-components=1
  "$tc/$HOST$PY_API_LEVEL-clang" "${flags[@]}" -shared -I"$inc" -I"$WORK/pyqt5_sip" \
    "$WORK"/pyqt5_sip/*.c "${ldflags[@]}" -o "$site/PyQt5/sip.so"

  # PyQt5 against KDE's Qt. qmake carries KDE's own build paths; a qt.conf next
  # to the program points it at where the package was unpacked here. (-qtconf
  # would do the same, but not together with -query, which sip-build needs.)
  fetch https://files.pythonhosted.org/packages/0e/07/c9ed0bd428df6f87183fca565a79fee19fa7c88c7f00a7f011ab4379e77a/PyQt5-5.15.11.tar.gz \
    fda45743ebb4a27b4b1a51c6d8ef455c4c1b5d610c90d2934c7802b5c1557c52 "$WORK/pyqt5.tar.gz"
  rm -rf "$WORK/pyqt5"; mkdir -p "$WORK/pyqt5"
  tar xf "$WORK/pyqt5.tar.gz" -C "$WORK/pyqt5" --strip-components=1
  mkdir -p "$WORK/qmake"; cp -L "$PREFIX/bin/qmake" "$WORK/qmake/qmake"
  printf '[Paths]\nPrefix=%s\nHostPrefix=%s\n' "$PREFIX" "$PREFIX" > "$WORK/qmake/qt.conf"
  "$WORK/qmake/qmake" -query
  cat >> "$WORK/pyqt5/pyproject.toml" <<T

[tool.sip.project]
py-include-dir = "$inc"
T
  export ANDROID_NDK_HOST=linux-x86_64 ANDROID_NDK_PLATFORM="android-$PY_API_LEVEL"
  local mods=(QtCore QtGui QtWidgets QtNetwork QtXml QtSvg QtSql QtTest QtOpenGL
              QtPrintSupport QtQml QtQuick QtQuickWidgets Qt)
  # Only modules KDE's Qt really has.
  local enable=() m
  for m in "${mods[@]}"; do
    if [ "$m" = Qt ] || [ -f "$PREFIX/lib/libQt5${m#Qt}_$STUDIO_ABI.so" ]; then
      enable+=(--enable "$m")
    else
      echo "PyQt5: skipping $m (KDE's Qt has no ${m#Qt} library)"
    fi
  done
  (cd "$WORK/pyqt5" && "$hostpy" "$REPO_ROOT/python/build_pyqt5.py" \
      "$tc/$HOST$PY_API_LEVEL-clang++" "$PREFIX/include" -- \
      --confirm-license --no-designer-plugin --no-qml-plugin --no-dbus-python --no-tools \
      --no-make --qmake "$WORK/qmake/qmake" --android-abi "$STUDIO_ABI" \
      --target-dir "$site" "${enable[@]}" \
      --qmake-setting "INCLUDEPATH += $inc" \
      --qmake-setting "DEFINES += __BIONIC_NO_PAGE_SIZE_MACRO" \
      --qmake-setting "LIBS += ${ldflags[*]}")
  make -k -C "$WORK/pyqt5/build" -j"$JOBS" >"$WORK/pyqt-make.log" 2>&1 \
    || { grep -E ' error: |undefined symbol' "$WORK/pyqt-make.log" | sort -u | head -60 >&2; tail -60 "$WORK/pyqt-make.log" >&2; exit 1; }
  make -C "$WORK/pyqt5/build" install >"$WORK/pyqt-install.log" 2>&1 \
    || { tail -60 "$WORK/pyqt-install.log" >&2; exit 1; }
  ls -la "$site/PyQt5"
  for m in "${enable[@]}"; do
    [ "$m" = --enable ] || compgen -G "$site/PyQt5/$m*.so" >/dev/null \
      || { echo "::error::PyQt5 module $m was not built" >&2; exit 1; }
  done
}

# The part that goes into the APK.
stage_apk() {
  local strip="$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip"
  local src="$OUT/target/lib/python$PY_SHORT" apk="$OUT/apk"
  local home="$apk/share/krita-python/lib" l
  rm -rf "$apk"; mkdir -p "$apk/lib" "$home/python$PY_SHORT"
  for l in "libpython$PY_SHORT" libcrypto_python libssl_python libsqlite3_python; do
    cp -L "$OUT/target/lib/$l.so" "$apk/lib/"
  done
  # Standard library as one precompiled zip: copying one file at first start
  # is much faster than thousands. Without tests, IDLE, Tk and pip.
  local std="$WORK/stdlib"; rm -rf "$std"; mkdir -p "$std"
  (cd "$src" && tar cf - --exclude=site-packages --exclude=lib-dynload --exclude=test \
     --exclude=tests --exclude=idlelib --exclude=tkinter --exclude=turtledemo --exclude=ensurepip \
     --exclude='config-*' --exclude=__pycache__ .) | tar xf - -C "$std"
  "$OUT/host/bin/python$PY_SHORT" - "$std" "$home/python${PY_SHORT/./}.zip" <<'P'
import compileall, os, py_compile, sys, zipfile
src, dst = sys.argv[1:]
# Compiled files next to the sources (where zipimport looks), never re-checked
# against timestamps. Sources stay in for readable tracebacks.
if not compileall.compile_dir(src, quiet=1, legacy=True, stripdir=src, workers=0,
                              invalidation_mode=py_compile.PycInvalidationMode.UNCHECKED_HASH):
    sys.exit("compiling the standard library failed")
# Stored, not deflated: Python reads its first modules from here before the
# zlib module can be loaded. The APK compresses it anyway.
with zipfile.ZipFile(dst, "w", zipfile.ZIP_STORED) as z:
    for root, dirs, files in os.walk(src):
        dirs.sort()
        for f in sorted(files):
            p = os.path.join(root, f)
            z.write(p, os.path.relpath(p, src))
P
  cp -a "$src/lib-dynload" "$home/python$PY_SHORT/"
  rm -f "$home/python$PY_SHORT"/lib-dynload/{_test*,_ctypes_test*,_xxtestfuzz*,xxlimited*,xxsubtype*}
  cp -a "$src/site-packages" "$home/python$PY_SHORT/"
  rm -rf "$home/python$PY_SHORT/site-packages/PyQt5/bindings" "$home/python$PY_SHORT/site-packages/README.txt"
  find "$home" -name '*.pyi' -delete
  find "$home" -name __pycache__ -prune -exec rm -rf {} +
  # CA certificates: Android's own store is not in a form OpenSSL 3 can read.
  python3 -m pip download -q --no-deps --require-hashes --only-binary :all: \
    -r "$REPO_ROOT/python/requirements-target.txt" -d "$WORK/wheels"
  for l in "$WORK"/wheels/*.whl; do unzip -qo "$l" -d "$home/python$PY_SHORT/site-packages"; done
  mkdir -p "$apk/share/krita-python/licenses"
  cp "$WORK/cpython/LICENSE" "$apk/share/krita-python/licenses/Python.txt"
  cp "$WORK/pyqt5/LICENSE" "$apk/share/krita-python/licenses/PyQt5.txt"
  cp "$WORK/pyqt5_sip/LICENSE" "$apk/share/krita-python/licenses/PyQt5-sip.txt"
  find "$apk" -name '*.so' -exec "$strip" --strip-unneeded {} +
}

if [ -f "$TARBALL" ]; then
  echo "== Python layer from cache: $(basename "$TARBALL")"
  rm -rf "$OUT"; mkdir -p "$OUT"; tar xzf "$TARBALL" -C "$OUT"
else
  echo "== building the Python layer for $STUDIO_ABI (key $KEY)"
  build_cpython
  build_pyqt
  stage_apk
  rm -f "$CACHE_DIR/python-$STUDIO_ABI-"*.tar.gz
  tar czf "$TARBALL" -C "$OUT" host target apk
fi

echo "== Python layer sizes"; du -sh "$OUT"/apk/lib "$OUT"/apk/share/krita-python/lib/* 
cp -a "$OUT/apk/." "$PREFIX/"
[ ! -d "$STUDIO_SRC" ] || ln -sfn "$OUT" "$STUDIO_SRC/.studio-python"

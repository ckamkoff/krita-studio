"""Precompile Python's standard library and pack it as one zip.

Usage: pack_stdlib.py <folder> <zip>
Run it with the host build of the same Python version.
"""
import compileall
import os
import py_compile
import sys
import zipfile


def main(src, dst):
    # Compiled files next to the sources (where zipimport looks), never
    # re-checked against timestamps. Sources stay in for readable tracebacks.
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


if __name__ == "__main__":
    main(*sys.argv[1:])

"""Runs on Android with the bare Python layer (no Krita): do the interpreter,
its standard library and every PyQt5 module load and work?"""
import importlib, os, sys

print("python", sys.version, sys.platform)
bad = []
for name in ("bz2 ctypes hashlib json lzma math sqlite3 ssl zlib zipfile "
             "configparser xml.etree.ElementTree urllib.request tempfile "
             "threading asyncio decimal uuid certifi").split():
    try:
        importlib.import_module(name)
    except Exception as e:
        bad.append((name, repr(e)))
import PyQt5
here = os.path.dirname(PyQt5.__file__)
mods = sorted({f.split(".")[0] for f in os.listdir(here) if f.endswith(".so")})
for m in mods:
    try:
        importlib.import_module("PyQt5." + m)
        print("ok  PyQt5." + m)
    except Exception as e:
        bad.append((m, repr(e)))
from PyQt5 import QtCore, uic

got = []
class O(QtCore.QObject):
    s = QtCore.pyqtSignal(int)
o = O(); o.s.connect(got.append); o.s.emit(42)
assert got == [42], "signals"
assert QtCore.QJsonDocument.fromJson(b'{"a": 1}').object()["a"].toInt() == 1
import sqlite3, ssl, hashlib
assert sqlite3.connect(":memory:").execute("select 6*7").fetchone() == (42,)
import certifi
assert ssl.create_default_context(cafile=certifi.where()).cert_store_stats()["x509_ca"] > 50
print("Qt", QtCore.QT_VERSION_STR, "PyQt", QtCore.PYQT_VERSION_STR)
for b in bad:
    print("FAIL", *b)
print("LAYER_TEST", "FAILED" if bad else "PASSED")
sys.exit(bool(bad))

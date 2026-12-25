"""Run: python3 tests/python/test_android_files.py"""
import sys
from pathlib import Path
from unittest import mock
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "studio-src/plugins/extensions/pykrita/plugin/krita"))
import studio_android_files as f

EXT = "content://com.android.externalstorage.documents/"
DL = "content://com.android.providers.downloads.documents/"
CASES = {
    EXT + "document/primary%3APictures%2Fa%20b.png": "/storage/emulated/0/Pictures/a b.png",
    EXT + "tree/primary%3AKrita%20Studio%2Freferences": "/storage/emulated/0/Krita Studio/references",
    EXT + "tree/primary%3AArt/document/primary%3AArt%2Fx.kra": "/storage/emulated/0/Art/x.kra",
    EXT + "tree/primary%3A": "/storage/emulated/0",
    EXT + "tree/1A2B-3C4D%3Arefs": "/storage/1A2B-3C4D/refs",
    DL + "document/raw%3A%2Fstorage%2Femulated%2F0%2FDownload%2Fp.zip": "/storage/emulated/0/Download/p.zip",
    DL + "document/msf%3A123": None,
    EXT + "document/primary%3A..%2F..%2Fdata": None,
    EXT + "document/home%3Ax.png": None,
    "content://com.google.android.apps.docs.storage/document/primary%3Ax": None,
    EXT + "tree/": None,
}
for url, want in CASES.items():
    got = f.path_from_content_url(url)
    assert got == want, (url, got, want)
assert f.real_path("/sdcard/x") == "/sdcard/x" and f.real_path("") == ""
folder = EXT + "tree/primary%3AArt"
with mock.patch("os.access", return_value=False):
    assert f.real_path(folder) == folder


class A:
    getExistingDirectory = staticmethod(lambda *a, **k: folder)


class B(A):
    getOpenFileName = getSaveFileName = staticmethod(lambda *a, **k: (folder, "x"))
    getOpenFileNames = staticmethod(lambda *a, **k: ([folder], "x"))

    def selectedFiles(self):
        return [folder]


with mock.patch("os.access", return_value=True):
    f.install(A, B)
    p = "/storage/emulated/0/Art"
    assert A.getExistingDirectory(None, "t", "~") == p == B.getExistingDirectory()
    assert B.getOpenFileName() == (p, "x") and B.getOpenFileNames() == ([p], "x") and B().selectedFiles() == [p]
print("ok:", len(CASES), "addresses")

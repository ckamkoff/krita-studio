"""Run: QT_QPA_PLATFORM=offscreen python3 tests/python/test_android_dialogs.py"""
import sys
from pathlib import Path
from PyQt5.QtCore import QTimer
from PyQt5.QtWidgets import QApplication, QMessageBox
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "studio-src/plugins/extensions/pykrita/plugin/krita"))
import studio_android_dialogs as d

app = QApplication([])
d.install(QMessageBox)
Ok, No, Yes = QMessageBox.Ok, QMessageBox.No, QMessageBox.Yes


def run(box, press):
    seen = []

    def look():
        seen.append(int(box.standardButtons()))
        box.button(press).click()
    QTimer.singleShot(50, look)
    return seen, box.exec_()


assert run(QMessageBox(), Ok) == ([int(Ok)], int(Ok))
b = QMessageBox(); b.setStandardButtons(Yes | No)
assert run(b, No) == ([int(Yes | No)], int(No)), "a plugin's own buttons stay"
b = QMessageBox(); own = b.addButton("Go", QMessageBox.AcceptRole)
QTimer.singleShot(50, own.click); b.exec()
assert b.clickedButton() is own and len(b.buttons()) == 1
b = QMessageBox(); b.show(); assert b.standardButtons() == Ok
print("ok")

# SPDX-FileCopyrightText: 2026 Krita Studio
# SPDX-License-Identifier: GPL-3.0-or-later
"""Make the windows of Python plugins usable with a finger.

Plugins are drawn for a mouse: buttons of 20 to 28 pixels, and now and then a
window wider than the tablet. When a plugin's docker is created or its dialog
opens, this gives the controls a finger-sized minimum and puts a dialog that
does not fit the screen into a scrolling area.

It only touches Qt's own plain controls. Controls a plugin draws itself, and
rows a plugin folds away or keeps deliberately thin, stay as they are.
"""
from PyQt5.QtCore import QSize, Qt, QTimer
from PyQt5.QtWidgets import (QAbstractButton, QAbstractSpinBox, QApplication,
                             QCheckBox, QComboBox, QDialogButtonBox, QFrame,
                             QLineEdit, QPushButton, QRadioButton, QScrollArea,
                             QToolButton, QVBoxLayout, QWidget)

FINGER = 36          # about 7.5 mm on the Tab S11 Ultra
_HEIGHT_ONLY = (QCheckBox, QRadioButton, QComboBox, QLineEdit, QAbstractSpinBox)
_LIMIT = 16777215    # Qt's "no maximum"


def _room(widget, root):
    """How high a control may get before a parent with a fixed height cuts it off."""
    room = _LIMIT
    parent = widget.parentWidget()
    while parent is not None:
        room = min(room, parent.maximumHeight())
        if parent is root:
            break
        parent = parent.parentWidget()
    return room


def _plain(widget):
    """One of Qt's own controls, not a subclass that paints or sizes itself."""
    return type(widget).__module__.startswith("PyQt5") and not widget.objectName().startswith("qt_")


def adapt(root):
    """Finger-sized minimums for the plain controls below root."""
    for w in root.findChildren(QWidget):
        button = isinstance(w, QAbstractButton) and not isinstance(w, (QCheckBox, QRadioButton))
        if not (button or isinstance(w, _HEIGHT_ONLY)) or not _plain(w):
            continue
        # the text field inside a combo box or a number field
        if isinstance(w.parentWidget(), (QComboBox, QAbstractSpinBox)):
            continue
        if _room(w, root) < FINGER or not _enlarge(w, "Height"):
            continue
        if button and len(w.text()) <= 2:      # icons, "+" and "-"
            _enlarge(w, "Width")


def _enlarge(w, side):
    low, high = getattr(w, "minimum" + side)(), getattr(w, "maximum" + side)()
    if high == 0:
        return False                       # folded away on purpose
    if high < FINGER:
        getattr(w, "setMaximum" + side)(FINGER)
    if low < FINGER:
        getattr(w, "setMinimum" + side)(FINGER)
    return True


def fit(dialog):
    """Scroll inside a dialog that is larger than the screen."""
    screen = dialog.screen() if hasattr(dialog, "screen") else QApplication.primaryScreen()
    space = screen.availableGeometry()
    if dialog.layout() is not None:
        dialog.layout().activate()
    need = dialog.minimumSizeHint().expandedTo(dialog.minimumSize())
    frame = QSize(16, 48)                  # the title bar Qt draws on Android
    room = space.size() - frame
    layout = dialog.layout()
    if (need.width() > room.width() or need.height() > room.height()) and layout is not None \
            and not dialog.property("studioScrolls"):
        dialog.setProperty("studioScrolls", True)
        inner = QWidget()
        inner.setLayout(layout)
        area = QScrollArea()
        area.setFrameShape(QFrame.NoFrame)
        area.setWidgetResizable(True)
        area.setWidget(inner)
        outer = QVBoxLayout()
        outer.setContentsMargins(0, 0, 0, 0)
        outer.addWidget(area)
        dialog.setLayout(outer)
        dialog.setMinimumSize(0, 0)
        # OK and Cancel stay in view, below the part that scrolls.
        boxes = [b for b in inner.findChildren(QDialogButtonBox) if layout.indexOf(b) >= 0]
        if len(boxes) == 1:
            layout.removeWidget(boxes[0])
            outer.addWidget(boxes[0])
        bar = area.verticalScrollBar().sizeHint().width()
        dialog.resize(need + QSize(bar, bar))
    if dialog.width() > room.width() or dialog.height() > room.height():
        dialog.resize(dialog.size().boundedTo(room))
    # Some plugins set a size that was enough for the smaller controls.
    if (dialog.isVisible() or dialog.testAttribute(Qt.WA_Resized)) \
            and dialog.layout() is not None and not dialog.property("studioScrolls"):
        dialog.resize(dialog.size().expandedTo(need).boundedTo(room))
    if dialog.isVisible():
        box = dialog.frameGeometry()
        if not space.contains(box):
            box.moveCenter(space.center())
            dialog.move(box.topLeft())


def prepare(dialog):
    adapt(dialog)
    fit(dialog)


def install(dialog_class, message_box_class):
    """Adapt every dialog a plugin opens."""
    def opener(name):
        original = getattr(dialog_class, name)

        def opened(self, *args, **kwargs):
            if not isinstance(self, message_box_class):
                try:
                    prepare(self)
                    QTimer.singleShot(0, lambda: _settle(self))
                except Exception as e:      # never keep a plugin's window closed
                    print("Krita Studio: could not adapt", type(self).__name__, repr(e))
            return original(self, *args, **kwargs)
        opened.__name__ = name
        setattr(dialog_class, name, opened)

    for name in ("exec", "exec_", "open", "show"):
        if hasattr(dialog_class, name):
            opener(name)


def _settle(dialog):
    try:
        fit(dialog)
    except RuntimeError:
        pass                                # closed again already


def docker(widget):
    """Adapt a docker right after the plugin created it."""
    try:
        adapt(widget)
    except Exception as e:
        print("Krita Studio: could not adapt", type(widget).__name__, repr(e))
    return widget

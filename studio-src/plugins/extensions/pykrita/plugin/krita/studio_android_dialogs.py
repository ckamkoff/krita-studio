# SPDX-FileCopyrightText: 2026 Krita Studio
# SPDX-License-Identifier: GPL-3.0-or-later
"""Make message boxes from Python plugins closable on Android.

On a computer Qt adds an OK button to a message box that a plugin opened
without choosing any buttons. On Android the system draws the box, Qt does not
add the button, and the message has nothing to press.
"""


def install(message_box):
    """Wrap the ways a QMessageBox object is opened."""
    def opener(name):
        original = getattr(message_box, name)

        def opened(self, *args, **kwargs):
            if not self.buttons():
                self.setStandardButtons(message_box.StandardButton.Ok)
            return original(self, *args, **kwargs)
        opened.__name__ = name
        setattr(message_box, name, opened)

    for name in ("exec", "exec_", "open", "show"):
        if hasattr(message_box, name):
            opener(name)

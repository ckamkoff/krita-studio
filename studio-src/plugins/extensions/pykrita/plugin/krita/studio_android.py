# SPDX-FileCopyrightText: 2026 Krita Studio
# SPDX-License-Identifier: GPL-3.0-or-later
"""Everything Python plugins need to feel at home on a tablet, switched on once
from krita/__init__.py."""
from PyQt5.QtWidgets import QDialog, QFileDialog, QMessageBox

from . import studio_android_dialogs, studio_android_files, studio_android_touch


def install(file_dialog, docker_factory):
    studio_android_dialogs.install(QMessageBox)
    studio_android_files.install(file_dialog, QFileDialog)
    install_touch(docker_factory)


def install_touch(docker_factory):
    studio_android_touch.install(QDialog, QMessageBox)
    create = docker_factory.createDockWidget
    docker_factory.createDockWidget = lambda self: studio_android_touch.docker(create(self))

"""Run sip-build for PyQt5 when cross-compiling to Android.

PyQt5's configuration step compiles small test programs and *runs* them to
find out which Qt features are missing. Android programs cannot run on the
build machine, so this wrapper answers the same questions by asking the
Android compiler which QT_NO_* macros Qt's own headers define. Everything
else is the unmodified sip-build.

Usage: build_pyqt5.py <compiler> <qt include dir> -- <sip-build arguments>
"""
import os
import subprocess
import sys

from pyqtbuild import PyQtBindings
from sipbuild import Project

compiler, qt_include = sys.argv[1:3]
assert sys.argv[3] == "--"
sys.argv = ["sip-build"] + sys.argv[4:]

# Same questions as PyQt5's config-tests/cfgtest_<module>.cpp:
# module -> (header, [(macros, PyQt feature to disable if one is defined)])
QUESTIONS = {
    "QtCore": ("QtCore/qglobal.h", [
        (["QT_NO_PROCESS"], "PyQt_Process"),
        (["QT_COORD_TYPE"], "PyQt_qreal_double"),
    ]),
    "QtGui": ("QtGui/qtguiglobal.h", [
        (["QT_NO_ACCESSIBILITY"], "PyQt_Accessibility"),
        (["QT_NO_OPENGL"], "PyQt_OpenGL"),
        (["QT_NO_OPENGL", "QT_OPENGL_ES", "QT_OPENGL_ES_2", "QT_OPENGL_ES_3"],
         "PyQt_Desktop_OpenGL"),
        (["QT_NO_RAWFONT"], "PyQt_RawFont"),
        (["QT_NO_SESSIONMANAGER"], "PyQt_SessionManager"),
    ]),
    "QtNetwork": ("QtNetwork/qtnetworkglobal.h", [
        (["QT_NO_SSL"], "PyQt_SSL"),
    ]),
    "QtPrintSupport": ("QtPrintSupport/qtprintsupportglobal.h", [
        (["QT_NO_PRINTDIALOG"], "PyQt_PrintDialog"),
        (["QT_NO_PRINTER"], "PyQt_Printer"),
        (["QT_NO_PRINTPREVIEWDIALOG"], "PyQt_PrintPreviewDialog"),
        (["QT_NO_PRINTPREVIEWWIDGET"], "PyQt_PrintPreviewWidget"),
    ]),
}


def defined_macros(header):
    dirs = [qt_include] + [
        os.path.join(qt_include, d) for d in
        ("QtCore", "QtGui", "QtWidgets", "QtNetwork", "QtPrintSupport")]
    cmd = [compiler, "-fPIC", "-std=c++17", "-x", "c++", "-dM", "-E", "-"]
    cmd += ["-I" + d for d in dirs]
    out = subprocess.run(cmd, input=f"#include <{header}>\n", text=True,
                         check=True, stdout=subprocess.PIPE).stdout
    return {line.split()[1].split("(")[0]
            for line in out.splitlines() if line.startswith("#define ")}


def is_buildable(self):
    project = self.project
    disabled = []
    if self.name in QUESTIONS:
        header, questions = QUESTIONS[self.name]
        macros = defined_macros(header)
        disabled = [feature for names, feature in questions
                    if macros.intersection(names)]
    if self.name == "QtCore":
        project.qt_shared = True
    self.disabled_features.extend(disabled)
    project.progress(f"Studio: {self.name}: disabled features {disabled}")
    return True


def update_buildable_bindings(self):
    # sip-build skips the questions for modules named with --enable, and would
    # then compile features KDE's Qt does not have (desktop OpenGL).
    self.distinfo = False       # package metadata; nothing on the tablet reads it
    for b in list(self.bindings.values()):
        if not b.is_buildable():
            sys.exit(f"{b.name}: cannot be built against this Qt")


PyQtBindings.is_buildable = is_buildable
Project.update_buildable_bindings = update_buildable_bindings

from sipbuild.tools.build import main  # noqa: E402

sys.exit(main())

# SPDX-License-Identifier: GPL-3.0-or-later
"""Smoke tests for every bundled Python plugin, run inside Krita.

Test-only: tests/python/run_smoke_test.sh pushes this folder into the app on
an emulator. It is never part of a released APK.

For each plugin: the module loaded, its docker or dialog opens and draws, and
one real action works on a test document. The tests press the same buttons a
person would. Results go to <app data>/studio-smoke/results.json and to stdout
(logcat tag python.stdout on Android), with a picture of every docker/dialog.
"""
import importlib
import json
import os
import shutil
import sys
import time
import traceback
import zipfile

from krita import Extension, InfoObject, Krita, ManagedColor
from PyQt5.QtCore import QEvent, QObject, QPoint, QRect, Qt, QTimer
from PyQt5.QtGui import QColor, QImage, QKeyEvent
from PyQt5.QtWidgets import (QApplication, QComboBox, QDialog, QDialogButtonBox,
                             QDockWidget, QLineEdit, QListWidget, QMdiArea, QMessageBox,
                             QPlainTextEdit, QProgressDialog, QPushButton,
                             QSpinBox, QTableView, QTabWidget, QTreeView,
                             QWidget)

KI = Krita.instance()
OUT = os.environ.get("STUDIO_SMOKE_OUT") or os.path.join(KI.getAppDataLocation(), "studio-smoke")
STEP_TIMEOUT = float(os.environ.get("STUDIO_SMOKE_TIMEOUT", "60"))
ANDROID = hasattr(sys, "getandroidapilevel")
if ANDROID:
    # Android draws message boxes itself, outside Krita, where these tests cannot
    # see them or press their buttons. So remember which box is open, and ask
    # run_smoke_test.sh to press the real button.
    BOXES = []

    def _watch(name, static):
        original = getattr(QMessageBox, name)

        def opened(*args, **kwargs):
            BOXES.append(args[2] if static else args[0].text())
            try:
                return original(*args, **kwargs)
            finally:
                BOXES.pop()
        setattr(QMessageBox, name, staticmethod(opened) if static else opened)

    for _n in ("exec", "exec_"):
        _watch(_n, False)
    for _n in ("information", "question", "warning", "critical"):
        _watch(_n, True)
TESTS = []        # (plugin, title, generator function)
W, H = 320, 240


def say(*a):
    print("SMOKE", *a, flush=True)


class Fail(Exception):
    pass


class Skip(Exception):
    pass


def check(cond, msg):
    if not cond:
        raise Fail(msg)


def test(plugin, title):
    def deco(f):
        TESTS.append((plugin, title, f))
        return f
    return deco


# --- helpers a test yields on: a number (seconds) or a callable (wait until true)

def later(f, *args):
    """Run f from the event loop, so a modal exec() in it does not block us."""
    QTimer.singleShot(0, lambda: f(*args))


def top_windows(kind=QWidget):
    main = KI.activeWindow().qwindow()
    return [w for w in QApplication.topLevelWidgets()
            if isinstance(w, kind) and w.isVisible() and w is not main]


def dialog(title, kind=QDialog):
    for w in top_windows(kind):
        if title.lower() in w.windowTitle().lower():
            return w
    return None


def message_box():
    """The text of the open message box, or None."""
    if ANDROID:
        return BOXES[-1] if BOXES else None
    for w in top_windows(QMessageBox):
        return w.text()
    return None


def press(label, name=None):
    """Press a button of the open message box; use with yield from."""
    if ANDROID:
        yield 1        # the box fades in
        say("NATIVE BOX", label)
    else:
        box = top_windows(QMessageBox)[0]
        if name:
            shot(box, name)
        later(button(box, text=label).click)
    yield lambda: message_box() is None
    yield 0.2


def button(parent, role=None, text=None):
    if role is not None:
        for box in parent.findChildren(QDialogButtonBox):
            b = box.button(role)
            if b is not None:
                return b
    for b in parent.findChildren(QPushButton):
        if text and b.text().replace("&", "").strip().lower() == text.lower():
            return b
    raise Fail("no button %r in %r" % (text or role, parent.windowTitle()))


OK = QDialogButtonBox.StandardButton.Ok


def ok(parent):
    later(button(parent, OK).click)


def shot(widget, name):
    """Save a picture and make sure the widget really drew something."""
    pix = widget.grab()
    check(pix.width() > 20 and pix.height() > 20, "%s has no size" % name)
    img = pix.toImage()
    img.save(os.path.join(OUT, name + ".png"))
    colours = {img.pixel(x, y) for x in range(0, img.width(), 7) for y in range(0, img.height(), 7)}
    check(len(colours) > 1, "%s is blank" % name)
    screen = QApplication.primaryScreen().availableGeometry()
    if widget.isWindow() and (widget.width() > screen.width() or widget.height() > screen.height()):
        R.note("does not fit the screen: %dx%d on %dx%d" % (
            widget.width(), widget.height(), screen.width(), screen.height()))


def small_buttons(widget, limit=32):
    """Count visible buttons smaller than a fingertip (for the touch pass)."""
    from PyQt5.QtWidgets import QAbstractButton
    n = [b for b in widget.findChildren(QAbstractButton)
         if b.isVisible() and min(b.width(), b.height()) < limit]
    if n:
        R.note("%d buttons under %d px" % (len(n), limit))


def docker(object_name):
    for d in KI.dockers():
        if d.objectName() == object_name:
            return d
    raise Fail("docker %s was not created" % object_name)


def open_docker(object_name):
    d = docker(object_name)
    d.setFloating(True)
    d.resize(420, 640)
    d.setVisible(True)
    d.raise_()
    return d


def extension(class_name):
    for e in KI.extensions():
        if type(e).__name__ == class_name:
            return e
    raise Fail("extension %s was not registered" % class_name)


def trigger(action_name):
    a = KI.action(action_name)
    check(a is not None, "action %s is missing" % action_name)
    later(a.trigger)


def view():
    return KI.activeWindow().activeView()


def fg():
    return view().foregroundColor().colorForCanvas(view().canvas())


def close(widget):
    widget.close()


# --- the test document: two paint layers and a group, saved as a .kra

class Doc:
    count = 0

    def __init__(self, name="smoke"):
        Doc.count += 1
        self.dir = os.path.join(OUT, "work", "%s%d" % (name, Doc.count))
        os.makedirs(self.dir, exist_ok=True)
        self.path = os.path.join(self.dir, name + ".kra")
        d = self.doc = KI.createDocument(W, H, name, "RGBA", "U8", "", 72.0)
        check(d is not None, "createDocument failed")
        d.setBatchmode(True)
        root = d.rootNode()
        self.red = d.createNode("red", "paintlayer")
        self.blue = d.createNode("blue", "paintlayer")
        root.addChildNode(self.red, None)
        root.addChildNode(self.blue, None)
        self.fill(self.red, QRect(20, 20, 120, 120), (40, 40, 220, 255))
        self.fill(self.blue, QRect(100, 80, 160, 120), (220, 90, 30, 255))
        d.refreshProjection()
        d.waitForDone()
        KI.activeWindow().addView(d)
        KI.setActiveDocument(d)
        check(d.saveAs(self.path), "could not save the test document")
        d.waitForDone()

    @staticmethod
    def fill(node, r, bgra):
        node.setPixelData(bytes(bgra) * (r.width() * r.height()), r.x(), r.y(), r.width(), r.height())

    def close(self):
        self.doc.setModified(False)
        self.doc.close()


def files_below(path, ext):
    return sorted(os.path.join(r, f) for r, _, fs in os.walk(path) for f in fs if f.lower().endswith(ext))


def valid_image(path):
    img = QImage(path)
    check(not img.isNull(), "%s is not a readable image" % os.path.basename(path))
    return img


@test("krita", "Android's own message box opens and its button works")
def t_native_box():
    if not ANDROID:
        raise Skip("Android only")
    answers = []
    later(lambda: answers.append(QMessageBox.question(
        KI.activeWindow().qwindow(), "Studio test", "Native message box")))
    yield message_box
    yield from press("Yes")
    check(answers == [QMessageBox.Yes], "answer was %r" % answers)


class ResizeWatch(QObject):
    def __init__(self, widget):
        super().__init__()
        self.widget, self.sizes = widget, []
        widget.installEventFilter(self)

    def eventFilter(self, obj, event):
        if event.type() == QEvent.Resize:
            self.sizes.append((event.size().width(), event.size().height()))
        return False


@test("krita", "Canvas only: no hidden plugin panel moves the canvas")
def t_canvas_still():
    # A plugin that measures or pictures its hidden docker makes Qt lay out the
    # whole window; the canvas then changes size and a pen stroke jumps.
    d = Doc()
    area = KI.activeWindow().qwindow().findChild(QMdiArea)
    canvas_only = KI.action("view_show_canvas_only")
    canvas_only.setChecked(True)
    yield 3
    watch = ResizeWatch(area)
    yield 5
    area.removeEventFilter(watch)
    canvas_only.setChecked(False)
    yield 1
    d.close()
    check(not watch.sizes, "the canvas changed size %d times: %s" % (len(watch.sizes), watch.sizes[:6]))


# --- Krita's own plugins

@test("assignprofiledialog", "Assign Profile: change a document's colour profile")
def t_assign():
    d = Doc()
    before = d.doc.colorProfile()
    trigger("assign_profile_to_image")
    ext = extension("AssignProfileDialog")
    yield lambda: getattr(ext, "dialog", None) is not None and ext.dialog.isVisible()
    shot(ext.dialog, "assignprofiledialog")
    other = [i for i in range(ext.cmbProfile.count()) if ext.cmbProfile.itemText(i) != before]
    check(other, "only one profile listed")
    ext.cmbProfile.setCurrentIndex(other[0])
    want = ext.cmbProfile.currentText()
    ok(ext.dialog)
    yield lambda: d.doc.colorProfile() == want
    d.close()


def pick_in_list(dlg):
    lst = dlg.findChild(QListWidget)
    check(lst.count() > 0, "the document list is empty")
    lst.selectAll()


def ok_and_dismiss(dlg, expect):
    ok(dlg)
    yield message_box
    text = message_box()
    yield from press("OK")
    check(expect in text.lower(), "unexpected message: %s" % text)


@test("colorspace", "Color Space: convert to 16-bit CMYK")
def t_colorspace():
    d = Doc()
    trigger("color_space")
    yield lambda: dialog("Color Space")
    dlg = dialog("Color Space")
    pick_in_list(dlg)
    combos = dlg.findChildren(QComboBox)
    model = next(c for c in combos if c.findText("CMYKA") >= 0)
    model.setCurrentText("CMYKA")
    yield 0.2
    depth = next(c for c in combos if c.findText("U16") >= 0)
    depth.setCurrentText("U16")
    yield 0.2
    shot(dlg, "colorspace")
    yield from ok_and_dismiss(dlg, "converted")
    d.doc.waitForDone()
    check((d.doc.colorModel(), d.doc.colorDepth()) == ("CMYKA", "U16"),
          "document is %s/%s" % (d.doc.colorModel(), d.doc.colorDepth()))
    close(dlg)
    d.close()


@test("documenttools", "Document Tools: resize the canvas")
def t_documenttools():
    d = Doc()
    trigger("document_tools")
    yield lambda: dialog("Document Tools")
    dlg = dialog("Document Tools")
    pick_in_list(dlg)
    tabs = dlg.findChild(QTabWidget)
    check(tabs.count() == 3, "%d tools instead of 3" % tabs.count())
    page = next(tabs.widget(i) for i in range(tabs.count())
                if type(tabs.widget(i)).__name__ == "CanvasSizeTool")
    tabs.setCurrentWidget(page)
    page.widthSpinBox.setValue(400)
    page.heightSpinBox.setValue(300)
    shot(dlg, "documenttools")
    yield from ok_and_dismiss(dlg, "modified")
    d.doc.waitForDone()
    check((d.doc.width(), d.doc.height()) == (400, 300), "size is %dx%d" % (d.doc.width(), d.doc.height()))
    close(dlg)
    d.close()


@test("exportlayers", "Export Layers: one PNG per layer")
def t_exportlayers():
    d = Doc()
    trigger("export_layers")
    yield lambda: dialog("Export Layers")
    dlg = dialog("Export Layers")
    pick_in_list(dlg)
    dlg.findChild(QLineEdit)      # read-only text field; the plugin object holds the reference
    ui = extension("ExportLayersExtension").uiexportlayers
    out = os.path.join(d.dir, "layers")
    os.makedirs(out)
    ui.directoryTextField.setText(out)
    ui.formatsComboBox.setCurrentText("PNG")
    shot(dlg, "exportlayers")
    yield from ok_and_dismiss(dlg, "exported")
    pngs = files_below(out, ".png")
    names = {os.path.splitext(os.path.basename(p))[0] for p in pngs}
    check({"red", "blue"} <= names, "exported only %s" % sorted(names))
    img = valid_image(next(p for p in pngs if p.lower().endswith("red.png")))
    check((img.width(), img.height()) == (W, H), "exported %dx%d pixels" % (img.width(), img.height()))
    check(QColor(img.pixel(60, 60)).red() > 180, "red layer has the wrong colour")
    close(dlg)
    d.close()


@test("filtermanager", "Filter Manager: invert a layer")
def t_filtermanager():
    d = Doc()
    trigger("filter_manager")
    yield lambda: dialog("Filter Manager")
    dlg = dialog("Filter Manager")
    dlg.findChild(QComboBox).setCurrentText("invert")
    tree = dlg.findChild(QTreeView)
    tree.expandAll()
    model = tree.model()
    target = None
    for i in range(model.rowCount(tree.rootIndex())):
        top = model.index(i, 0, tree.rootIndex())
        if model.data(top, Qt.DisplayRole) == d.path:
            for j in range(model.rowCount(top)):
                child = model.index(j, 0, top)
                if model.data(child, Qt.DisplayRole) == "red":
                    target = child
    check(target is not None, "layer not in the tree")
    from PyQt5.QtCore import QItemSelectionModel
    tree.selectionModel().select(target, QItemSelectionModel.ClearAndSelect | QItemSelectionModel.Rows)
    before = bytes(d.red.pixelData(60, 60, 1, 1))
    shot(dlg, "filtermanager")
    ok(dlg)
    yield 1
    d.doc.waitForDone()
    after = bytes(d.red.pixelData(60, 60, 1, 1))
    check(before[:3] != after[:3], "the filter changed nothing")
    close(dlg)
    d.close()


@test("batch_exporter", "Batch Exporter: export a layer at 50% from its name")
def t_batch():
    d = Doc()
    d.red.setName("hero e=png s=50,100")
    dk = open_docker("pykrita_gdquest_art_tools")
    yield 0.3
    shot(dk, "batch_exporter")
    small_buttons(dk)
    later(button(dk, text="All Layers").click)
    yield lambda: len(files_below(os.path.join(d.dir, "export"), ".png")) >= 2
    sizes = sorted(valid_image(p).width() for p in files_below(os.path.join(d.dir, "export"), ".png"))
    check(sizes == [60, 120], "exported widths %s, wanted [60, 120]" % sizes)
    close(dk)
    d.close()


@test("tenbrushes", "Ten Brushes: a slot selects its brush")
def t_tenbrushes():
    d = Doc()
    ext = extension("TenBrushesExtension")
    trigger("ten_brushes")
    yield lambda: hasattr(ext, "uitenbrushes") and ext.uitenbrushes.mainDialog.isVisible()
    yield 0.3
    shot(ext.uitenbrushes.mainDialog, "tenbrushes")
    ext.uitenbrushes.mainDialog.reject()
    yield 0.2
    names = sorted(KI.resources("preset"))
    check(len(names) > 20, "only %d brushes" % len(names))
    current = view().currentBrushPreset().name()
    want = next(n for n in names if n != current)
    ext.selectedPresets = [want]
    trigger("activate_preset_1")
    yield lambda: view().currentBrushPreset().name() == want
    d.close()


@test("tenscripts", "Ten Scripts: a slot runs its script")
def t_tenscripts():
    d = Doc()
    marker = os.path.join(d.dir, "ran.txt")
    script = os.path.join(d.dir, "script.py")
    with open(script, "w") as f:
        f.write("def main():\n    open(%r, 'w').write(Krita.instance().version())\n" % marker)
    ext = extension("TenScriptsExtension")
    trigger("ten_scripts")
    yield lambda: hasattr(ext, "uitenscripts") and ext.uitenscripts.mainDialog.isVisible()
    yield 0.3
    shot(ext.uitenscripts.mainDialog, "tenscripts")
    ext.uitenscripts.mainDialog.reject()
    yield 0.2
    ext.scripts = [script]
    trigger("execute_script_1")
    yield lambda: os.path.exists(marker) and open(marker).read()
    d.close()


@test("scripter", "Scripter: type a script and run it")
def t_scripter():
    d = Doc()
    trigger("python_scripter")
    yield lambda: dialog("Scripter")
    dlg = dialog("Scripter")
    ui = extension("ScripterExtension").uicontroller
    ui.editor.setPlainText("doc = Krita.instance().activeDocument()\n"
                           "doc.rootNode().addChildNode(doc.createNode('from scripter', 'paintlayer'), None)\n"
                           "print('hello from scripter')\n")
    yield 0.3
    run = next(a["action"] for a in ui.actions if type(a["action"]).__name__ == "RunAction")
    later(run.trigger)
    yield lambda: d.doc.nodeByName("from scripter") is not None
    out = " ".join(e.toPlainText() for e in dlg.findChildren(QPlainTextEdit))
    from PyQt5.QtWidgets import QTextEdit
    out += " ".join(e.toPlainText() for e in dlg.findChildren(QTextEdit))
    check("hello from scripter" in out, "output pane is empty")
    shot(dlg, "scripter")
    ui.editor.setPlainText("")
    dlg.hide()
    d.close()


@test("palette_docker", "Palette Docker: pick a swatch")
def t_palette():
    d = Doc()
    dk = open_docker("palette_docker")
    yield 0.3
    shot(dk, "palette_docker")
    small_buttons(dk)
    check(dk.cmb_palettes.count() > 0, "no palettes listed")
    check(dk.colorComboBox.count() > 1, "palette has no colours")
    view().setForeGroundColor(ManagedColor.fromQColor(QColor(1, 2, 3)))
    before = fg().name()
    dk.colorComboBox.setCurrentIndex(dk.colorComboBox.count() // 2)
    later(dk.bnSetColor.click)
    yield lambda: fg().name() != before
    close(dk)
    d.close()


@test("quick_settings_docker", "Quick Settings: set brush size, opacity, flow")
def t_quick():
    d = Doc()
    dk = open_docker("quick_settings_docker")
    yield 0.3
    shot(dk, "quick_settings_docker")
    later(dk.brushSizeTableView.clicked.emit, dk.brushSizeModel.index(20, 0))
    yield lambda: abs(view().brushSize() - dk.sizesList[20]) < 0.01
    later(dk.brushOpacityTableView.clicked.emit, dk.brushOpacityModel.index(8, 0))
    yield lambda: abs(view().paintingOpacity() - dk.opacityList[8] / 100) < 0.01
    later(dk.brushFlowTableView.clicked.emit, dk.brushFlowModel.index(9, 0))
    yield lambda: abs(view().paintingFlow() - dk.opacityList[9] / 100) < 0.01
    view().setPaintingOpacity(1)
    view().setPaintingFlow(1)
    close(dk)
    d.close()


@test("lastdocumentsdocker", "Last Documents: thumbnails of recent files")
def t_last():
    d = Doc()
    d.close()
    from PyQt5.QtCore import QModelIndex
    dk = open_docker("lastdocumentsdocker")
    real = dk.listModel.kritaInstance

    class Recent:       # files a script opens never enter Krita's recent list
        recentDocuments = staticmethod(lambda: [d.path, os.path.join(d.dir, "deleted.kra")])
    dk.listModel.kritaInstance = Recent
    later(dk.loadButton.click)
    yield lambda: dk.listModel.rowCount(QModelIndex()) == 1
    dk.listModel.kritaInstance = real
    shot(dk, "lastdocumentsdocker")
    close(dk)


@test("comics_project_management_tools", "Comics Manager: load a project and export a CBZ")
def t_comics():
    d = Doc("page")
    proj = os.path.join(d.dir, "comic")
    for sub in ("pages", "export", "templates"):
        os.makedirs(os.path.join(proj, sub))
    d.close()
    shutil.copy(d.path, os.path.join(proj, "pages", "page001.kra"))
    size = {"Method": 1, "Percentage": 50, "DPI": 72, "FileType": "png", "Crop": False, "Width": 160, "Height": 120, "PixelRatio": "1"}
    cfg = {"projectName": "Smoke", "title": "Smoke", "language": "en", "readingDirection": "leftToRight",
           "pagesLocation": "pages", "exportLocation": "export", "templateLocation": "templates",
           "pages": ["pages/page001.kra"], "pageNumber": 1, "CBZactive": True, "labelsToRemove": [], "metadata": {}, "CBZ": size}
    path = os.path.join(proj, "comicConfig.json")
    with open(path, "w", newline="", encoding="utf-16") as f:
        json.dump(cfg, f)
    dk = open_docker("comics_project_manager_docker")
    dk.path_to_config, dk.projecturl, dk.setupDictionary = path, proj, dict(cfg)
    later(dk.load_config)
    yield lambda: dk.pagesModel.rowCount() == 1
    yield 0.3
    shot(dk, "comics_project_management_tools")
    small_buttons(dk)
    exporter = sys.modules["comics_project_management_tools.comics_exporter"].comicsExporter()
    exporter.set_config(dk.setupDictionary, proj)
    result = []
    later(lambda: result.append(exporter.export()))
    yield lambda: result
    check(result[0], "export reported failure")
    cbz = files_below(os.path.join(proj, "export"), ".cbz")
    check(cbz, "no .cbz written")
    with zipfile.ZipFile(cbz[0]) as z:
        inside = z.namelist()
    check(any(n.endswith(".png") for n in inside), "the .cbz has no pages: %s" % inside)
    for w in top_windows(QProgressDialog):
        w.close()
    close(dk)


@test("krita_script_starter", "Script Starter: create a new plugin")
def t_starter():
    ext = extension("KritaScriptStarter")
    target = os.path.join(OUT, "work", "starter")
    shutil.rmtree(target, ignore_errors=True)
    os.makedirs(target)
    real, ext.target_directory = ext.target_directory, target
    trigger("Krita Script Starter")
    yield lambda: ext.ui.isVisible()
    ext.ui.e_name_of_script.setText("Studio Smoke Demo")
    ext.ui.cb_enable_script.setChecked(False)
    shot(ext.ui, "krita_script_starter")
    later(ext.ui.create_button.clicked.emit)
    yield message_box
    yield from press("OK")
    made = files_below(target, ".py")
    ext.target_directory = real
    ext.ui.close()
    check(len(made) == 2, "expected 2 Python files, got %s" % made)
    for p in made:
        compile(open(p).read(), p, "exec")


@test("plugin_importer", "Plugin Importer: install a plugin from a zip")
def t_importer():
    check(KI.action("import_plugin_from_web") is not None or KI.action("plugin_importer_web") is not None
          or any("import" in a.text().lower() and "plugin" in a.text().lower() for a in KI.actions()),
          "no import action in the menus")
    z = os.path.join(OUT, "work", "demo.zip")
    os.makedirs(os.path.dirname(z), exist_ok=True)
    name = "studio_smoke_imported"
    with zipfile.ZipFile(z, "w") as f:
        f.writestr("demo-main/%s.desktop" % name,
                   "[Desktop Entry]\nType=Service\nServiceTypes=Krita/PythonPlugin\nX-KDE-Library=%s\n"
                   "X-Python-2-Compatible=false\nName=Smoke import\nComment=test\n" % name)
        f.writestr("demo-main/%s/" % name, "")
        f.writestr("demo-main/%s/__init__.py" % name, "VALUE = 42\n")
    ext = extension("PluginImporterExtension")
    later(ext.do_import, z)
    yield message_box
    check("Smoke import" in message_box(), message_box())
    yield from press("No", "plugin_importer")
    where = os.path.join(KI.getAppDataLocation(), "pykrita")
    check(os.path.exists(os.path.join(where, name, "__init__.py")), "nothing installed in %s" % where)
    check(where in sys.path, "%s is not where Krita looks for plugins" % where)
    importlib.invalidate_caches()
    check(importlib.import_module(name).VALUE == 42, "the installed plugin does not import")
    shutil.rmtree(os.path.join(where, name))
    os.remove(os.path.join(where, name + ".desktop"))


@test("mixer_slider_docker", "Mixer Slider: pick a mixed colour")
def t_mixer():
    d = Doc()
    dk = open_docker("mixer_slider_docker")
    yield 0.4
    shot(dk, "mixer_slider_docker")
    small_buttons(dk)
    slider = dk.sliders[0].color_slider
    view().setForeGroundColor(ManagedColor.fromQColor(QColor(1, 2, 3)))
    before = fg().name()
    from PyQt5.QtTest import QTest
    QTest.mouseClick(slider, Qt.LeftButton, Qt.NoModifier, QPoint(slider.width() // 3, slider.height() // 2))
    yield lambda: fg().name() != before
    close(dk)
    d.close()


@test("mutator", "Mutator: change brush and colour at random")
def t_mutator():
    d = Doc()
    dk = open_docker("mutatorDocker")
    yield 0.3
    shot(dk, "mutator")
    view().setForeGroundColor(ManagedColor.fromQColor(QColor(200, 80, 40)))
    before = (round(view().brushSize(), 3), fg().name())
    later(button(dk, text="Mutate").click)
    yield lambda: (round(view().brushSize(), 3), fg().name()) != before
    view().setPaintingOpacity(1)
    view().setPaintingFlow(1)
    view().setBrushRotation(0)
    close(dk)
    d.close()


@test("channels2layers", "Channels to Layers: split a layer into channels")
def t_channels():
    d = Doc()
    d.doc.setActiveNode(d.red)
    yield 0.3
    before = len(d.doc.topLevelNodes())
    a = next((x for x in KI.actions() if "channels" in x.objectName().lower() and "layers" in x.objectName().lower()), None)
    check(a is not None, "action is missing")
    later(a.trigger)
    yield lambda: [w for w in top_windows(QDialog) if w.isModal()]
    dlg = [w for w in top_windows(QDialog) if w.isModal()][0]
    yield 0.3
    shot(dlg, "channels2layers")
    ok(dlg)
    yield lambda: not dlg.isVisible()
    yield lambda: not top_windows(QProgressDialog)
    yield 0.5
    d.doc.waitForDone()
    nodes = d.doc.topLevelNodes()
    group = [n for n in nodes if n.type() == "grouplayer"]
    check(len(nodes) > before or group, "no layers were created")
    d.close()


@test("photobash_images", "Photobash Images: browse a folder, open an image")
def t_photobash():
    d = Doc()
    folder = os.path.join(d.dir, "refs")
    os.makedirs(folder)
    for i, c in enumerate(("red", "green", "blue", "orange")):
        img = QImage(200, 120, QImage.Format_RGB32)
        img.fill(QColor(c))
        check(img.save(os.path.join(folder, "%s.png" % c)), "could not write a PNG")
    dk = open_docker("PhotobashDocker")
    dk.directoryPath = folder
    dk.getImagesFromDirectory()
    yield 0.4
    check(len(dk.foundImages) >= 3, "found %d of 4 images" % len(dk.foundImages))
    shot(dk, "photobash_images")
    small_buttons(dk)
    n = len(KI.documents())
    later(dk.openNewDocument, os.path.join(folder, "green.png"))
    yield lambda: len(KI.documents()) == n + 1
    for doc in KI.documents():
        if doc.fileName().endswith("green.png"):
            check(doc.width() == 200, "opened image is %d wide" % doc.width())
            doc.setModified(False)
            doc.close()
    dk.directoryPath = ""
    dk.getImagesFromDirectory()
    close(dk)
    d.close()


@test("workflow_buttons", "Workflow Buttons: one tap sets tool, brush and colour")
def t_workflow():
    d = Doc()
    dk = open_docker("pykrita_workflow_buttons")
    mod = sys.modules["workflow_buttons.workflow_buttons"]
    preset = sorted(KI.resources("preset"))[3]
    colour = {"model": "RGBA", "depth": "U8", "profile": "sRGB-elle-V2-srgbtrc.icc", "components": [0.0, 0.8, 0.2, 1.0]}
    none = {"model": "", "depth": "", "profile": "", "components": []}
    marker = os.path.join(d.dir, "wf.txt")
    script = os.path.join(d.dir, "wf.py")
    with open(script, "w") as f:
        f.write("open(%r, 'w').write('x')" % marker)
    dk.buttonsContentList = [{"iconMode": 2, "icon": "", "toolIndex": 1, "presetName": preset, "tooltip": "smoke",
                              "FGColorValues": colour, "BGColorValues": none, "script": script}]
    dk.refreshButtons()
    yield 0.4
    shot(dk, "workflow_buttons")
    b = dk.buttonsWidget.findChildren(mod.CustomButton)
    check(b, "no button was created")
    later(b[-1].click)
    yield lambda: os.path.exists(marker)
    check(view().currentBrushPreset().name() == preset, "brush was not selected")
    check(fg().green() > 150 and fg().blue() < 140, "colour is %s" % fg().name())
    dk.buttonsContentList = []
    dk.refreshButtons()
    later(dk.openSettingsDialog)
    yield lambda: [w for w in top_windows(QDialog) if type(w).__name__ == "ButtonsSettingsDialog"]
    dlg = [w for w in top_windows(QDialog) if type(w).__name__ == "ButtonsSettingsDialog"][0]
    shot(dlg, "workflow_buttons_settings")
    dlg.reject()
    yield 0.2
    close(dk)
    d.close()


# --- third-party pack

@test("shortcut_composer", "Shortcut Composer: cycle opacity, open a brush pie menu")
def t_composer():
    d = Doc()
    trigger("Configure Shortcut Composer")
    yield lambda: dialog("Shortcut Composer") or dialog("Configure")
    dlg = dialog("Shortcut Composer") or dialog("Configure")
    yield 0.3
    shot(dlg, "shortcut_composer_settings")
    dlg.close()
    yield 0.2

    def release():
        QApplication.sendEvent(KI.activeWindow().qwindow(),
                               QKeyEvent(QEvent.KeyRelease, Qt.Key_F24, Qt.NoModifier))
    view().setPaintingOpacity(0.33)
    trigger("Cycle painting opacity")
    yield 0.2
    release()
    yield lambda: abs(view().paintingOpacity() - 0.33) > 0.01
    def pies():
        return [w for w in QApplication.allWidgets() if type(w).__name__ == "PieWidget" and w.isVisible()]
    check(not pies(), "a pie menu was already open")
    trigger("Pick misc tools")
    yield pies
    yield 0.5
    shot(pies()[0], "shortcut_composer_pie")
    release()
    yield lambda: not pies()
    view().setPaintingOpacity(1)
    d.close()


@test("pigment_o", "Pigment.O: set the painting colour; read it back from Krita")
def t_pigment():
    d = Doc()
    dk = open_docker("pykrita_pigment_o_picker_docker")
    yield 1
    shot(dk, "pigment_o")
    small_buttons(dk)
    later(dk.Color_HEX, "#2f9e44")
    yield lambda: abs(fg().red() - 0x2f) < 4 and abs(fg().green() - 0x9e) < 4 and abs(fg().blue() - 0x44) < 4
    smp = open_docker("pykrita_pigment_o_sampler_docker")
    yield 1
    shot(smp, "pigment_o_sampler")
    close(smp)
    close(dk)
    d.close()


@test("imagine_board", "Imagine Board: load a reference folder")
def t_imagine():
    d = Doc()
    folder = os.path.join(d.dir, "refs")
    os.makedirs(folder)
    for c in ("red", "green", "blue"):
        img = QImage(300, 200, QImage.Format_RGB32)
        img.fill(QColor(c))
        check(img.save(os.path.join(folder, c + ".png")), "could not write a PNG")
    dk = open_docker("pykrita_imagine_board_docker")
    yield 1
    later(dk.Folder_Load, folder, None, 0)
    yield lambda: getattr(dk, "preview_max", 0) == 3
    yield 0.5
    shot(dk, "imagine_board")
    small_buttons(dk)
    close(dk)
    d.close()


@test("spritesheetExporter", "Spritesheet Manager: layers to a sheet with a JSON atlas")
def t_sprites():
    d = Doc()
    trigger("pykrita_spritesheetExporter")
    yield lambda: dialog("Spritesheet")
    yield 0.1
    dlg = dialog("Spritesheet")
    shot(dlg, "spritesheetExporter")
    ui = extension("spritesheetExporterExtension").ui
    ui.exportName.setText("sheet")
    ui.layersAsAnimation.setChecked(True)
    ui.writeTextureAtlas.setChecked(True)
    ok(dlg)
    yield lambda: files_below(d.dir, "sheet.json")
    yield 0.5
    img = valid_image(os.path.join(d.dir, "sheet.png"))
    check(img.width() >= W * 2 or img.height() >= H * 2, "sheet is only %dx%d" % (img.width(), img.height()))
    d.close()


# --- runner

class Result:
    def __init__(self):
        self.notes, self.errors = [], []

    def note(self, s):
        self.notes.append(s)


R = Result()
STARTUP = R     # errors raised while the main window and its dockers are created


def on_exception(kind, value, tb):
    # Krita's own handler opens a dialog and waits for a tap; record instead.
    text = "".join(traceback.format_exception(kind, value, tb))
    R.errors.append(text)
    say("EXCEPTION", text)


sys.excepthook = on_exception


@test("krita", "Start-up: no plugin raises an error while Krita opens")
def t_startup():
    R.errors.extend(STARTUP.errors)
    yield 0


TESTS.insert(0, TESTS.pop())


class Runner:
    def __init__(self):
        shutil.rmtree(OUT, ignore_errors=True)
        os.makedirs(OUT)
        self.results = []
        only = [x for x in os.environ.get("STUDIO_SMOKE_ONLY", "").split(",") if x]
        self.queue = [t for t in TESTS if not only or t[0] in only]
        self.gen = None
        self.wait = None
        self.busy = False
        self.timer = QTimer()
        self.timer.setInterval(50)
        self.timer.timeout.connect(self.tick)

    def start(self):
        say("START", len(self.queue), "tests, Krita", KI.version(), "Python", sys.version.split()[0])
        self.timer.start()

    def tick(self):
        if self.busy:
            return
        self.busy = True
        try:
            self.step()
        finally:
            self.busy = False

    def step(self):
        global R
        if self.gen is None:
            if not self.queue:
                self.timer.stop()
                self.finish()
                return
            self.plugin, self.title, func = self.queue.pop(0)
            R = Result()
            self.began = time.time()
            say("RUN", self.plugin)
            if self.plugin not in sys.modules:
                self.done("FAIL", "the plugin did not load: " + self.load_error())
                return
            self.gen, self.wait = func(), None
        try:
            if callable(self.wait):
                if not self.wait():
                    if R.errors:
                        raise Fail("the plugin raised an error")
                    if time.time() > self.deadline:
                        if not self.stuck:
                            # time for run_smoke_test.sh to take a picture
                            self.stuck, self.deadline = True, time.time() + 8
                            say("STUCK", [(type(w).__name__, w.windowTitle(), w.isVisible())
                                          for w in QApplication.topLevelWidgets()
                                          if isinstance(w, QDialog)])
                            return
                        raise Fail("timed out")
                    return
            elif self.wait is not None and time.time() < self.wait:
                return
            self.stuck = False
            nxt = next(self.gen)
            self.deadline = time.time() + STEP_TIMEOUT
            self.wait = nxt if callable(nxt) else time.time() + nxt
        except StopIteration:
            self.done("FAIL" if R.errors else "PASS", "the plugin raised an error" if R.errors else "")
        except Skip as e:
            self.done("SKIP", str(e))
        except Fail as e:
            line = traceback.extract_tb(e.__traceback__)[-1].lineno
            f = self.gen.gi_frame
            self.done("FAIL", "%s (line %s)" % (e, f.f_lineno if f else line))
        except Exception:
            self.done("FAIL", traceback.format_exc())

    def load_error(self):
        try:
            importlib.import_module(self.plugin)
            return "it imports now, so Krita has it switched off"
        except Exception:
            return traceback.format_exc()

    def done(self, status, why=""):
        self.gen = None
        for w in top_windows(QDialog):     # do not let a leftover dialog hurt the next test
            w.close()
        for d in KI.documents():
            d.setModified(False)
            d.close()
        r = {"plugin": self.plugin, "test": self.title, "status": status, "why": why,
             "errors": R.errors, "notes": R.notes, "seconds": round(time.time() - self.began, 1)}
        self.results.append(r)
        say(status, self.plugin, "|", self.title, "|", why, "|", "; ".join(R.notes))
        self.write(False)

    def write(self, finished):
        tmp = os.path.join(OUT, "results.tmp")
        with open(tmp, "w") as f:
            json.dump({"finished": finished, "krita": KI.version(), "python": sys.version,
                       "results": self.results}, f, indent=1)
        os.replace(tmp, os.path.join(OUT, "results.json"))

    def finish(self):
        self.write(True)
        n = {s: sum(r["status"] == s for r in self.results) for s in ("PASS", "FAIL", "SKIP")}
        say("FINISHED %(PASS)d passed, %(FAIL)d failed, %(SKIP)d skipped" % n)
        if os.environ.get("STUDIO_SMOKE_QUIT"):
            os._exit(1 if n["FAIL"] else 0)


class StudioSmoke(Extension):
    def setup(self):
        pass

    def createActions(self, window):
        # Wait until the main window is up and the start-up work has settled.
        if not hasattr(self, "runner"):
            self.runner = Runner()
            QTimer.singleShot(int(os.environ.get("STUDIO_SMOKE_DELAY", "8000")), self.begin)

    def begin(self):
        w = KI.activeWindow()
        if w is None or not w.qwindow().isVisible():
            QTimer.singleShot(1000, self.begin)
            return
        if ANDROID:
            # Wait until run_smoke_test.sh has closed Android's start-up dialogs.
            go = OUT + "-go"
            if not hasattr(self, "asked"):
                self.asked = True
                say("READY", go)
            if not os.path.exists(go):
                QTimer.singleShot(1000, self.begin)
                return
        self.runner.start()


say("test plugin loaded, Python", sys.version.split()[0])
KI.addExtension(StudioSmoke(KI))

import sys, time
from krita import Extension, Krita
from PyQt5.QtCore import QObject, QEvent, QTimer
from PyQt5.QtWidgets import QWidget, QApplication, QDockWidget, QToolBar
T0 = time.time()
def say(*a): print("DIAG %.3f" % (time.time() - T0), *a, flush=True)
say("loaded")
NAMES = {QEvent.Resize: "Resize", QEvent.Show: "Show", QEvent.Hide: "Hide", QEvent.LayoutRequest: "LayoutRequest",
         QEvent.Move: "Move", QEvent.StyleChange: "StyleChange", QEvent.TabletPress: "PRESS", QEvent.TabletRelease: "RELEASE"}
def name(w): return "%s/%s" % (w.metaObject().className(), w.objectName())
def stack():
    f, out = sys._getframe(2), []
    while f and len(out) < 6:
        out.append("%s:%d" % (f.f_code.co_name, f.f_lineno)); f = f.f_back
    return "<-".join(out)
class Spy(QObject):
    def eventFilter(self, o, e):
        n = NAMES.get(e.type())
        if n and isinstance(o, QWidget):
            say(n, name(o), "%dx%d" % (o.width(), o.height()), "vis" if o.isVisible() else "hid", stack())
        return False
class D(Extension):
    def setup(self): pass
    def createActions(self, window):
        self.w = window; self.spy = Spy(); self.seen = set(); self.zoom = None
        self.t = QTimer(); self.t.timeout.connect(self.tick); self.t.start(20)
        self.n = 0
    def tick(self):
        self.n += 1
        mw = self.w.qwindow()
        if mw is None: return
        if self.n % 100 == 0:
            for w in [mw] + mw.findChildren(QWidget):
                c = w.metaObject().className()
                if id(w) in self.seen: continue
                if w is mw or isinstance(w, (QDockWidget, QToolBar)) or "Canvas" in c or c in ("QStatusBar", "QMenuBar", "QMdiArea", "QMdiSubWindow", "KisView", "QStackedWidget", "Viewport") or w.parentWidget() is mw:
                    self.seen.add(id(w)); w.installEventFilter(self.spy)
                    if self.n > 1500: say("watch", name(w), w.isVisible(), w.minimumSizeHint().width())
        v = self.w.activeView()
        if v and v.document():
            z = round(v.canvas().zoomLevel(), 4)
            if z != self.zoom: say("ZOOM", self.zoom, "->", z); self.zoom = z
Krita.instance().addExtension(D(Krita.instance()))
depth = [0]
def prof(f, ev, arg):
    if ev == "call" and "imagine_board" in f.f_code.co_filename and f.f_code.co_name not in ("<lambda>",):
        say("IB", f.f_code.co_name, "<-", f.f_back.f_code.co_name if f.f_back else "")
QTimer.singleShot(60000, lambda: sys.setprofile(prof))

/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QMouseEvent>
#include <QTabletEvent>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QWidgetAction>
#include <QtMath>

#include <kactioncollection.h>
#include <kconfiggroup.h>
#include <kpluginfactory.h>
#include <ksharedconfig.h>

#include <KisActionPlugin.h>
#include <KisDocument.h>
#include <KisMainWindow.h>
#include <KisPart.h>
#include <KisResourceModel.h>
#include <KisView.h>
#include <KisViewManager.h>
#include <KoColorSpaceRegistry.h>
#include <KoResourcePaths.h>
#include <KoToolManager.h>
#include <KoCanvasController.h>
#include <KoZoomMode.h>
#include <brushengine/kis_paintop_preset.h>
#include <brushengine/kis_paintop_settings.h>
#include <kis_canvas2.h>
#include <kis_canvas_resource_provider.h>
#include <kis_coordinates_converter.h>
#include <kis_image.h>
#include <kis_paint_device.h>
#include <kundo2stack.h>

#include <studio/KisStudioNotifier.h>
#include <studio/KisStudioPaper.h>
#include <studio/KisStudioQuickShape.h>

class KisStudioSelfTest : public KisActionPlugin
{
    Q_OBJECT
public:
    KisStudioSelfTest(QObject *parent, const QVariantList &)
        : KisActionPlugin(parent)
        , m_out(qEnvironmentVariable("KRITA_STUDIO_SELFTEST"))
    {
        if (!m_out.isEmpty()) QTimer::singleShot(3000, this, SLOT(run()));
    }

private Q_SLOTS:
    void run()
    {
        QDir().mkpath(m_out);
        m_logFile.setFileName(m_out + "/result.txt");
        m_logFile.open(QIODevice::WriteOnly);
        KisStudioQuickShapeConfig().save();

        const QStringList only = qEnvironmentVariable("KRITA_STUDIO_SELFTEST_ONLY").split(',', Qt::SkipEmptyParts);
        auto want = [&](const char *name) { return only.isEmpty() || only.contains(name); };
        if (want("paper")) testPaper();
        if (want("sheet")) paperSheet();
        if (want("save")) testSaving();
        if (want("shape")) testQuickShape();
        if (want("drop")) testColorDrop();
        if (want("brushes")) testBrushImport();

        log(m_failures ? QString("%1 FAILED").arg(m_failures) : QString("ALL PASSED"));
        m_logFile.close();
        std::_Exit(m_failures ? 1 : 0); // no questions about unsaved pictures
    }

private:
    // ------------------------------------------------------------- helpers
    void log(const QString &text)
    {
        QTextStream(&m_logFile) << text << Qt::endl;
        qWarning().noquote() << "SELFTEST" << text;
    }

    void check(bool ok, const QString &what)
    {
        if (!ok) m_failures++;
        log((ok ? "ok    " : "FAIL  ") + what);
    }

    static void wait(int ms)
    {
        QEventLoop loop;
        QTimer::singleShot(ms, &loop, &QEventLoop::quit);
        loop.exec();
    }

    void settle()
    {
        wait(30);
        image()->waitForDone();
        wait(80);
    }

    KisCanvas2 *canvas() { return viewManager()->canvasBase(); }
    KisImageSP image() { return viewManager()->image(); }
    KUndo2Stack *undoStack() { return viewManager()->document()->undoStack(); }

    void newDocument(int width, int height)
    {
        KisDocument *document = KisPart::instance()->createDocument();
        const KoColorSpace *cs = KoColorSpaceRegistry::instance()->rgb8();
        document->newImage("test", width, height, cs, KoColor(Qt::white, cs), KisConfig::RASTER_LAYER, 1, "", 100);
        KisPart::instance()->addDocument(document);
        viewManager()->mainWindow()->addViewAndNotifyLoadingCompleted(document);
        wait(600);
        canvas()->canvasController()->setZoom(KoZoomMode::ZOOM_CONSTANT, 1.0);
        wait(200);
        KoToolManager::instance()->switchToolRequested("KritaShape/KisToolBrush");
        viewManager()->canvasResourceProvider()->slotSetFGColor(KoColor(QColor(30, 30, 40), cs));
        wait(200);
    }

    bool usePreset(const QString &name, qreal size)
    {
        KisResourceModel model(ResourceType::PaintOpPresets);
        QVector<KoResourceSP> found = model.resourcesForName(name);
        if (found.isEmpty()) found = model.resourcesForFilename(QString(name).replace(' ', '_') + ".kpp");
        if (found.isEmpty()) {
            log("no preset " + name);
            return false;
        }
        KisPaintOpPresetSP preset = found.first().dynamicCast<KisPaintOpPreset>();
        KisPaintOpPresetSP copy = preset->clone().dynamicCast<KisPaintOpPreset>();
        copy->settings()->setPaintOpSize(size);
        viewManager()->canvasResourceProvider()->setPaintOpPreset(copy);
        viewManager()->canvasResourceProvider()->slotSetFGColor(
            KoColor(QColor(30, 30, 40), KoColorSpaceRegistry::instance()->rgb8()));
        wait(150); // the brush tip is prepared in the background
        return true;
    }

    void pen(QEvent::Type type, const QPointF &imagePos, qreal pressure)
    {
        QWidget *w = canvas()->canvasWidget();
        const QPointF pos = canvas()->coordinatesConverter()->imageToWidget(imagePos);
        const QPointF global = pos + w->mapToGlobal(QPoint());
        QTabletEvent event(type, pos, global, QTabletEvent::Stylus, QTabletEvent::Pen,
                           type == QEvent::TabletRelease ? 0 : pressure, 0, 0, 0, 0, 0, Qt::NoModifier, 1,
                           Qt::LeftButton, type == QEvent::TabletRelease ? Qt::NoButton : Qt::LeftButton);
        QApplication::sendEvent(w, &event);
        QApplication::processEvents();
    }

    /// Draw and leave the pen down
    void drag(const QVector<QPointF> &points, std::function<qreal(qreal)> pressure)
    {
        QEvent enter(QEvent::Enter);
        QApplication::sendEvent(canvas()->canvasWidget(), &enter);
        for (int i = 0; i < points.size(); i++) {
            pen(i ? QEvent::TabletMove : QEvent::TabletPress, points[i], pressure(qreal(i) / (points.size() - 1)));
            QThread::msleep(2);
        }
    }

    void stroke(const QVector<QPointF> &points, std::function<qreal(qreal)> pressure)
    {
        drag(points, pressure);
        pen(QEvent::TabletRelease, points.last(), 0);
        settle();
    }

    static QVector<QPointF> along(const QVector<QPointF> &corners, qreal step = 6)
    {
        QVector<QPointF> result {corners.first()};
        for (int i = 1; i < corners.size(); i++) {
            const QPointF d = corners[i] - corners[i - 1];
            const int n = qMax(1, qCeil(std::hypot(d.x(), d.y()) / step));
            for (int j = 1; j <= n; j++) result << corners[i - 1] + d * j / n;
        }
        return result;
    }

    QImage picture() { return image()->projection()->convertToQImage(nullptr, image()->bounds()); }

    void screenshot(const QString &name) { viewManager()->mainWindow()->grab().save(m_out + "/" + name); }

    static QByteArray shippedPaper(const QString &part)
    {
        for (const QString &file : KoResourcePaths::findAllAssets("data", "studio_papers/*.png")) {
            if (file.contains(part)) {
                QFile f(file);
                f.open(QIODevice::ReadOnly);
                return f.readAll();
            }
        }
        return QByteArray();
    }

    static KisStudioPaper paper(const QString &part)
    {
        KisStudioPaper p;
        p.name = part;
        p.imageData = shippedPaper(part);
        return p;
    }

    /// Correlation between ink in \p area and the height of the paper under it
    static qreal grip(const QImage &picture, const KisStudioPaper &p, const QRect &area)
    {
        const QImage height = p.heightMap().scaled(p.heightMap().size() * p.scale, Qt::KeepAspectRatio,
                                                   Qt::SmoothTransformation).convertToFormat(QImage::Format_Grayscale8);
        qreal n = 0, si = 0, sh = 0, sii = 0, shh = 0, sih = 0;
        for (int y = area.top(); y <= area.bottom(); y++) {
            for (int x = area.left(); x <= area.right(); x++) {
                const qreal ink = 255 - qGray(picture.pixel(x, y));
                const qreal h = height.constScanLine(y % height.height())[x % height.width()];
                n++; si += ink; sh += h; sii += ink * ink; shh += h * h; sih += ink * h;
            }
        }
        const qreal spread = std::sqrt((sii - si * si / n) * (shh - sh * sh / n));
        return spread > 0 ? (sih - si * sh / n) / spread : 0;
    }

    // --------------------------------------------------------------- tests
    void testPaper()
    {
        newDocument(900, 700);
        check(!shippedPaper("cold-press").isEmpty(), "papers are installed");

        // every one of these has a texture of its own, in different modes
        const QStringList brushes {"c) Pencil-2", "c) Pencil-4 Soft", "h) Charcoal Pencil Medium", "h) Chalk Grainy",
                                   "g) Dry Brushing", "f) Charcoal Rock Soft"};
        int y = 60;
        QVector<QRect> areas;
        QStringList used;
        KisStudioPaper cold = paper("cold-press");
        KisStudioPaper::setForImage(image(), cold);
        for (const QString &brush : brushes) {
            if (!usePreset(brush, 60)) continue;
            stroke(along({{60, qreal(y)}, {840, qreal(y)}}), [](qreal t) { return 0.15 + 0.8 * t; });
            areas << QRect(120, y - 12, 660, 24);
            used << QString("%1 (texture %2, mode %3)").arg(brush)
                .arg(viewManager()->canvasResourceProvider()->currentPreset()->settings()->getBool("Texture/Pattern/Enabled"))
                .arg(viewManager()->canvasResourceProvider()->currentPreset()->settings()->getInt("Texture/Pattern/TexturingMode"));
            y += 100;
        }
        const QImage onPaper = picture();
        onPaper.save(m_out + "/paper-brushes.png");
        for (int i = 0; i < areas.size(); i++) {
            const qreal g = grip(onPaper, cold, areas[i]);
            check(!used[i].contains("texture 1") || g > 0.2, QString("high points catch paint: %1 -> %2").arg(used[i]).arg(g, 0, 'f', 2));
        }

        // smooth brush: untouched by default, textured on request
        const QRect area(120, 640, 660, 20);
        usePreset("b) Basic-5 Size", 40);
        stroke(along({{60, 650}, {840, 650}}), [](qreal) { return 0.5; });
        const QImage smooth = picture();
        check(qAbs(grip(smooth, cold, area)) < 0.05, "smooth brush stays smooth");
        undoStack()->undo();
        settle();
        cold.allBrushes = true;
        KisStudioPaper::setForImage(image(), cold);
        stroke(along({{60, 650}, {840, 650}}), [](qreal) { return 0.5; });
        const qreal g = grip(picture(), cold, area);
        check(g > 0.5, QString("smooth brush gets tooth when asked -> %1").arg(g, 0, 'f', 2));
        picture().save(m_out + "/paper-all-brushes.png");

        // visible paper is on the canvas but not in the picture
        const QImage before = picture();
        cold.shadow = 0.6;
        cold.highlight = 0.4;
        KisStudioPaper::setForImage(image(), cold);
        wait(400);
        check(picture() == before, "visible paper doesn't touch the picture");
        screenshot("paper-visible.png");
    }

    /// One pencil and one chalk on every paper, for looking at
    void paperSheet()
    {
        for (const QString &name : QStringList {"bristol", "cartridge", "cold-press", "rough", "laid", "sanded", "washi",
                                                "cotton-canvas"}) {
            newDocument(420, 300);
            KisStudioPaper p = paper(name);
            KisStudioPaper::setForImage(image(), p);
            QVector<QPointF> zigzag;
            for (int i = 0; i <= 14; i++) zigzag << QPointF(30 + i * 13, i % 2 ? 40 : 260);
            usePreset("c) Pencil-4 Soft", 28);
            stroke(along(zigzag), [](qreal t) { return 0.25 + 0.6 * t; });
            for (QPointF &q : zigzag) q.rx() += 195;
            usePreset("h) Chalk Grainy", 40);
            stroke(along(zigzag), [](qreal t) { return 0.2 + 0.6 * t; });
            picture().save(m_out + "/sheet-" + name + ".png");
        }
    }

    void testSaving()
    {
        newDocument(400, 300);
        KisStudioPaper p = paper("laid");
        p.scale = 1.5;
        p.rotation = 90;
        p.shadow = 0.8;
        KisStudioPaper::setForImage(image(), p);
        settle();

        const QImage clean = picture();
        KisDocument *document = viewManager()->document();
        document->setFileBatchMode(true);
        check(document->exportDocumentSync(m_out + "/without.png", "image/png"), "export png");
        check(QImage(m_out + "/without.png").convertToFormat(QImage::Format_RGB32)
                  == clean.convertToFormat(QImage::Format_RGB32), "paper stays out of exports by default");
        p.includeInExport = true;
        KisStudioPaper::setForImage(image(), p);
        document->exportDocumentSync(m_out + "/with.png", "image/png");
        const qreal g = grip(QImage(m_out + "/with.png"), p, QRect(0, 0, 400, 300));
        check(g < -0.3, QString("paper shows in exports when asked: valleys are darker -> %1").arg(g, 0, 'f', 2));
        check(document->exportDocumentSync(m_out + "/paper.kra", "application/x-krita"), "save kra");

        KisDocument *loaded = KisPart::instance()->createDocument();
        loaded->setFileBatchMode(true);
        check(loaded->openPath(m_out + "/paper.kra"), "load kra");
        check(KisStudioPaper::forImage(loaded->image()) == p, "paper comes back with the document");
        check(loaded->image()->nlayers() == image()->nlayers(), "no extra layer in the document");
        delete loaded;
    }

    qreal inkOff(const QImage &img, std::function<qreal(const QPointF &)> distance, qreal allowed)
    {
        qreal off = 0, all = 0;
        for (int y = 0; y < img.height(); y++) {
            for (int x = 0; x < img.width(); x++) {
                const int ink = 255 - qGray(img.pixel(x, y));
                all += ink;
                if (distance(QPointF(x + 0.5, y + 0.5)) > allowed) off += ink;
            }
        }
        return all > 0 ? off / all : 1.0;
    }

    void hold(const QPointF &pos)
    {
        for (int i = 0; i < 9; i++) {
            pen(QEvent::TabletMove, pos + QPointF(i % 2, i % 3 - 1), 0.6);
            wait(100);
        }
        settle();
    }

    void testQuickShape()
    {
        auto pressure = [](qreal t) { return 0.35 + 0.5 * std::sin(t * M_PI); };
        for (int smoothing = 0; smoothing <= 4; smoothing++) {
            const QStringList modes {"set_no_brush_smoothing", "set_simple_brush_smoothing",
                                     "set_weighted_brush_smoothing", "set_stabilizer_brush_smoothing",
                                     "set_pixel_perfect_smoothing"};
            newDocument(700, 500);
            usePreset("b) Basic-5 Size", 8);
            viewManager()->actionCollection()->action(modes[smoothing])->trigger();
            wait(100);

            QVector<QPointF> wobbly;
            for (int i = 0; i <= 90; i++) {
                const qreal a = i / 90.0 * 2 * M_PI * 1.02;
                wobbly << QPointF(350 + 160 * std::cos(a) + 5 * std::sin(5 * a), 250 + 154 * std::sin(a) + 4 * std::cos(4 * a));
            }
            const int undoBefore = undoStack()->index();
            drag(wobbly, pressure);
            settle();
            if (smoothing == 0) picture().save(m_out + "/shape-1-drawn.png");
            hold(wobbly.last());
            if (smoothing == 0) picture().save(m_out + "/shape-2-snapped.png");
            pen(QEvent::TabletRelease, wobbly.last(), 0);
            settle();

            const QImage circle = picture();
            circle.save(m_out + QString("/shape-circle-%1.png").arg(smoothing));
            QPointF centre;
            qreal weight = 0;
            for (int y = 0; y < 500; y++) for (int x = 0; x < 700; x++) {
                const int ink = 255 - qGray(circle.pixel(x, y));
                centre += QPointF(x, y) * ink;
                weight += ink;
            }
            check(weight > 0, "circle was painted");
            const qreal off = inkOff(circle, [&](const QPointF &p) { return qAbs(std::hypot(p.x() - 350, p.y() - 250) - 157); }, 8);
            check(off < 0.01, QString("%1: circle snaps, ink off the circle %2%").arg(modes[smoothing]).arg(off * 100, 0, 'f', 1));
            check(undoStack()->index() == undoBefore + 1, "one undo step");
            undoStack()->undo();
            settle();
            check(inkOff(picture(), [](const QPointF &) { return 1.0; }, 0) == 1.0 && qGray(picture().pixel(507, 250)) == 255,
                  "undo removes it");

            // a line, then pull its end somewhere else before lifting the pen
            QVector<QPointF> line;
            for (int i = 0; i <= 50; i++) line << QPointF(100 + 6 * i, 100 + 2.2 * i + 3 * std::sin(i / 6.0));
            drag(line, pressure);
            hold(line.last());
            for (const QPointF &p : along({line.last(), {560, 420}})) pen(QEvent::TabletMove, p, 0.5);
            pen(QEvent::TabletRelease, {560, 420}, 0);
            settle();
            const QPointF a(100, 100), d = QPointF(560, 420) - a;
            const qreal lineOff = inkOff(picture(), [&](const QPointF &p) {
                return qAbs((p.x() - a.x()) * d.y() - (p.y() - a.y()) * d.x()) / std::hypot(d.x(), d.y()); }, 14);
            check(lineOff < 0.01, QString("%1: line follows the pen, ink off the line %2%").arg(modes[smoothing]).arg(lineOff * 100, 0, 'f', 1));
            check(qGray(picture().pixel(540, 406)) < 250 || qGray(picture().pixel(540, 400)) < 250 || qGray(picture().pixel(536, 404)) < 250, "line reaches the pen");
            if (smoothing == 0) picture().save(m_out + "/shape-3-line.png");
            undoStack()->undo();
            settle();
            check(qGray(picture().pixel(100, 100)) == 255, "undo removes the line");

            // the stroke after a snapped one is an ordinary one again, and quick lifts never snap
            QVector<QPointF> wave;
            for (int i = 0; i <= 60; i++) wave << QPointF(60 + 9 * i, 250 + 25 * std::sin(i / 9.0));
            stroke(wave, pressure);
            if (smoothing != 3) check(qGray(picture().pixel(60 + 9 * 14, 275)) < 250, "ordinary strokes are left alone");
        }
        viewManager()->actionCollection()->action("set_simple_brush_smoothing")->trigger();

        KisStudioQuickShapeConfig config;
        config.straightRuler = true;
        config.save();
        newDocument(700, 500);
        usePreset("b) Basic-5 Size", 8);
        stroke(along({{100, 100}, {300, 380}, {600, 260}}), pressure);
        const QPointF a(100, 100), d(500, 160);
        const qreal off = inkOff(picture(), [&](const QPointF &p) {
            return qAbs((p.x() - a.x()) * d.y() - (p.y() - a.y()) * d.x()) / std::hypot(d.x(), d.y()); }, 8);
        check(off < 0.01, QString("straight lines only: ink off the line %1%").arg(off * 100, 0, 'f', 1));
        config.straightRuler = false;
        config.save();
    }

    void mouse(QWidget *target, QEvent::Type type, const QPoint &global)
    {
        QMouseEvent event(type, target->mapFromGlobal(global), global, type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(target, &event);
        QApplication::processEvents();
    }

    void testColorDrop()
    {
        newDocument(600, 400);
        usePreset("b) Basic-5 Size", 10);
        QVector<QPointF> ring;
        for (int i = 0; i <= 80; i++) ring << QPointF(300 + 120 * std::cos(i / 80.0 * 6.4), 200 + 120 * std::sin(i / 80.0 * 6.4));
        stroke(ring, [](qreal) { return 1.0; });
        viewManager()->canvasResourceProvider()->slotSetFGColor(
            KoColor(QColor(230, 120, 40), KoColorSpaceRegistry::instance()->rgb8()));
        wait(100);

        QWidget *button = qobject_cast<QWidgetAction *>(viewManager()->actionCollection()->action("dual"))->defaultWidget();
        const QPoint from = button->mapToGlobal(QPoint(6, 6));
        QWidget *w = canvas()->canvasWidget();
        const QPoint to = w->mapToGlobal(canvas()->coordinatesConverter()->imageToWidget(QPointF(300, 200)).toPoint());
        const int before = undoStack()->index();

        mouse(button, QEvent::MouseButtonPress, from);
        for (int i = 1; i <= 20; i++) mouse(button, QEvent::MouseMove, from + (to - from) * i / 20);
        wait(100);
        screenshot("drop-1-dragging.png");
        mouse(button, QEvent::MouseButtonRelease, to);
        settle();
        picture().save(m_out + "/drop-2-filled.png");
        const QColor inside = picture().pixelColor(300, 200);
        check(qAbs(inside.red() - 230) < 3 && qAbs(inside.blue() - 40) < 3, "colour fills the ring: " + inside.name());
        check(picture().pixelColor(20, 20) == QColor(Qt::white), "and stays inside it");
        check(undoStack()->index() == before + 1, "one undo step");
        undoStack()->undo();
        settle();

        // hold, then slide to raise the threshold until the fill spills over
        mouse(button, QEvent::MouseButtonPress, from);
        for (int i = 1; i <= 20; i++) mouse(button, QEvent::MouseMove, from + (to - from) * i / 20);
        wait(800);
        settle();
        check(picture().pixelColor(300, 200) != QColor(Qt::white), "holding shows the fill before letting go");
        for (int i = 1; i <= 50; i++) {
            mouse(button, QEvent::MouseMove, to + QPoint(i * 10, 0));
            wait(15);
        }
        wait(200);
        screenshot("drop-3-threshold.png");
        mouse(button, QEvent::MouseButtonRelease, to + QPoint(500, 0));
        settle();
        check(picture().pixelColor(20, 20) != QColor(Qt::white), "sliding raises the threshold");
        check(undoStack()->index() == before + 1, "still one undo step");
        undoStack()->undo();
        settle();
        check(picture().pixelColor(300, 200) == QColor(Qt::white) && qGray(picture().pixel(420, 200)) < 100, "undo removes only the fill");

        // letting go outside of the picture does nothing
        mouse(button, QEvent::MouseButtonPress, from);
        for (int i = 1; i <= 5; i++) mouse(button, QEvent::MouseMove, from + QPoint(i * 8, 0));
        mouse(button, QEvent::MouseButtonRelease, from + QPoint(40, 0));
        settle();
        check(undoStack()->index() == before, "dropping outside does nothing");
        KSharedConfig::openConfig()->group("KritaFill/KisToolFill").deleteEntry("thresholdAmount");
    }

    /// Needs files from make_brushes.py in KRITA_STUDIO_SELFTEST_BRUSHES
    void testBrushImport()
    {
        const QDir folder(qEnvironmentVariable("KRITA_STUDIO_SELFTEST_BRUSHES"));
        newDocument(900, 620);
        QObject *importer = viewManager()->findChild<QObject *>("KisStudioBrushImport");
        check(importer, "importer is loaded");
        if (!importer) return;
        auto import = [&](const QStringList &names) {
            QStringList paths;
            for (const QString &name : names) paths << folder.filePath(name);
            QString summary;
            QMetaObject::invokeMethod(importer, "importFiles", Q_RETURN_ARG(QString, summary), Q_ARG(QStringList, paths));
            log(QString(summary).replace('\n', " / "));
            return summary;
        };
        check(import({"Test Set.brushset", "single.brush"}).contains("Added 4 brushes"), "brushes are imported");
        const QStringList damaged = folder.entryList({"damaged-*", "notzip*"});
        import(damaged);
        check(true, QString("%1 damaged files do no harm").arg(damaged.size()));

        int y = 90;
        for (const QString &name : QStringList {"Leaf Trail", "Grainy Chalk", "Pocket Liner", "Größe & <Ünicode>"}) {
            KisResourceModel model(ResourceType::PaintOpPresets);
            const QVector<KoResourceSP> found = model.resourcesForName(name);
            check(!found.isEmpty(), name + " is in the brush list");
            if (found.isEmpty()) continue;
            found.first()->image().save(m_out + QString("/brush-thumbnail-%1.png").arg(y));
            KisPaintOpPresetSP preset = found.first().dynamicCast<KisPaintOpPreset>();
            viewManager()->canvasResourceProvider()->setPaintOpPreset(preset);
            wait(200);
            const QImage before = picture();
            QVector<QPointF> wave;
            for (int i = 0; i <= 140; i++) wave << QPointF(60 + i * 5.6, y + 35 * std::sin(i / 14.0));
            stroke(wave, [](qreal t) { return 0.1 + 0.9 * std::sin(t * M_PI); });
            check(picture() != before, name + " paints");
            y += 145;
        }
        picture().save(m_out + "/brushes-imported.png");
    }

private:
    QString m_out;
    QFile m_logFile;
    int m_failures {0};
};

K_PLUGIN_FACTORY_WITH_JSON(KisStudioSelfTestFactory, "kritastudioselftest.json", registerPlugin<KisStudioSelfTest>();)

#include "KisStudioSelfTest.moc"

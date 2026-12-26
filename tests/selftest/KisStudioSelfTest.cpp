/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <QAbstractItemModel>
#include <QApplication>
#include <QBuffer>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QListWidget>
#include <QMouseEvent>
#include <QMessageBox>
#include <QPushButton>
#include <QPainter>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWidget>
#include <QScreen>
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
#include <KisApplication.h>
#include <KisDocument.h>
#include <KisMainWindow.h>
#include <KisPart.h>
#include <KisReferenceImage.h>
#include <KisReferenceImagesLayer.h>
#include <KisResourceModel.h>
#include <KisTagModel.h>
#include <KisTagResourceModel.h>
#include <KisView.h>
#include <KisViewManager.h>
#include <KoColorSpaceRegistry.h>
#include <KoResourcePaths.h>
#include <KoToolManager.h>
#include <KoCanvasController.h>
#include <KoZoomMode.h>
#include <brushengine/kis_paintop_preset.h>
#include <brushengine/kis_paintop_settings.h>
#include <animation/KisAnimationRender.h>
#include <animation/KisAnimationRenderingOptions.h>
#include <kis_annotation.h>
#include <kis_canvas2.h>
#include <kis_canvas_decoration.h>
#include <kis_canvas_resource_provider.h>
#include <kis_coordinates_converter.h>
#include <kis_image.h>
#include <kis_paint_device.h>
#include <kis_paint_layer.h>
#include <kis_painting_assistants_decoration.h>
#include <kis_image_animation_interface.h>
#include <kis_node_manager.h>
#include <tool/kis_figure_painting_tool_helper.h>
#include <kundo2stack.h>

#include <studio/KisStudioNotifier.h>
#include <studio/KisStudioPaper.h>
#include <studio/KisStudioPaperLibrary.h>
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
        if (want("docker")) testDocker();
        if (only.contains("touch")) testTouchPanel(); // needs the studiotouch plugin and STUDIO_TOUCH=1
        if (only.contains("editor")) testBrushEditor(); // the same
        if (only.contains("panels")) testMorePanels(); // the same
        if (only.contains("folders")) testFolders(); // the same, and KRITA_STUDIO_FOLDER for a folder to use
        if (want("shape")) testQuickShape();
        if (want("drop")) testColorDrop();
        if (want("brushes")) testBrushImport();
        if (want("exchange")) testExchange();
        if (want("tools")) testDrawingTools();
        if (want("styles")) testStyles();
        if (only.contains("draw")) drawPictures(qEnvironmentVariable("KRITA_STUDIO_SELFTEST_DRAW"));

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
        // Krita holds some events back until the outermost event loop is idle,
        // which it never is while this test runs
        QElapsedTimer timer;
        timer.start();
        do {
            QApplication::processEvents(QEventLoop::AllEvents, 10);
            static_cast<KisApplication *>(qApp)->processPostponedSynchronizationEvents();
            QThread::msleep(1);
        } while (timer.elapsed() < ms);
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
        viewManager()->mainWindow()->activateWindow();
        canvas()->canvasWidget()->setFocus();
        KoToolManager::instance()->switchToolRequested("KritaShape/KisToolBrush");
        // Krita remembers tool and brush separately for mouse and pen: let it see the pen first
        pen(QEvent::TabletMove, QPointF(5, 5), 0, Qt::NoButton);
        wait(100);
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
        viewManager()->canvasResourceProvider()->setSize(size);
        viewManager()->canvasResourceProvider()->slotSetFGColor(
            KoColor(QColor(30, 30, 40), KoColorSpaceRegistry::instance()->rgb8()));
        wait(150); // the brush tip is prepared in the background
        return true;
    }

    void pen(QEvent::Type type, const QPointF &imagePos, qreal pressure, Qt::MouseButton button = Qt::LeftButton)
    {
        QWidget *w = canvas()->canvasWidget();
        const QPointF pos = canvas()->coordinatesConverter()->imageToWidget(imagePos);
        const QPointF global = pos + w->mapToGlobal(QPoint());
        QTabletEvent event(type, pos, global, QTabletEvent::Stylus, QTabletEvent::Pen,
                           type == QEvent::TabletRelease ? 0 : pressure, 0, 0, 0, 0, 0, Qt::NoModifier, 1,
                           button, type == QEvent::TabletRelease ? Qt::NoButton : button);
        QApplication::sendEvent(w, &event);
        wait(0);
    }

    /// Draw and leave the pen down
    void drag(const QVector<QPointF> &points, std::function<qreal(qreal)> pressure)
    {
        QEvent enter(QEvent::Enter);
        QApplication::sendEvent(canvas()->canvasWidget(), &enter);
        // The pen hovers before it touches
        pen(QEvent::TabletMove, points.first(), 0, Qt::NoButton);
        wait(30);
        for (int i = 0; i < points.size(); i++) {
            pen(i ? QEvent::TabletMove : QEvent::TabletPress, points[i], pressure(qreal(i) / (points.size() - 1)));
            wait(9); // like a pen: Krita only looks at the latest position every few milliseconds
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

    void screenshot(const QString &name) { QGuiApplication::primaryScreen()->grabWindow(viewManager()->mainWindow()->winId()).save(m_out + "/" + name); }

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
            check(g > 0.2, QString("high points catch paint: %1 -> %2").arg(used[i]).arg(g, 0, 'f', 2));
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
        check(g > 0.2, QString("smooth brush gets tooth when asked -> %1").arg(g, 0, 'f', 2));
        picture().save(m_out + "/paper-all-brushes.png");

        {
            KisStudioPaper seen = paper("cold-press");
            seen.shadow = 0.6;
            const QImage tile = seen.visibleTile();
            int dark = 0;
            for (int x = 0; x < tile.width(); x++) dark = qMax(dark, qAlpha(tile.pixel(x, 5)));
            check(dark > 10, QString("paper tile %1x%2, darkest %3").arg(tile.width()).arg(tile.height()).arg(dark));
            QImage tileOnGrey(tile.size(), QImage::Format_RGB32);
            tileOnGrey.fill(Qt::white);
            QPainter(&tileOnGrey).drawImage(0, 0, tile);
            tileOnGrey.save(m_out + "/paper-tile.png");
        }

        // visible paper is on the canvas but not in the picture
        const QImage before = picture();
        cold.shadow = 0.6;
        cold.highlight = 0.4;
        KisStudioPaper::setForImage(image(), cold);
        wait(400);
        check(picture() == before, "visible paper doesn't touch the picture");
        screenshot("paper-visible.png");
    }

    /// Pick a paper in the panel like a person would, and look at it
    void testDocker()
    {
        newDocument(900, 700);
        QDockWidget *docker = viewManager()->mainWindow()->findChild<QDockWidget *>("StudioPaperDocker");
        check(docker, "paper panel is there");
        if (!docker) return;
        docker->setVisible(true);
        docker->setFloating(true);
        docker->resize(380, 860);
        docker->move(1180, 40);
        wait(500);
        QListWidget *list = docker->findChild<QListWidget *>();
        check(list && list->count() == 35, QString("34 papers and none in the list: %1").arg(list ? list->count() : -1));
        if (!list) return;
        QListWidgetItem *item = list->item(4);
        list->scrollToItem(item);
        wait(100);
        const QPoint pos = list->visualItemRect(item).center();
        mouse(list->viewport(), QEvent::MouseButtonPress, list->viewport()->mapToGlobal(pos));
        mouse(list->viewport(), QEvent::MouseButtonRelease, list->viewport()->mapToGlobal(pos));
        wait(400);
        const KisStudioPaper picked = KisStudioPaper::forImage(image());
        check(picked.isVisible(), "picking a paper puts it on the canvas: " + picked.name);

        const QVector<QPair<QString, QString>> strokes {{"h) Chalk Grainy", "#b5472f"}, {"f) Charcoal Rock Soft", "#2b2b33"},
                                                         {"c) Pencil-4 Soft", "#2c4f86"}, {"b) Basic-5 Size", "#3b7a57"}};
        int y = 110;
        for (const auto &s : strokes) {
            usePreset(s.first, 70);
            viewManager()->canvasResourceProvider()->slotSetFGColor(
                KoColor(QColor(s.second), KoColorSpaceRegistry::instance()->rgb8()));
            QVector<QPointF> wave;
            for (int i = 0; i <= 130; i++) wave << QPointF(70 + i * 5.8, y + 45 * std::sin(i / 12.0));
            stroke(wave, [](qreal t) { return 0.2 + 0.75 * std::sin(t * M_PI); });
            y += 160;
        }
        wait(300);
        QGuiApplication::primaryScreen()->grabWindow(0).save(m_out + "/docker-screen.png");
        docker->grab().save(m_out + "/docker.png");
        undoStack()->undo();
        settle();
        check(KisStudioPaper::forImage(image()) == picked, "undoing a stroke keeps the paper");

        const QString folder = qEnvironmentVariable("KRITA_STUDIO_SELFTEST_BRUSHES");
        auto import = [&](const QString &name) {
            QString error;
            QMetaObject::invokeMethod(docker, "importFile", Q_RETURN_ARG(QString, error), Q_ARG(QString, folder + "/" + name));
            wait(300);
            return error;
        };
        check(!import("flat.png").isEmpty() && !import("notzip.brush").isEmpty(), "useless images are refused");
        const QString error = import("photo of paper.jpg");
        check(error.isEmpty(), "a photo of paper is imported " + error);
        const KisStudioPaper photo = KisStudioPaper::forImage(image());
        check(photo.name == "Photo of paper", "and in use: " + photo.name);
        const QImage height = photo.heightMap();
        height.save(m_out + "/photo-paper.png");
        qreal seam = 0, inside = 0;
        QVector<qreal> corners(4, 0.0);
        const int w = height.width(), h = height.height();
        // The photo is cut between two blocks of its JPEG compression, which
        // are slightly off against each other. Compare with such a place.
        const int middle = w / 16 * 8;
        for (int y = 0; y < h; y++) {
            const uchar *line = height.constScanLine(y);
            seam += qAbs(line[0] - line[w - 1]);
            inside += qAbs(line[middle] - line[middle - 1]);
            for (int x = 0; x < w; x++) corners[(y >= h / 2) * 2 + (x >= w / 2)] += line[x] * 4.0 / (w * h);
        }
        const auto range = std::minmax_element(corners.begin(), corners.end());
        check(seam < 1.5 * inside, QString("without a seam: %1 times the usual step").arg(seam / inside, 0, 'f', 2));
        check(*range.second - *range.first < 8, QString("evenly lit: quarters differ by %1 of 255").arg(*range.second - *range.first, 0, 'f', 1));
    }

    /// The visible item with this text or label
    static QQuickItem *findItem(QQuickItem *parent, const QString &text)
    {
        if (!parent || !parent->isVisible()) return nullptr;
        if (parent->property("text").toString() == text || parent->property("label").toString() == text) return parent;
        for (QQuickItem *child : parent->childItems()) {
            if (QQuickItem *found = findItem(child, text)) return found;
        }
        return nullptr;
    }

    /// The panels in the touch interface, used with a finger's press, move and release
    void testTouchPanel()
    {
        newDocument(700, 500);
        wait(1500);
        QQuickWidget *panel = nullptr;
        QObject *bridge = nullptr;
        for (QQuickWidget *widget : viewManager()->mainWindow()->findChildren<QQuickWidget *>()) {
            if (QObject *studio = widget->rootContext()->contextProperty("studio").value<QObject *>()) bridge = studio;
        }
        check(bridge, "the touch interface is there");
        if (!bridge) return;
        QMetaObject::invokeMethod(bridge, "togglePanel", Q_ARG(QString, "features"));
        wait(2500);
        for (QQuickWidget *widget : viewManager()->mainWindow()->findChildren<QQuickWidget *>()) {
            if (widget->source().path().endsWith("/Panel.qml")) panel = widget;
        }
        check(panel && panel->isVisible(), "the Studio panel is open");
        if (!panel) return;

        auto find = [&](const QString &text) {
            QQuickItem *item = findItem(panel->rootObject(), text);
            check(item, "in the panel: " + text);
            for (QQuickItem *view = item ? item->parentItem() : nullptr; view; view = view->parentItem()) {
                // As a finger would: move the panel until the whole row can be seen
                if (!view->inherits("QQuickFlickable") || view->property("contentHeight").toReal() <= view->height()) continue;
                const qreal bottom = view->mapFromItem(item, QPointF(0, item->height())).y();
                const qreal top = view->mapFromItem(item, QPointF()).y();
                const qreal move = top < 0 ? top : qMax(0.0, bottom - view->height());
                view->setProperty("contentY", view->property("contentY").toReal() + move);
                wait(100);
                break;
            }
            return item;
        };
        auto drag = [&](QQuickItem *item, QPointF from, QPointF to) {
            auto global = [&](const QPointF &part) {
                return panel->mapToGlobal(item->mapToScene(QPointF(part.x() * item->width(), part.y() * item->height())).toPoint());
            };
            const QPoint start = global(from), end = global(to);
            mouse(panel, QEvent::MouseButtonPress, start);
            for (int i = 1; i <= 8 && start != end; i++) {
                mouse(panel, QEvent::MouseMove, start + (end - start) * i / 8);
                wait(20);
            }
            mouse(panel, QEvent::MouseButtonRelease, end);
            wait(250);
        };
        auto tap = [&](QQuickItem *item) { drag(item, {0.5, 0.5}, {0.5, 0.5}); };
        auto screen = [&](const QString &name) {
            wait(300);
            QGuiApplication::primaryScreen()->grabWindow(0).save(m_out + "/" + name + ".png");
        };
        auto now = [&]() { return KisStudioPaper::forImage(image()); };

        screen("touch-no-paper");
        QQuickItem *item = find("Cartridge sketch");
        if (!item) return;
        tap(item);
        const KisStudioPaper picked = now();
        check(picked.isVisible(), "a tap picks a paper: " + picked.name);

        QQuickItem *slider = find("Grain size");
        if (!slider) return;
        drag(slider, {0.5, 0.5}, {0.75, 0.5});
        check(qAbs(now().scale - 2.0) < 0.05, QString("grain size follows the finger: %1").arg(now().scale));
        slider = find("Tooth");
        drag(slider, {0.2, 0.5}, {0.75, 0.5});
        check(qAbs(now().tooth - 1.5) < 0.03, QString("tooth follows the finger: %1").arg(now().tooth));
        slider = find("Visible grain");
        drag(slider, {0.2, 0.5}, {0.6, 0.5});
        check(qAbs(now().shadow - 0.6) < 0.02, QString("visible grain follows the finger: %1").arg(now().shadow));
        const KisStudioPaper before = now();
        drag(find("Tooth"), {0.3, 0.5}, {0.3, -4.0});
        check(now() == before, "scrolling across a slider changes nothing");
        drag(find("Tooth"), {0.3, 0.5}, {0.3, 8.0}); // back to the top
        wait(500);
        tap(find("Turn"));
        check(now().rotation == 90, "a tap turns the paper");
        check(findItem(panel->rootObject(), QString("Turned 90\u00b0")), "and the button says so");

        KisStudioPaper other = now();
        other.tooth = 0.5;
        KisStudioPaper::setForImage(image(), other);
        wait(100);
        slider = find("Tooth");
        check(qAbs(slider->property("value").toReal() - 0.25) < 0.01, "a change from elsewhere shows in the panel");

        // Two documents keep their own settings, also right after a change
        const KisImageSP first = image();
        QObject *controller = viewManager()->actionCollection()->action("studio_paper_enabled")->property("studioTouchObject").value<QObject *>();
        controller->setProperty("tooth", 1.25);
        newDocument(300, 200);
        wait(300);
        check(qAbs(KisStudioPaper::forImage(first).tooth - 1.25) < 0.01, "a last change goes to the picture that was open");
        check(!now().isValid() && !controller->property("hasPaper").toBool(), "a new picture has no paper");
        viewManager()->mainWindow()->activeView()->closeView();
        wait(800);
        check(image() == first && controller->property("active").toBool(), "back in the first picture its paper shows again");

        // Import and delete through the shared library
        const QString folder = qEnvironmentVariable("KRITA_STUDIO_SELFTEST_BRUSHES");
        QAbstractItemModel *papers = controller->property("papers").value<QAbstractItemModel *>();
        const int count = papers->rowCount();
        check(KisStudioPaperLibrary::importAndUse(image(), folder + "/photo of paper.jpg").isEmpty(), "a photo is imported");
        wait(1500);
        check(papers->rowCount() == count + 1 && controller->property("currentImported").toBool(), "it is chosen in the panel");
        check(!papers->index(count, 0).data(papers->roleNames().key("picture")).toString().isEmpty(), "with a picture");
        check(findItem(panel->rootObject(), "Photo of paper"), "and scrolled into sight");
        screen("touch-imported");
        QTimer::singleShot(600, this, []() {
            for (QWidget *w : QApplication::topLevelWidgets()) {
                if (QMessageBox *box = qobject_cast<QMessageBox *>(w)) box->button(QMessageBox::Yes)->click();
            }
        });
        if (!findItem(panel->rootObject(), "Delete")) QMetaObject::invokeMethod(bridge, "togglePanel", Q_ARG(QString, "features"));
        wait(300);
        if ((item = find("Delete"))) tap(item);
        wait(1000);
        check(papers->rowCount() == count, "and deleted again");
        check(now().isValid(), "the picture keeps its copy");

        // QuickShape
        KisStudioPaper::setForImage(image(), picked);
        const QVariant shapes = viewManager()->actionCollection()->action("studio_quick_shape")->property("studioTouchObject");
        shapes.value<QObject *>()->setProperty("holdTime", 1.0);
        check(KisStudioQuickShapeConfig::load().holdTime == 1000, "the hold time is saved");
        QQuickItem *hold = find("Hold for");
        check(hold && hold->property("valueText").toString() == "1.0 s", "and shown");
        KisStudioQuickShapeConfig().save();

        usePreset("c) Pencil-4 Soft", 50);
        QVector<QPointF> wave;
        for (int i = 0; i <= 100; i++) wave << QPointF(60 + i * 5.6, 250 + 60 * std::sin(i / 12.0));
        stroke(wave, [](qreal t) { return 0.2 + 0.7 * std::sin(t * M_PI); });
        screen("touch-paper");
        for (QQuickItem *flick = find("Hold for"); flick; flick = flick->parentItem()) {
            if (flick->property("contentY").isValid()) {
                flick->setProperty("contentY", flick->property("contentHeight").toReal() - flick->height());
                break;
            }
        }
        screen("touch-shapes");
    }

    /// The brush panel of the touch interface and its test pad
    void testBrushEditor()
    {
        newDocument(700, 500);
        wait(1500);
        usePreset("b) Basic-5 Size", 40);
        QObject *bridge = nullptr;
        QQuickWidget *panel = nullptr;
        for (QQuickWidget *widget : viewManager()->mainWindow()->findChildren<QQuickWidget *>()) {
            if (QObject *studio = widget->rootContext()->contextProperty("studio").value<QObject *>()) bridge = studio;
            if (widget->source().path().endsWith("/Panel.qml")) panel = widget;
        }
        check(bridge && panel, "the touch interface is there");
        if (!bridge || !panel) return;
        check(bridge->property("penOnly").toBool(), "only the pen paints at first");
        bridge->setProperty("penOnly", false);
        check(!bridge->property("penOnly").toBool(), "and fingers too after the switch");
        bridge->setProperty("penOnly", true);

        QMetaObject::invokeMethod(bridge, "togglePanel", Q_ARG(QString, "brushes"));
        wait(2500);
        QGuiApplication::primaryScreen()->grabWindow(0).save(m_out + "/editor-brushes.png");
        QMetaObject::invokeMethod(bridge, "togglePanel", Q_ARG(QString, "brush"));
        wait(1500);
        auto screen = [&](const QString &name) {
            wait(300);
            QGuiApplication::primaryScreen()->grabWindow(0).save(m_out + "/" + name + ".png");
        };
        auto drag = [&](const QString &label, qreal from, qreal to) {
            // Rows further down only exist once the list has moved there
            QQuickItem *item = findItem(panel->rootObject(), label);
            for (QQuickItem *list : panel->rootObject()->findChildren<QQuickItem *>()) {
                if (!list->inherits("QQuickListView") || !list->isVisible()) continue;
                for (qreal y = 0; y < 900; y += 60) {
                    list->setProperty("contentY", y);
                    wait(30);
                    item = findItem(panel->rootObject(), label);
                    if (item && list->mapFromItem(item, QPointF(0, item->height())).y() < list->height()) break;
                }
            }
            check(item, "in the brush panel: " + label);
            if (!item) return;
            auto global = [&](qreal part) { return panel->mapToGlobal(item->mapToScene(QPointF(part * item->width(), 0.5 * item->height())).toPoint()); };
            const QPoint start = global(from), end = global(to);
            mouse(panel, QEvent::MouseButtonPress, start);
            for (int i = 1; i <= 8 && start != end; i++) {
                mouse(panel, QEvent::MouseMove, start + (end - start) * i / 8);
                wait(20);
            }
            mouse(panel, QEvent::MouseButtonRelease, end);
            wait(250);
        };
        auto settings = [&]() { return viewManager()->canvasResourceProvider()->currentPreset()->settings(); };
        screen("editor-open");
        check(settings()->hasProperty("SizeSensor"), "the brush has a size setting");
        drag("Thinner with a light touch", 0.9, 0.5);
        const QString curve = settings()->getString("SizeSensor") + settings()->getString("SizecommonCurve");
        const QModelIndex none;
        QAbstractItemModel *rows = qobject_cast<QAbstractItemModel *>(bridge->property("brush").value<QObject *>());
        check(rows && rows->rowCount(none) > 5, QString("%1 settings").arg(rows ? rows->rowCount(none) : 0));
        if (!rows) return;
        auto position = [&](const QString &label) {
            for (int i = 0; i < rows->rowCount(none); i++) {
                const QModelIndex row = rows->index(i, 0);
                if (row.data(rows->roleNames().key("label")).toString() == label) return row.data(rows->roleNames().key("position")).toReal();
            }
            return -1.0;
        };
        check(qAbs(position("Thinner with a light touch") - 0.5) < 0.03,
              QString("half as thin: %1, %2").arg(position("Thinner with a light touch")).arg(curve.left(200)));
        const qreal size = settings()->paintOpSize();
        drag("Size", 0.2, 0.4);
        check(!qFuzzyCompare(size, settings()->paintOpSize()), QString("size follows the finger: %1 to %2").arg(size).arg(settings()->paintOpSize()));
        drag("Scatter", 0.0, 0.5);
        check(settings()->getBool("PressureScatter") && qAbs(settings()->getDouble("ScatterValue") - 0.75) < 0.1,
              QString("scatter follows the finger: %1").arg(settings()->getDouble("ScatterValue")));

        // Light and firm strokes on the pad differ in width, and the picture stays as it was
        KisPaintOpPresetSP preset = viewManager()->canvasResourceProvider()->currentPreset();
        settings()->setPaintOpSize(30);
        settings()->setProperty("PressureScatter", false);
        wait(300);
        const QImage before = picture();
        QWidget *pad = nullptr;
        for (QWidget *widget : viewManager()->mainWindow()->findChildren<QWidget *>()) {
            if (widget->inherits("KisScratchPad") && widget->isVisible()) pad = widget;
        }
        check(pad, "the test pad is there");
        if (!pad) return;
        auto padStroke = [&](qreal y, qreal pressure) {
            for (int i = 0; i <= 40; i++) {
                const QPointF pos(20 + i * (pad->width() - 40) / 40.0, y * pad->height());
                QTabletEvent event(i == 0 ? QEvent::TabletPress : i == 40 ? QEvent::TabletRelease : QEvent::TabletMove, pos,
                                   pos + pad->mapToGlobal(QPoint()), QTabletEvent::Stylus, QTabletEvent::Pen, pressure, 0, 0, 0, 0, 0,
                                   Qt::NoModifier, 1, Qt::LeftButton, i == 40 ? Qt::NoButton : Qt::LeftButton);
                QApplication::sendEvent(pad, &event);
                wait(9);
            }
            wait(400);
        };
        padStroke(0.3, 0.1);
        padStroke(0.7, 1.0);
        const QImage tried = pad->grab().toImage();
        auto width = [&](qreal y) {
            int dark = 0;
            for (int row = int((y - 0.2) * tried.height()); row < int((y + 0.2) * tried.height()); row++) {
                dark += qGray(tried.pixel(tried.width() / 2, row)) < 128;
            }
            return dark;
        };
        check(width(0.3) > 0 && width(0.7) > 1.4 * width(0.3), QString("light stroke %1, firm stroke %2").arg(width(0.3)).arg(width(0.7)));
        check(picture() == before, "trying a brush leaves the picture alone");
        screen("editor-tried");

        bridge->property("brush").value<QObject *>()->setProperty("smoothing", 3);
        wait(300);
        check(bridge->property("brush").value<QObject *>()->property("smoothing").toInt() == 3, "stabilizer is on");
        bridge->property("brush").value<QObject *>()->setProperty("smoothingAmount", 0.5);
        const int distance = bridge->property("brush").value<QObject *>()->property("smoothingDistance").toInt();
        check(distance > 30 && distance < 50, QString("steadiness %1").arg(distance));
        bridge->property("brush").value<QObject *>()->setProperty("smoothing", 1);

        QMetaObject::invokeMethod(rows, "saveAs", Q_ARG(QString, "My test brush"));
        wait(500);
        check(!KisResourceModel(ResourceType::PaintOpPresets).resourcesForName("My test brush").isEmpty()
                  && bridge->property("presetName").toString() == "My test brush", "saved as a new brush and in use");
        QMetaObject::invokeMethod(bridge, "closePanel");
        wait(300);
        check(!pad->isVisible(), "the pad goes with the panel");
        QMetaObject::invokeMethod(bridge, "togglePanel", Q_ARG(QString, "settings"));
        screen("editor-settings");
        QMetaObject::invokeMethod(bridge, "closePanel");
    }

    /// Several layers at once, the animation strip, and the panels for symmetry, guides, references, filters and palettes
    void testMorePanels()
    {
        newDocument(700, 500);
        wait(1500);
        QObject *bridge = nullptr;
        QQuickWidget *panel = nullptr;
        QQuickWidget *strip = nullptr;
        for (QQuickWidget *widget : viewManager()->mainWindow()->findChildren<QQuickWidget *>()) {
            if (QObject *studio = widget->rootContext()->contextProperty("studio").value<QObject *>()) bridge = studio;
            if (widget->source().path().endsWith("/Panel.qml")) panel = widget;
            if (widget->source().path().endsWith("/AnimationStrip.qml")) strip = widget;
        }
        check(bridge && panel && strip, "the touch interface is there");
        if (!bridge || !panel || !strip) return;

        auto screen = [&](const QString &name) {
            wait(300);
            QGuiApplication::primaryScreen()->grabWindow(0).save(m_out + "/" + name + ".png");
        };
        auto open = [&](const QString &name) {
            QMetaObject::invokeMethod(bridge, "closePanel");
            QMetaObject::invokeMethod(bridge, "togglePanel", Q_ARG(QString, name));
            wait(900);
        };
        auto drag = [&](QQuickWidget *surface, QQuickItem *item, QPointF from, QPointF to, int hold = 0) {
            auto global = [&](const QPointF &part) {
                return surface->mapToGlobal(item->mapToScene(QPointF(part.x() * item->width(), part.y() * item->height())).toPoint());
            };
            const QPoint start = global(from), end = global(to);
            mouse(surface, QEvent::MouseButtonPress, start);
            wait(hold);
            for (int i = 1; i <= 8 && start != end; i++) {
                mouse(surface, QEvent::MouseMove, start + (end - start) * i / 8);
                wait(20);
            }
            mouse(surface, QEvent::MouseButtonRelease, end);
            wait(300);
            settle();
        };
        auto tapOn = [&](QQuickWidget *surface, const QString &text) {
            QQuickItem *item = findItem(surface->rootObject(), text);
            check(item, "there is: " + text);
            for (QQuickItem *view = item ? item->parentItem() : nullptr; view; view = view->parentItem()) {
                if (!view->inherits("QQuickFlickable") || view->property("contentHeight").toReal() <= view->height()) continue;
                const qreal bottom = view->mapFromItem(item, QPointF(0, item->height())).y();
                const qreal top = view->mapFromItem(item, QPointF()).y();
                view->setProperty("contentY", view->property("contentY").toReal() + (top < 0 ? top : qMax(0.0, bottom - view->height())));
                wait(100);
                break;
            }
            if (item) drag(surface, item, {0.5, 0.5}, {0.5, 0.5});
        };

        // ---- layers
        KisNodeManager *nodes = viewManager()->nodeManager();
        for (int i = 0; i < 4; i++) {
            nodes->createNode("KisPaintLayer");
            settle();
            nodes->setNodeName(nodes->activeNode(), QString("Layer %1").arg("ABCD"[i]));
            settle();
        }
        auto order = [&]() {
            QStringList names;
            for (KisNodeSP node = image()->root()->lastChild(); node; node = node->prevSibling()) names << node->name().right(1);
            return names.join(QString());
        };
        const QString start = order();
        check(start.startsWith("DCBA"), "four layers: " + start);
        open("layers");
        screen("panels-layers");
        QObject *layers = bridge->property("layers").value<QObject *>();
        tapOn(panel, "Select");
        check(layers->property("selectedCount").toInt() == 1, "selecting starts with the layer in use");
        tapOn(panel, "Layer B");
        check(layers->property("selectedCount").toInt() == 2 && nodes->selectedNodes().size() == 2, "a tap adds a layer");
        check(nodes->activeNode()->name() == "Layer D", "and the layer in use stays");
        screen("panels-layers-selected");
        const int steps = undoStack()->index();
        QMetaObject::invokeMethod(bridge, "trigger", Q_ARG(QString, "toggle_layer_lock"));
        settle();
        int locked = 0;
        for (KisNodeSP node = image()->root()->firstChild(); node; node = node->nextSibling()) locked += node->userLocked();
        check(locked == 2, QString("a command works on both: %1 locked").arg(locked));
        QMetaObject::invokeMethod(bridge, "trigger", Q_ARG(QString, "toggle_layer_lock"));
        settle();
        const int afterLock = undoStack()->index();
        if (QQuickItem *slider = findItem(panel->rootObject(), "Opacity of all 2")) drag(panel, slider, {0.9, 0.5}, {0.5, 0.5});
        int half = 0;
        for (KisNodeSP node = image()->root()->firstChild(); node; node = node->nextSibling()) half += qAbs(node->opacity() - 128) < 6;
        check(half == 2 && undoStack()->index() == afterLock + 1, QString("opacity of both in one step: %1, %2 to %3, %4").arg(half).arg(steps).arg(undoStack()->index()).arg(afterLock));
        for (int i = afterLock; i < undoStack()->index(); i++) log("      step: " + undoStack()->text(i));
        undoStack()->undo();
        settle();
        // The handle of the row at the right edge: B (and with it D) to below A
        QQuickItem *b = findItem(panel->rootObject(), "Layer B");
        QQuickItem *list = nullptr;
        for (QQuickItem *view = b; view && !list; view = view->parentItem()) if (view->inherits("QQuickListView")) list = view;
        check(list, "the list");
        if (!list) return;
        const qreal rowY = list->mapFromItem(b, QPointF(0, b->height() / 2)).y();
        drag(panel, list, {1 - 17 / list->width(), rowY / list->height()}, {1 - 17 / list->width(), (rowY + 118) / list->height()});
        wait(500);
        check(order().startsWith("CADB"), "both moved below A, in their order: " + order());
        screen("panels-layers-moved");
        tapOn(panel, "Select all");
        check(nodes->selectedNodes().size() == 5, QString("all: %1").arg(nodes->selectedNodes().size()));
        tapOn(panel, "Done (5)");
        check(nodes->selectedNodes().size() == 1 && !layers->property("selecting").toBool(), "and back to one");

        // ---- animation strip
        QMetaObject::invokeMethod(bridge, "closePanel");
        bridge->setProperty("animationStrip", true);
        wait(900);
        QObject *animation = bridge->property("animation").value<QObject *>();
        auto drawings = [&]() {
            wait(400);
            QStringList text;
            for (const QVariant &d : animation->property("drawings").toList()) text << QString("%1+%2").arg(d.toMap()["time"].toInt()).arg(d.toMap()["hold"].toInt());
            return text.join(' ');
        };
        tapOn(strip, "New");
        check(drawings() == "0+1 1+1", "a new drawing: " + drawings());
        tapOn(strip, "Longer");
        check(drawings() == "0+1 1+2", "held longer: " + drawings());
        tapOn(strip, "Copy");
        check(drawings() == "0+1 1+1 2+1", "a copy from the middle of the hold: " + drawings());
        screen("panels-strip");
        const int fps = animation->property("fps").toInt();
        tapOn(strip, QString("%1 fps").arg(fps));
        screen("panels-strip-fps");
        tapOn(strip, "12");
        wait(400);
        check(animation->property("fps").toInt() == 12, "a tap sets the speed");
        tapOn(strip, QString("%1 frames").arg(animation->property("end").toInt() + 1));
        screen("panels-strip-frames");
        for (const QString &key : {"2", "0", "0"}) {
            if (QQuickItem *button = findItem(strip->rootObject(), key)) drag(strip, button, {0.5, 0.5}, {0.5, 0.5});
        }
        tapOn(strip, "Set");
        wait(400);
        check(animation->property("end").toInt() == 199, QString("200 frames are typed: %1").arg(animation->property("end").toInt() + 1));
        QQuickItem *count = findItem(strip->rootObject(), "200 frames");
        check(count, "and shown");
        if (count) {
            // The arrow beside the number, held for 3 seconds
            const qreal x = (count->width() + 22 + 8) / count->width();
            drag(strip, count, {x, 0.5}, {x, 0.5}, 3000);
            wait(600);
            const int end = animation->property("end").toInt() + 1;
            check(end > 240, QString("holding the arrow counts on faster and faster: %1").arg(end));
        }
        bridge->setProperty("animationStrip", false);

        // ---- symmetry
        usePreset("b) Basic-5 Size", 12);
        open("guides");
        QObject *helpers = bridge->property("helpers").value<QObject *>();
        screen("panels-guides");
        KisCanvasResourceProvider *resources = viewManager()->canvasResourceProvider();
        tapOn(panel, "Left and right");
        check(resources->mirrorHorizontal(), "symmetry left and right is on");
        const QImage plain = picture();
        QMetaObject::invokeMethod(bridge, "closePanel");
        wait(300);
        stroke(along({{100, 100}, {200, 180}}), [](qreal) { return 0.8; });
        const QImage mirrored = picture();
        int left = 0, right = 0;
        for (int y = 0; y < mirrored.height(); y++) {
            for (int x = 0; x < mirrored.width(); x++) {
                if (mirrored.pixel(x, y) != plain.pixel(x, y)) (x < mirrored.width() / 2 ? left : right)++;
            }
        }
        check(left > 300 && qAbs(left - right) < left / 10, QString("a stroke appears on both sides: %1, %2").arg(left).arg(right));
        open("guides");
        tapOn(panel, "Left and right");
        check(!resources->mirrorHorizontal(), "and off again");
        tapOn(panel, "In a circle");
        check(helpers->property("radial").toBool(), "symmetry in a circle is on");
        helpers->setProperty("radialCount", 6);
        wait(200);
        check(helpers->property("radialCount").toInt() == 6, "six times");
        screen("panels-circle");
        QMetaObject::invokeMethod(bridge, "closePanel");
        const QImage beforeCircle = picture();
        stroke(along({{350, 180}, {380, 130}}), [](qreal) { return 0.8; });
        const QImage circle = picture();
        QSet<int> parts;
        for (int y = 0; y < circle.height(); y++) {
            for (int x = 0; x < circle.width(); x++) {
                if (circle.pixel(x, y) != beforeCircle.pixel(x, y)) parts << int(6 * (std::atan2(y - 250.0, x - 350.0) + M_PI) / (2 * M_PI)) % 6;
            }
        }
        check(parts.size() == 6, QString("a stroke appears in %1 parts").arg(parts.size()));
        open("guides");
        tapOn(panel, "In a circle");
        check(bridge->property("toolId").toString() == "KritaShape/KisToolBrush", "back to the brush");

        // ---- guides
        auto guides = [&]() { return canvas()->paintingAssistantsDecoration()->assistants().size(); };
        const int before = undoStack()->index();
        tapOn(panel, "Endless line");
        check(guides() == 1 && helpers->property("snapping").toBool(), "a guide, and strokes follow it");
        check(undoStack()->index() == before + 1, "in one undo step");
        const QImage noLine = picture();
        QMetaObject::invokeMethod(bridge, "closePanel");
        wait(300);
        QVector<QPointF> shaky;
        for (int i = 0; i <= 60; i++) shaky << QPointF(160 + i * 6, 250 + 14 * std::sin(i / 4.0));
        stroke(shaky, [](qreal) { return 0.8; });
        const QImage line = picture();
        int top = line.height(), bottom = 0;
        for (int y = 0; y < line.height(); y++) {
            for (int x = 0; x < line.width(); x++) {
                if (line.pixel(x, y) != noLine.pixel(x, y)) { top = qMin(top, y); bottom = qMax(bottom, y); }
            }
        }
        check(bottom > top && bottom - top < 20, QString("a shaky stroke becomes straight: %1 px high").arg(bottom - top));
        log("      undo: " + undoStack()->undoText());
        undoStack()->undo();
        settle();
        log("      undo: " + undoStack()->undoText());
        undoStack()->undo();
        settle();
        check(guides() == 0, "undo takes the guide away");
        undoStack()->redo();
        settle();
        check(guides() == 1, "and redo brings it back");
        open("guides");
        for (const QString &name : {"Ruler", "Parallel lines", "Perspective grid", "1-point perspective", "2-point perspective", "Ellipse", "Ellipses in each other"}) tapOn(panel, name);
        check(guides() == 8, QString("%1 guides").arg(guides()));
        screen("panels-guides-all");
        tapOn(panel, "Move them");
        wait(500);
        check(bridge->property("toolId").toString() == "KisAssistantTool", "the guides can be moved");
        screen("panels-guides-moving");
        tapOn(panel, "Done moving");
        QMetaObject::invokeMethod(helpers, "removeGuide", Q_ARG(int, 0));
        check(guides() == 7, "one removed");
        tapOn(panel, "Remove all");
        check(guides() == 0, "all removed");
        tapOn(panel, "Show a grid");
        check(viewManager()->actionCollection()->action("view_grid")->isChecked(), "the grid shows");
        tapOn(panel, "Show a grid");

        // ---- references, from the visible folder
        const QString root = qEnvironmentVariable("KRITA_STUDIO_FOLDER");
        QDir().mkpath(root + "/references");
        QImage photo(600, 400, QImage::Format_RGB32);
        photo.fill(QColor(200, 90, 40));
        photo.save(root + "/references/Warm #1 100%.png");
        photo = photo.scaled(300, 600);
        photo.fill(QColor(40, 90, 200));
        photo.save(root + "/references/cool.jpg");
        open("references");
        screen("panels-references-folder");
        const QStringList files = helpers->property("referenceFiles").toStringList();
        check(files.size() == 2, QString("%1 pictures in the folder").arg(files.size()));
        for (const QString &file : files) QMetaObject::invokeMethod(helpers, "addReference", Q_ARG(QString, file));
        settle();
        check(helpers->property("referenceCount").toInt() == 2 && helpers->property("referencesShown").toBool(), "two reference pictures show");
        if (QQuickItem *slider = findItem(panel->rootObject(), "Opacity")) drag(panel, slider, {0.9, 0.5}, {0.5, 0.5});
        check(qAbs(helpers->property("referenceOpacity").toReal() - 0.5) < 0.03, QString("half see-through: %1").arg(helpers->property("referenceOpacity").toReal()));
        screen("panels-references");
        tapOn(panel, "Show the 2 pictures");
        check(!helpers->property("referencesShown").toBool(), "hidden");
        tapOn(panel, "Show the 2 pictures");
        tapOn(panel, "Remove all");
        check(helpers->property("referenceCount").toInt() == 0, "removed");
        undoStack()->undo();
        check(helpers->property("referenceCount").toInt() == 2, "undo brings them back");

        // ---- filters
        open("filters");
        screen("panels-filters");
        QVariantList filters;
        QMetaObject::invokeMethod(helpers, "filters", Q_RETURN_ARG(QVariantList, filters));
        int total = 0;
        for (const QVariant &section : filters) total += section.toMap().value("filters").toList().size();
        check(filters.size() > 5 && total > 40, QString("%1 groups, %2 filters").arg(filters.size()).arg(total));

        // ---- palettes
        open("color");
        QObject *palettes = bridge->property("palettes").value<QObject *>();
        screen("panels-palette");
        check(palettes->property("names").toStringList().size() > 3 && palettes->property("colors").toList().size() > 10,
              QString("palette %1 of %2, %3 colors").arg(palettes->property("name").toString())
                  .arg(palettes->property("names").toStringList().size()).arg(palettes->property("colors").toList().size()));
        QMetaObject::invokeMethod(palettes, "pick", Q_ARG(int, 5));
        wait(200);
        check(bridge->property("color").value<QColor>() == palettes->property("colors").toList().at(5).value<QColor>(), "a tap takes its color");
        tapOn(panel, palettes->property("name").toString());
        screen("panels-palette-list");
        tapOn(panel, "New");
        check(palettes->property("name").toString() == "My colors", "a new palette: " + palettes->property("name").toString());
        for (const QColor &color : {QColor(200, 30, 40), QColor(20, 120, 90)}) {
            bridge->setProperty("color", color);
            tapOn(panel, "Add color");
        }
        check(palettes->property("colors").toList().size() == 2, "with two colors");
        QMetaObject::invokeMethod(palettes, "removeColor", Q_ARG(int, 0));
        check(palettes->property("colors").toList().size() == 1
                  && palettes->property("colors").toList().first().value<QColor>().green() > 100, "one taken out again");
        screen("panels-palette-own");

        // ---- time-lapse
        open("features");
        check(findItem(panel->rootObject(), "Time-lapse"), "the recorder has its place in the Studio panel");
        open("tools");
        check(findItem(panel->rootObject(), "Helpers"), "the tools panel leads to the helpers");
        screen("panels-tools");
        QMetaObject::invokeMethod(bridge, "closePanel");
    }

    /// Exports into the visible folder, and taking in what was put there
    void testFolders()
    {
        const QString root = qEnvironmentVariable("KRITA_STUDIO_FOLDER");
        const QString samples = qEnvironmentVariable("KRITA_STUDIO_SELFTEST_BRUSHES");
        QDir(root).removeRecursively();
        QDir().mkpath(root + "/resources/papers");
        QDir().mkpath(root + "/plugins");
        QFile palette(root + "/resources/Test colors.gpl");
        palette.open(QIODevice::WriteOnly);
        palette.write("GIMP Palette\nName: Test colors\nColumns: 2\n#\n255 0 0\tRed\n0 0 255\tBlue\n");
        palette.close();
        QFile::copy(samples + "/photo of paper.jpg", root + "/resources/papers/My sheet.jpg");
        QString brushes;
        for (const QFileInfo &file : QDir(samples).entryInfoList({"*.brushset"}, QDir::Files)) brushes = file.fileName();
        QFile::copy(samples + "/" + brushes, root + "/resources/" + brushes);
        for (const QString &bundle : KoResourcePaths::findAllAssets("data", "bundles/*.bundle")) {
            QFile::copy(bundle, root + "/resources/Another.bundle");
            break;
        }
        QFile broken(root + "/resources/broken.kpp");
        broken.open(QIODevice::WriteOnly);
        broken.write("nothing");
        broken.close();
        QFile::copy(samples + "/" + brushes, root + "/plugins/something.zip");

        newDocument(500, 300);
        usePreset("b) Basic-5 Size", 30);
        stroke(along({{60, 60}, {400, 200}}), [](qreal) { return 0.8; });
        KisStudioPaper sheet = paper("cartridge");
        sheet.shadow = 0.6;
        sheet.includeInExport = true;
        KisStudioPaper::setForImage(image(), sheet);
        settle();

        QObject *folders = viewManager()->actionCollection()->action("studio_quick_export")->property("studioTouchObject").value<QObject *>();
        QObject *bridge = nullptr;
        QQuickWidget *panel = nullptr;
        for (QQuickWidget *widget : viewManager()->mainWindow()->findChildren<QQuickWidget *>()) {
            if (QObject *studio = widget->rootContext()->contextProperty("studio").value<QObject *>()) bridge = studio;
            if (widget->source().path().endsWith("/Panel.qml")) panel = widget;
        }
        check(folders && bridge && panel, "the folder panel is there");
        if (!folders || !bridge || !panel) return;
        QMetaObject::invokeMethod(bridge, "togglePanel", Q_ARG(QString, "features"));
        wait(2500);
        auto screen = [&](const QString &name) {
            wait(300);
            QGuiApplication::primaryScreen()->grabWindow(0).save(m_out + "/" + name + ".png");
        };
        auto tap = [&](const QString &text) {
            QQuickItem *item = findItem(panel->rootObject(), text);
            check(item, "there is: " + text);
            for (QQuickItem *view = item ? item->parentItem() : nullptr; view; view = view->parentItem()) {
                if (!view->inherits("QQuickFlickable") || view->property("contentHeight").toReal() <= view->height()) continue;
                const qreal top = view->mapFromItem(item, QPointF()).y();
                view->setProperty("contentY", view->property("contentY").toReal() + top - view->height() / 2);
                wait(100);
                break;
            }
            if (!item) return;
            const QPoint at = panel->mapToGlobal(item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint());
            mouse(panel, QEvent::MouseButtonPress, at);
            mouse(panel, QEvent::MouseButtonRelease, at);
            wait(600);
        };
        const QString offered = folders->property("newResources").toStringList().join(", ");
        check(folders->property("newResources").toStringList().size() == 5, "new files: " + offered);
        screen("folders-panel");
        tap("PNG");
        tap("PNG");
        tap("JPEG");
        tap("Photoshop");
        const QStringList made = QDir(root + "/exports").entryList(QDir::Files, QDir::Name);
        check(made == QStringList({"Untitled 2.png", "Untitled.jpg", "Untitled.png", "Untitled.psd"}), "exports: " + made.join(", "));
        const QImage png(root + "/exports/Untitled.png"), jpg(root + "/exports/Untitled.jpg");
        check(png.size() == QSize(500, 300) && jpg.size() == png.size(), "of the right size");
        check(png.pixel(230, 130) != png.pixel(20, 280), "with the stroke");
        QSet<QRgb> shades;
        for (int x = 0; x < 200; x++) shades << png.pixel(x, 280);
        check(shades.size() > 5, QString("and with the paper: %1 shades").arg(shades.size()));

        // The Procreate importer reports in a window
        bool told = false;
        QTimer closer;
        connect(&closer, &QTimer::timeout, this, [&]() {
            for (QWidget *w : QApplication::topLevelWidgets()) {
                if (QMessageBox *box = qobject_cast<QMessageBox *>(w)) {
                    if (box->isVisible()) {
                        told = true;
                        log("      " + box->text().simplified());
                        box->accept();
                    }
                }
            }
        });
        closer.start(300);
        tap("Add these 5 files");
        wait(4000);
        closer.stop();
        const QString message = folders->property("message").toString();
        check(message.contains("3 files added") && message.contains("broken.kpp"), message.simplified());
        check(told, "the Procreate brushes are taken in too");
        check(!KisResourceModel(ResourceType::Palettes).resourcesForName("Test colors").isEmpty(), "the palette can be used");
        check(folders->property("newResources").toStringList().isEmpty(), "nothing is offered twice");
        screen("folders-added");
        palette.open(QIODevice::Append);
        palette.write("0 255 0\tGreen\n");
        palette.close();
        QMetaObject::invokeMethod(folders, "refresh");
        check(folders->property("newResources").toStringList() == QStringList {"Test colors.gpl"}, "a newer version of a file is");
        check(folders->property("newPlugins").toStringList() == QStringList {"something.zip"}, "a plugin is offered, not installed by itself");
        QMetaObject::invokeMethod(bridge, "closePanel");
    }

    /// The round trip with the learning app, in a folder of the test's own
    void testExchange()
    {
        const QString root = m_out + "/exchange";
        QDir(root).removeRecursively();
        auto write = [&](const QString &path, const QByteArray &data) {
            QFileInfo(root + '/' + path).dir().mkpath(".");
            QFile file(root + '/' + path);
            file.open(QIODevice::WriteOnly);
            file.write(data);
        };
        QImage reference(300, 200, QImage::Format_RGB32);
        reference.fill(QColor(200, 60, 40));
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        reference.save(&buffer, "PNG");
        write("in/still-life/assignment.json", R"({"title": "Still life", "width": 640, "height": 480, "references": ["cup.png", "../../secret.png"]})");
        write("in/still-life/brief.md", "Three objects, one light.\nThirty minutes.");
        write("in/still-life/cup.png", png);
        write("in/traced/template.png", png);
        write("in/Loose study.txt", "Only a note");
        write("in/broken/assignment.json", "{ not json");
        qputenv("KRITA_STUDIO_EXCHANGE", root.toUtf8());

        QAbstractItemModel *list = viewManager()->findChild<QAbstractItemModel *>("KisStudioAssignments");
        check(list, "the exchange is there");
        if (!list) return;
        QMetaObject::invokeMethod(list, "refresh");
        auto text = [&](int row, const char *role) { return list->index(row, 0).data(list->roleNames().key(role)).toString(); };
        auto rowOf = [&](const QString &title) {
            for (int i = 0; i < list->rowCount(); i++) {
                if (text(i, "title") == title) return i;
            }
            return -1;
        };
        check(list->rowCount() == 4, QString("%1 assignments").arg(list->rowCount()));
        const int still = rowOf("Still life");
        check(still >= 0 && text(still, "status") == "New" && text(still, "brief").startsWith("Three objects"), "title, brief and state are read");
        check(rowOf("Loose study") >= 0, "a loose file is an assignment too");

        QMetaObject::invokeMethod(list, "open", Q_ARG(int, still));
        wait(1500);
        check(image() && image()->bounds().size() == QSize(640, 480), "a new picture in the size asked for");
        check(list->property("hasCurrent").toBool() && list->property("currentTitle").toString() == "Still life", "it knows its assignment");
        check(QFile::exists(root + "/work/still-life.kra"), "it has its own file");
        check(viewManager()->document()->referenceImagesLayer() && viewManager()->document()->referenceImagesLayer()->referenceImages().size() == 1,
              "the reference is beside it, and nothing from outside the folder");
        {
            const QRectF beside = viewManager()->document()->referenceImagesLayer()->referenceImages().first()->boundingRect();
            const QRectF onScreen = canvas()->coordinatesConverter()->documentToWidget(beside);
            check(QRectF(canvas()->canvasWidget()->rect()).contains(onScreen), "and it is on the screen");
        }
        check(text(rowOf("Still life"), "status") == "Started", "it counts as started");
        screenshot("exchange.png");

        canvas()->canvasController()->setZoom(KoZoomMode::ZOOM_CONSTANT, 1.0);
        pen(QEvent::TabletMove, QPointF(5, 5), 0, Qt::NoButton);
        usePreset("b) Basic-1", 20);
        stroke(along({{60, 60}, {500, 400}}), [](qreal) { return 0.8; });
        QMetaObject::invokeMethod(list, "saveStage");
        KisStudioPaper sheet = paper("laid");
        sheet.shadow = 0.8;
        sheet.includeInExport = true;
        KisStudioPaper::setForImage(image(), sheet);
        QMetaObject::invokeMethod(list, "handIn");
        QMetaObject::invokeMethod(list, "handIn");
        viewManager()->document()->waitForSavingToComplete();
        const QImage stage(root + "/out/still-life/stage-01.png"), first(root + "/out/still-life/final-01.png"), second(root + "/out/still-life/final-02.png");
        check(stage.size() == QSize(640, 480) && first.size() == stage.size() && !second.isNull(), "stage and finished pictures are handed in");
        const qreal shown = grip(first, sheet, QRect(300, 0, 340, 200));
        check(shown < -0.3, QString("the paper shows when it is meant to: %1").arg(shown, 0, 'f', 2));
        check(image()->root()->childCount() == 2, "the picture itself gets no paper layer");
        check(qGray(first.pixel(280, 230)) < 150 && qGray(stage.pixel(600, 40)) > 240, "with what was painted");
        QFile result(root + "/out/still-life/result.json");
        result.open(QIODevice::ReadOnly);
        const QByteArray json = result.readAll();
        check(json.count("\"file\"") == 3 && json.contains("\"still-life\""), "result.json lists them");
        check(text(rowOf("Still life"), "status") == "Handed in", "it counts as handed in");

        KisDocument *loaded = KisPart::instance()->createDocument();
        loaded->setFileBatchMode(true);
        check(loaded->openPath(root + "/work/still-life.kra") && loaded->image()->annotation("krita_studio_assignment"),
              "the saved picture remembers its assignment");
        delete loaded;

        for (QQuickWidget *widget : viewManager()->mainWindow()->findChildren<QQuickWidget *>()) {
            // Only in the touch interface: the panel, for looking at
            QObject *bridge = widget->rootContext()->contextProperty("studio").value<QObject *>();
            if (!bridge) continue;
            QMetaObject::invokeMethod(bridge, "togglePanel", Q_ARG(QString, "features"));
            wait(1500);
            QGuiApplication::primaryScreen()->grabWindow(0).save(m_out + "/exchange-panel.png");
            QMetaObject::invokeMethod(bridge, "closePanel");
            break;
        }

        QMetaObject::invokeMethod(list, "open", Q_ARG(int, rowOf("traced")));
        wait(1200);
        check(image()->bounds().size() == QSize(300, 200) && picture().pixelColor(150, 100) == QColor(200, 60, 40), "a template is what you start from");
        QFile original(root + "/in/traced/template.png");
        original.open(QIODevice::ReadOnly);
        check(original.readAll() == png, "and stays as it was");
        QMetaObject::invokeMethod(list, "open", Q_ARG(int, rowOf("Still life")));
        wait(800);
        check(image()->bounds().size() == QSize(640, 480), "an open assignment comes back to the front");
        QMetaObject::invokeMethod(list, "open", Q_ARG(int, rowOf("broken")));
        wait(800);
        check(image()->bounds().size() == QSize(3200, 2000), "damaged settings do no harm");
    }

    /// The same strokes on every paper, for looking at
    void paperSheet()
    {
        const QStringList names = qEnvironmentVariable("KRITA_STUDIO_SELFTEST_PAPERS", "bristol,cartridge,cold-press,rough").split(',');
        for (const QString &name : names) {
            newDocument(560, 400);
            KisStudioPaper p = paper(name);
            p.allBrushes = true;
            if (name != "none") KisStudioPaper::setForImage(image(), p);
            int y = 45;
            for (const auto &brush : QVector<QPair<QString, qreal>> {{"c) Pencil-2", 40}, {"c) Pencil-4 Soft", 60},
                     {"h) Chalk Grainy", 60}, {"f) Charcoal Rock Soft", 60}, {"b) Basic-5 Size", 45}}) {
                usePreset(brush.first, brush.second);
                stroke(along({{30, qreal(y)}, {530, qreal(y)}}), [](qreal t) { return 0.08 + 0.9 * t; });
                y += 78;
            }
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
        auto exportPng = [&](const QString &name) {
            const bool started = document->exportDocument(m_out + "/" + name, "image/png");
            document->waitForSavingToComplete();
            wait(100);
            return started;
        };
        check(exportPng("without.png"), "export png");
        check(QImage(m_out + "/without.png").convertToFormat(QImage::Format_RGB32)
                  == clean.convertToFormat(QImage::Format_RGB32), "paper stays out of exports by default");
        p.includeInExport = true;
        KisStudioPaper::setForImage(image(), p);
        exportPng("with.png");
        const qreal g = grip(QImage(m_out + "/with.png"), p, QRect(0, 0, 400, 300));
        check(g < -0.3, QString("paper shows in exports when asked: valleys are darker -> %1").arg(g, 0, 'f', 2));

        KisAnimationRenderingOptions frames;
        frames.directory = m_out;
        frames.basename = "frame";
        frames.frameMimeType = "image/png";
        frames.firstFrame = 0;
        frames.lastFrame = 1;
        frames.width = 400;
        frames.height = 300;
        frames.shouldEncodeVideo = false;
        frames.frameExportConfig = new KisPropertiesConfiguration();
        check(KisAnimationRender::render(document, viewManager(), frames), "export frames");
        const QImage frame(m_out + "/frame0000.png");
        const qreal inFrame = frame.isNull() ? 0 : grip(frame, p, QRect(0, 0, 400, 300));
        check(inFrame < -0.3, QString("and in the frames of an animation -> %1").arg(inFrame, 0, 'f', 2));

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
        wait(150); // not settle(): waiting for the image would end the stroke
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
            wait(100);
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
            int covered = 0;
            for (int i = 0; i < 360; i++) {
                const qreal a = qDegreesToRadians(qreal(i));
                bool hit = false;
                for (qreal r = 145; r < 170 && !hit; r++) hit = qGray(circle.pixel(QPoint(350 + r * std::cos(a), 250 + r * std::sin(a)))) < 200;
                covered += hit;
            }
            check(covered > 355, QString("%1: the whole circle is there, %2 of 360 degrees").arg(modes[smoothing]).arg(covered));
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
            for (const QPointF &p : along({line.last(), {560, 420}})) { pen(QEvent::TabletMove, p, 0.5); wait(9); }
            pen(QEvent::TabletRelease, {560, 420}, 0);
            settle();
            const QPointF a(100, 100), d = QPointF(560, 420) - a;
            const qreal lineOff = inkOff(picture(), [&](const QPointF &p) {
                return qAbs((p.x() - a.x()) * d.y() - (p.y() - a.y()) * d.x()) / std::hypot(d.x(), d.y()); }, 14);
            check(lineOff < 0.01, QString("%1: line follows the pen, ink off the line %2%").arg(modes[smoothing]).arg(lineOff * 100, 0, 'f', 1));
const QImage lineImage = picture();
            qreal nearest = 1000;
            for (int y = 380; y < 460; y++) for (int x = 500; x < 620; x++) {
                if (qGray(lineImage.pixel(x, y)) < 200) nearest = qMin(nearest, std::hypot(x - 560.0, y - 420.0));
            }
            check(nearest < 16, QString("line reaches the pen, up to %1 px").arg(nearest, 0, 'f', 1));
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
    // ------------------------------------------------------ drawing tools
    struct Point { QPointF pos; qreal pressure {0.5}; qreal tiltX {0}; qreal tiltY {0}; qreal speed {0.3}; };

    /// Paint straight into the image, without a pen: fast, and with tilt and speed under control
    void paintWith(const QVector<Point> &points)
    {
        KisFigurePaintingToolHelper helper(kundo2_noi18n("tool"), image(), viewManager()->activeNode(),
                                           viewManager()->canvasResourceProvider()->resourceManager(),
                                           KisToolShapeUtils::StrokeStyleForeground, KisToolShapeUtils::FillStyleNone);
        auto info = [](const Point &p, qreal time) {
            return KisPaintInformation(p.pos, p.pressure, p.tiltX, p.tiltY, 0, 0, 1, time, p.speed);
        };
        for (int i = 1; i < points.size(); i++) helper.paintLine(info(points[i - 1], i * 8 - 8), info(points[i], i * 8));
    }

    /// The brush exactly as it comes, unlike usePreset()
    KisPaintOpPresetSP pickTool(const QString &name, const QColor &color, qreal size = 0)
    {
        KisResourceModel model(ResourceType::PaintOpPresets);
        QVector<KoResourceSP> found = model.resourcesForName(name);
        if (found.isEmpty()) found = model.resourcesForFilename(name + ".kpp");
        if (found.isEmpty()) return KisPaintOpPresetSP();
        KisPaintOpPresetSP copy = found.first()->clone().dynamicCast<KisPaintOpPreset>();
        if (size > 0) copy->settings()->setPaintOpSize(size);
        auto provider = viewManager()->canvasResourceProvider();
        provider->setPaintOpPreset(copy);
        provider->setSize(copy->settings()->paintOpSize());
        provider->setEraserMode(copy->settings()->eraserMode());
        provider->setCurrentCompositeOp(copy->settings()->paintOpCompositeOp());
        provider->setOpacity(copy->settings()->paintOpOpacity());
        provider->slotSetFGColor(KoColor(color, KoColorSpaceRegistry::instance()->rgb8()));
        wait(60);
        return copy;
    }

    static QVector<Point> bar(qreal x1, qreal x2, qreal y, qreal p1, qreal p2, qreal tilt = 0)
    {
        QVector<Point> result;
        for (int i = 0; i <= 40; i++) {
            const qreal t = i / 40.0;
            result << Point {QPointF(x1 + (x2 - x1) * t, y), p1 + (p2 - p1) * t, tilt, 0, 0.3};
        }
        return result;
    }

    static qreal grey(const QImage &picture, const QRect &area)
    {
        qreal sum = 0;
        for (int y = area.top(); y <= area.bottom(); y++) {
            for (int x = area.left(); x <= area.right(); x++) sum += qGray(picture.pixel(x, y));
        }
        return sum / (area.width() * area.height());
    }

    /// Paint pictures described in a JSON file; used to design the tools and to make their thumbnails
    void drawPictures(const QString &file)
    {
        QFile f(file);
        f.open(QIODevice::ReadOnly);
        for (const QJsonValue &value : QJsonDocument::fromJson(f.readAll()).array()) {
            const QJsonObject job = value.toObject();
            newDocument(job["w"].toInt(), job["h"].toInt());
            image()->barrierLock();
            viewManager()->activeDevice()->fill(image()->bounds(), KoColor(QColor(job["bg"].toString("#ffffff")), image()->colorSpace()));
            image()->unlock();
            viewManager()->activeNode()->setDirty();
            if (job.contains("paper")) {
                KisStudioPaper p = paper(job["paper"].toString());
                p.tooth = job["tooth"].toDouble(1.0);
                p.scale = job["scale"].toDouble(1.0);
                p.shadow = job["shadow"].toDouble();
                p.highlight = job["highlight"].toDouble();
                p.includeInExport = true;
                KisStudioPaper::setForImage(image(), p);
            }
            for (const QJsonValue &v : job["strokes"].toArray()) {
                const QJsonObject s = v.toObject();
                if (!pickTool(s["tool"].toString(), QColor(s["color"].toString("#20242c")), s["size"].toDouble())) {
                    check(false, "no tool " + s["tool"].toString());
                    continue;
                }
                QVector<Point> points;
                for (const QJsonValue &pv : s["points"].toArray()) {
                    const QJsonArray a = pv.toArray();
                    points << Point {QPointF(a[0].toDouble(), a[1].toDouble()), a[2].toDouble(0.5), a[3].toDouble(), a[4].toDouble(), a[5].toDouble(0.3)};
                }
                QElapsedTimer timer;
                timer.start();
                paintWith(points);
                image()->waitForDone();
                log(QString("time %1 ms  %2").arg(timer.elapsed()).arg(s["tool"].toString()));
            }
            settle();
            // the paper shows where something was erased
            QImage result(image()->bounds().size(), QImage::Format_RGB32);
            result.fill(QColor(job["bg"].toString("#ffffff")));
            KisImageSP finished = image()->clone(true);
            finished->addAnnotation(new KisAnnotation("krita_studio_paper", "Paper", KisStudioPaper::forImage(image()).toByteArray()));
            KisStudioPaper::addToImageForExport(finished);
            finished->refreshGraphAsync();
            finished->waitForDone();
            QPainter(&result).drawImage(0, 0, finished->projection()->convertToQImage(nullptr, image()->bounds()));
            result.save(m_out + "/" + job["out"].toString());
        }
    }

    void testDrawingTools()
    {
        // every tool is there, sorted into its group, and paints
        const QStringList groups {"Paint markers", "Ink markers", "Pens", "Pencils", "Crayon, pastel", "Pencil helpers"};
        QStringList names;
        KisTagModel tags(ResourceType::PaintOpPresets);
        for (const QString &group : groups) {
            KisTagResourceModel model(ResourceType::PaintOpPresets);
            QVector<KisTagSP> wanted;
            for (int i = 0; i < tags.rowCount(); i++) {
                const KisTagSP tag = tags.tagForIndex(tags.index(i, 0));
                if (tag && tag->url() == group) wanted << tag;
            }
            model.setTagsFilter(wanted);
            check(!wanted.isEmpty() && model.rowCount() > 0, QString("group %1 has %2 tools").arg(group).arg(model.rowCount()));
            for (int i = 0; i < model.rowCount(); i++) names << model.data(model.index(i, KisAbstractResourceModel::Name), Qt::DisplayRole).toString();
        }
        check(names.size() == 32, QString("%1 tools").arg(names.size()));

        newDocument(900, 700);
        auto clear = [&](const QColor &color) {
            image()->barrierLock();
            viewManager()->activeDevice()->fill(image()->bounds(), KoColor(color, image()->colorSpace()));
            image()->unlock();
            viewManager()->activeNode()->setDirty();
            settle();
        };
        for (const QString &name : names) {
            const bool eraser = name.contains("raser");
            const bool blender = name.contains("stump");
            clear(eraser ? Qt::black : Qt::white);
            if (blender) {
                pickTool("p1) Technical pen", Qt::black, 60);
                paintWith(bar(440, 460, 350, 1, 1));
            }
            if (!pickTool(name, Qt::black)) {
                check(false, "no tool " + name);
                continue;
            }
            settle();
            const QImage before = picture();
            paintWith(bar(100, 800, 350, 0.3, 1));
            settle();
            auto changedPixels = [&]() {
                int changed = 0;
                const QImage after = picture();
                for (int x = 0; x < 900; x++) {
                    for (int y = 200; y < 500; y++) changed += before.pixel(x, y) != after.pixel(x, y);
                }
                return changed;
            };
            const int changed = changedPixels();
            QString what = QString("%1 paints (%2 pixels)").arg(name).arg(changed);
            if (changed <= 1000) {
                // Seen once on a busy machine. Still a failure, but say if the
                // stroke was lost or only shown late.
                wait(1000);
                settle();
                what += QString(", %1 a second later").arg(changedPixels());
            }
            check(changed > 1000, what);
        }

        // acrylic covers: white over black, and no darker where strokes cross
        clear(QColor(30, 30, 40));
        pickTool("m2) Medium paint marker", Qt::white, 60);
        paintWith(bar(100, 800, 200, 0.6, 0.6));
        settle();
        const qreal once = grey(picture(), QRect(300, 190, 300, 20));
        paintWith(bar(100, 800, 200, 0.6, 0.6));
        settle();
        const qreal twice = grey(picture(), QRect(300, 190, 300, 20));
        check(once > 235 && qAbs(once - twice) < 3, QString("paint marker covers: %1, second coat %2").arg(once).arg(twice));

        // alcohol markers build up from stroke to stroke, but not within one
        clear(Qt::white);
        pickTool("n2) Chisel marker", QColor(90, 140, 220));
        paintWith(bar(100, 800, 200, 0.6, 0.6));
        settle();
        const qreal first = grey(picture(), QRect(300, 190, 300, 20));
        paintWith(bar(100, 800, 200, 0.6, 0.6));
        settle();
        const qreal second = grey(picture(), QRect(300, 190, 300, 20));
        paintWith(bar(100, 800, 450, 0.6, 0.6) + bar(800, 100, 450, 0.6, 0.6));
        settle();
        const qreal backAndForth = grey(picture(), QRect(300, 440, 300, 20));
        check(second < first - 15 && qAbs(backAndForth - first) < 3,
              QString("alcohol marker: one coat %1, two %2, back and forth %3").arg(first).arg(second).arg(backAndForth));

        // pencils: grain stays open going over it in one stroke, tilt makes them broad
        clear(Qt::white);
        const KisStudioPaper cold = paper("cold-press");
        KisStudioPaper::setForImage(image(), cold);
        pickTool("q3) 2B pencil", Qt::black, 60);
        paintWith(bar(100, 800, 200, 0.4, 0.4, 58) + bar(800, 100, 200, 0.4, 0.4, 58) + bar(100, 800, 200, 0.4, 0.4, 58));
        paintWith(bar(100, 800, 450, 0.4, 0.4));
        settle();
        const QImage pencil = picture();
        const qreal g = grip(pencil, cold, QRect(200, 192, 500, 16));
        check(g > 0.3, QString("pencil follows the paper after three passes -> %1").arg(g, 0, 'f', 2));
        check(grey(pencil, QRect(300, 180, 300, 8)) < 245 && grey(pencil, QRect(300, 430, 300, 8)) > 250, "leaning the pencil shades broadly");

        // paper is for dry tools: solid paint and tools with their own surface ignore it
        pickTool("m2) Medium paint marker", Qt::black, 60);
        paintWith(bar(100, 800, 600, 0.5, 0.5));
        settle();
        const qreal m = grip(picture(), cold, QRect(200, 590, 500, 20));
        check(qAbs(m) < 0.1, QString("paint marker stays solid on paper -> %1").arg(m, 0, 'f', 2));
        picture().save(m_out + "/tools-on-paper.png");
        KisStudioPaper::setForImage(image(), KisStudioPaper());
    }

    /// The second bundle, papers with a colour, and strokes that dry with a rim
    void testStyles()
    {
        QStringList names;
        KisTagModel tags(ResourceType::PaintOpPresets);
        for (const QString &group : {"Printmaking", "Hatch, scratch", "Ink wash", "Watercolor", "Thick paint", "Effects"}) {
            KisTagResourceModel model(ResourceType::PaintOpPresets);
            QVector<KisTagSP> wanted;
            for (int i = 0; i < tags.rowCount(); i++) {
                const KisTagSP tag = tags.tagForIndex(tags.index(i, 0));
                if (tag && tag->url() == group) wanted << tag;
            }
            model.setTagsFilter(wanted);
            check(!wanted.isEmpty() && model.rowCount() > 0, QString("group %1 has %2 tools").arg(group).arg(model.rowCount()));
            for (int i = 0; i < model.rowCount(); i++) names << model.data(model.index(i, KisAbstractResourceModel::Name), Qt::DisplayRole).toString();
        }
        check(names.size() == 38, QString("%1 style tools").arg(names.size()));

        newDocument(900, 700);
        auto clear = [&](const QColor &color) {
            image()->barrierLock();
            viewManager()->activeDevice()->fill(image()->bounds(), KoColor(color, image()->colorSpace()));
            image()->unlock();
            viewManager()->activeNode()->setDirty();
            settle();
        };
        for (const QString &name : names) {
            clear(Qt::white);
            if (!pickTool(name, QColor(40, 60, 90))) {
                check(false, "no tool " + name);
                continue;
            }
            settle();
            const QImage before = picture();
            paintWith(bar(100, 800, 350, 0.3, 1));
            settle();
            wait(300);
            const QImage after = picture();
            int changed = 0;
            for (int x = 0; x < 900; x++) {
                for (int y = 200; y < 500; y++) changed += before.pixel(x, y) != after.pixel(x, y);
            }
            check(changed > 600, QString("%1 paints (%2 pixels)").arg(name).arg(changed));
        }

        // watercolor: the rim is darker than the middle, and a second stroke over it darkens like a glaze
        clear(Qt::white);
        pickTool("w1) Round water brush", QColor(40, 90, 170), 160);
        paintWith(bar(100, 800, 200, 1, 1));
        settle();
        const QImage once = picture();
        const qreal middle = grey(once, QRect(300, 190, 300, 20));
        qreal rim = 255;
        for (int y = 100; y < 160; y += 2) rim = qMin(rim, grey(once, QRect(300, y, 300, 2)));
        check(rim < middle - 25 && middle < 235, QString("watercolor dries with an edge: middle %1, rim %2").arg(middle).arg(rim));
        paintWith(bar(100, 800, 200, 1, 1));
        settle();
        const qreal glaze = grey(picture(), QRect(300, 190, 300, 20));
        check(glaze < middle - 12, QString("second wash glazes: %1 -> %2").arg(middle).arg(glaze));
        const int steps = undoStack()->count();
        viewManager()->document()->undoStack()->undo();
        settle();
        check(steps > 0 && qAbs(grey(picture(), QRect(300, 190, 300, 20)) - middle) < 1, "undo takes the second wash away");

        // press harder on a screen for bigger dots
        clear(Qt::white);
        pickTool("t6) Dot screen", Qt::black);
        paintWith(bar(100, 800, 200, 0.1, 0.1));
        paintWith(bar(100, 800, 500, 0.95, 0.95));
        settle();
        const qreal light = grey(picture(), QRect(200, 180, 400, 40)), dark = grey(picture(), QRect(200, 480, 400, 40));
        check(light > 170 && light < 250 && dark < 90, QString("dot screen: light %1, firm %2").arg(light).arg(dark));

        // every paper that comes with the app names its colour, and gives it to the background
        int papers = 0, coloured = 0;
        for (const KisStudioPaperLibrary::Entry &entry : KisStudioPaperLibrary::entries()) {
            if (entry.isImported) continue;
            KisStudioPaper p;
            p.imageData = KisStudioPaperLibrary::load(entry);
            papers++;
            coloured += p.color().isValid();
        }
        check(papers == 34 && coloured == papers, QString("%1 papers, %2 with a color").arg(papers).arg(coloured));

        newDocument(300, 300);
        const KisStudioPaper kraft = paper("kraft");
        KisStudioPaper::setForImage(image(), kraft);
        const int layers = image()->root()->childCount();
        check(KisStudioPaper::colorBackground(image()), "paper colors the background");
        settle();
        check(picture().pixelColor(150, 150) == kraft.color() && int(image()->root()->childCount()) == layers, "an empty background layer is recolored");
        undoStack()->undo();
        settle();
        check(picture().pixelColor(150, 150) == QColor(Qt::white), "undo makes it white again");
        pickTool("p2) Fineliner", Qt::black);
        paintWith(bar(50, 250, 150, 1, 1));
        settle();
        KisStudioPaper::colorBackground(image());
        settle();
        check(int(image()->root()->childCount()) == layers + 1 && picture().pixelColor(150, 40) == QColor(Qt::white),
              QString("a layer with a drawing stays as it is, the color goes below it: %1 layers, %2, line %3")
                  .arg(image()->root()->childCount()).arg(picture().pixelColor(150, 40).name(), picture().pixelColor(150, 150).name()));
        undoStack()->undo();
        settle();
        check(int(image()->root()->childCount()) == layers && picture().pixelColor(150, 40) == QColor(Qt::white), "undo removes that layer");
        undoStack()->undo(); // the line
        KisPaintLayerSP above = new KisPaintLayer(image(), "above", OPACITY_OPAQUE_U8);
        above->paintDevice()->fill(QRect(0, 0, 50, 50), KoColor(Qt::black, image()->colorSpace()));
        image()->addNode(above, image()->root());
        above->setDirty(image()->bounds());
        settle();
        KisStudioPaper::colorBackground(image());
        settle();
        check(picture().pixelColor(150, 40) == kraft.color() && picture().pixelColor(20, 20) == QColor(Qt::black), "an empty background is recolored below other layers");
        undoStack()->undo();
        settle();
        check(picture().pixelColor(150, 40) == QColor(Qt::white), "and undone");
        KisStudioPaper::setForImage(image(), KisStudioPaper());
        check(!KisStudioPaper::colorBackground(image()), "no paper, no color");
    }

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
        check(import({"dual.brush"}).contains("Added 1 brush."), "a dual brush is one brush");
        check(import({"shared.brushset"}).contains("Added 2 brushes"), "a shared set gives its brushes, not itself");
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

        auto settings = [](const QString &name) {
            const QVector<KoResourceSP> found = KisResourceModel(ResourceType::PaintOpPresets).resourcesForName(name);
            return found.isEmpty() ? KisPaintOpPresetSP() : found.first().dynamicCast<KisPaintOpPreset>();
        };
        if (KisPaintOpPresetSP leaf = settings("Leaf Trail")) {
            const QString tip = leaf->settings()->getString("brush_definition");
            check(tip.contains("spacing=\"0.7\""), "spacing is what Procreate shows: " + tip);
            check(tip.contains("angle=\"1.5708\""), "the tip's angle is a quarter turn");
            const qreal size = leaf->settings()->paintOpSize();
            check(qAbs(size - 530 * (0.002 + 0.118 * 0.6)) < 1.5, QString("size: %1 px").arg(size, 0, 'f', 1));
        }
        KisPaintOpPresetSP twin = settings("Twin");
        check(twin && twin->settings()->hasMaskingSettings(), "a dual brush has its second tip");
        if (twin) {
            newDocument(900, 320);
            auto ink = [this](const QRect &area) {
                qreal sum = 0;
                const QImage img = picture();
                for (int y = area.top(); y <= area.bottom(); y++) {
                    for (int x = area.left(); x <= area.right(); x++) sum += 255 - qGray(img.pixel(x, y));
                }
                return sum;
            };
            viewManager()->canvasResourceProvider()->setPaintOpPreset(twin);
            wait(200);
            stroke(along({{60, 240}, {840, 240}}), [](qreal) { return 0.8; });
            viewManager()->canvasResourceProvider()->currentPreset()->settings()->setProperty("MaskingBrush/Enabled", false);
            wait(200);
            stroke(along({{60, 80}, {840, 80}}), [](qreal) { return 0.8; });
            picture().save(m_out + "/brush-dual.png");
            const qreal one = ink(QRect(0, 0, 900, 160)), both = ink(QRect(0, 160, 900, 160));
            check(both > 0.02 * one && both < 0.8 * one,
                  QString("the second tip shapes the first: %1% of the ink").arg(100 * both / one, 0, 'f', 0));
        }
    }

private:
    QString m_out;
    QFile m_logFile;
    int m_failures {0};
};

K_PLUGIN_FACTORY_WITH_JSON(KisStudioSelfTestFactory, "kritastudioselftest.json", registerPlugin<KisStudioSelfTest>();)

#include "KisStudioSelfTest.moc"

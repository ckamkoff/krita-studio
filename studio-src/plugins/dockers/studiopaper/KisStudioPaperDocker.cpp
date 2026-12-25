/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisStudioPaperDocker.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QScrollArea>
#include <QScroller>
#include <QStandardPaths>
#include <QToolButton>
#include <QVBoxLayout>

#include <klocalizedstring.h>

#include <KisKineticScroller.h>
#include <KoFileDialog.h>
#include <kis_image.h>
#include <kis_signals_blocker.h>
#include <kis_slider_spin_box.h>

#include <studio/KisStudioNotifier.h>
#include <studio/KisStudioPaper.h>
#include <studio/KisStudioPaperDecoration.h>
#include <studio/KisStudioQuickShape.h>

namespace
{
const QSize iconSize(88, 88);
const int touchHeight = 34;

/// The paper as it looks in raking light, 1:1
QIcon paperIcon(const QByteArray &data)
{
    KisStudioPaper paper;
    paper.imageData = data;
    paper.shadow = 1.0;
    paper.highlight = 1.0;
    const QImage tile = paper.visibleTile();
    QPixmap icon(iconSize);
    icon.fill(QColor(206, 201, 190));
    if (!tile.isNull()) QPainter(&icon).drawImage(0, 0, tile);
    return QIcon(icon);
}

QIcon noPaperIcon()
{
    QPixmap icon(iconSize);
    icon.fill(Qt::white);
    QPainter p(&icon);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(170, 170, 170), 2));
    p.drawLine(18, iconSize.height() - 18, iconSize.width() - 18, 18);
    return QIcon(icon);
}
}

KisStudioPaperDocker::KisStudioPaperDocker()
    : QDockWidget(i18n("Paper"))
    , m_applyCompressor(60, KisSignalCompressor::FIRST_ACTIVE)
{
    QWidget *page = new QWidget;
    QVBoxLayout *layout = new QVBoxLayout(page);

    m_library = new QListWidget;
    m_library->setViewMode(QListView::IconMode);
    m_library->setIconSize(iconSize);
    m_library->setGridSize(iconSize + QSize(14, 46));
    m_library->setResizeMode(QListView::Adjust);
    m_library->setMovement(QListView::Static);
    m_library->setWordWrap(true);
    m_library->setTextElideMode(Qt::ElideNone);
    m_library->setUniformItemSizes(true);
    m_library->setMinimumHeight(260);
    if (QScroller *scroller = KisKineticScroller::createPreconfiguredScroller(m_library)) {
        connect(scroller, &QScroller::stateChanged, this, [this](QScroller::State state) {
            KisKineticScroller::updateCursor(m_library, state);
        });
    }
    layout->addWidget(m_library, 1);

    QHBoxLayout *buttons = new QHBoxLayout;
    auto addButton = [&](const QString &text, const QString &toolTip) {
        QToolButton *button = new QToolButton;
        button->setText(text);
        button->setToolTip(toolTip);
        button->setMinimumHeight(touchHeight);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        buttons->addWidget(button);
        return button;
    };
    QToolButton *importButton = addButton(i18n("Import..."), i18n("Add a paper from a JPG or PNG image"));
    m_rotate = addButton(i18n("Rotate"), i18n("Turn the paper by a quarter"));
    m_remove = addButton(i18n("Delete"), i18n("Delete an imported paper from the library"));
    layout->addLayout(buttons);

    m_settings = new QWidget;
    QFormLayout *form = new QFormLayout(m_settings);
    form->setContentsMargins(0, 0, 0, 0);
    auto percentSlider = [](int max) {
        KisSliderSpinBox *slider = new KisSliderSpinBox;
        slider->setRange(0, max);
        slider->setSuffix(i18n("%"));
        slider->setMinimumHeight(touchHeight);
        return slider;
    };
    m_scale = new KisDoubleSliderSpinBox;
    m_scale->setRange(10, 400, 0);
    m_scale->setSoftRange(25, 200);
    m_scale->setSuffix(i18n("%"));
    m_scale->setMinimumHeight(touchHeight);
    form->addRow(i18n("Grain size"), m_scale);
    m_tooth = percentSlider(200);
    m_tooth->setToolTip(i18n("How strongly brushes feel the paper"));
    form->addRow(i18n("Tooth"), m_tooth);
    m_shadow = percentSlider(100);
    m_shadow->setToolTip(i18n("Show the paper on the canvas"));
    form->addRow(i18n("Visible grain"), m_shadow);
    m_highlight = percentSlider(100);
    m_highlight->setToolTip(i18n("Light catching the edges of the grain; seen on colours, not on white"));
    form->addRow(i18n("Highlights"), m_highlight);
    m_allBrushes = new QCheckBox(i18n("Give smooth brushes tooth too"));
    m_allBrushes->setMinimumHeight(touchHeight);
    form->addRow(m_allBrushes);
    m_includeInExport = new QCheckBox(i18n("Show visible grain in exported pictures"));
    m_includeInExport->setMinimumHeight(touchHeight);
    form->addRow(m_includeInExport);
    layout->addWidget(m_settings);

    QGroupBox *shapes = new QGroupBox(i18n("QuickShape"));
    QFormLayout *shapesForm = new QFormLayout(shapes);
    m_quickShape = new QCheckBox(i18n("Hold at the end of a stroke to snap it"));
    m_holdTime = new KisDoubleSliderSpinBox;
    m_holdTime->setRange(0.3, 2.0, 1);
    m_holdTime->setSingleStep(0.1);
    m_holdTime->setSuffix(i18n(" s"));
    m_perfect = new QCheckBox(i18n("Tidy up circles, squares and level lines"));
    m_straightRuler = new QCheckBox(i18n("Straight lines only"));
    for (QWidget *w : QList<QWidget *> {m_quickShape, m_holdTime, m_perfect, m_straightRuler}) {
        w->setMinimumHeight(touchHeight);
    }
    shapesForm->addRow(m_quickShape);
    shapesForm->addRow(i18n("Hold for"), m_holdTime);
    shapesForm->addRow(m_perfect);
    shapesForm->addRow(m_straightRuler);
    layout->addWidget(shapes);

    QScrollArea *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(page);
    setWidget(scroll);

    connect(m_library, &QListWidget::itemClicked, this, &KisStudioPaperDocker::slotPaperPicked);
    connect(importButton, &QToolButton::clicked, this, &KisStudioPaperDocker::slotImport);
    connect(m_rotate, &QToolButton::clicked, this, &KisStudioPaperDocker::slotRotate);
    connect(m_remove, &QToolButton::clicked, this, &KisStudioPaperDocker::slotRemove);

    for (KisSliderSpinBox *slider : {m_tooth, m_shadow, m_highlight}) {
        connect(slider, SIGNAL(valueChanged(int)), &m_applyCompressor, SLOT(start()));
    }
    connect(m_scale, SIGNAL(valueChanged(double)), &m_applyCompressor, SLOT(start()));
    connect(m_allBrushes, SIGNAL(toggled(bool)), &m_applyCompressor, SLOT(start()));
    connect(m_includeInExport, SIGNAL(toggled(bool)), &m_applyCompressor, SLOT(start()));
    connect(&m_applyCompressor, &KisSignalCompressor::timeout, this, &KisStudioPaperDocker::slotApplySettings);

    for (QCheckBox *box : {m_quickShape, m_perfect, m_straightRuler}) {
        connect(box, &QCheckBox::toggled, this, &KisStudioPaperDocker::slotQuickShapeEdited);
    }
    connect(m_holdTime, SIGNAL(valueChanged(double)), SLOT(slotQuickShapeEdited()));

    connect(KisStudioNotifier::instance(), &KisStudioNotifier::sigPaperChanged, this,
            &KisStudioPaperDocker::slotPaperChanged);
    connect(KisStudioNotifier::instance(), &KisStudioNotifier::sigQuickShapeConfigChanged, this,
            &KisStudioPaperDocker::slotQuickShapeConfigChanged);

    slotQuickShapeConfigChanged();
    updateControls();
}

KisImageSP KisStudioPaperDocker::image() const
{
    return m_canvas ? KisImageSP(m_canvas->image()) : KisImageSP();
}

void KisStudioPaperDocker::setCanvas(KoCanvasBase *canvas)
{
    // A pending change belongs to the document that is being left
    if (m_applyCompressor.isActive()) {
        m_applyCompressor.stop();
        slotApplySettings();
    }
    m_canvas = qobject_cast<KisCanvas2 *>(canvas);
    KisStudioPaperDecoration::ensureOnCanvas(m_canvas);
    updateControls();
}

void KisStudioPaperDocker::unsetCanvas()
{
    setCanvas(nullptr);
}

void KisStudioPaperDocker::showEvent(QShowEvent *event)
{
    // Reading a dozen images is not worth slowing down the start for
    if (!m_libraryLoaded) reloadLibrary();
    QDockWidget::showEvent(event);
}

void KisStudioPaperDocker::reloadLibrary()
{
    m_libraryLoaded = true;
    m_entries = KisStudioPaperLibrary::entries();
    m_library->clear();
    new QListWidgetItem(noPaperIcon(), i18n("No paper"), m_library);
    for (const KisStudioPaperLibrary::Entry &entry : m_entries) {
        new QListWidgetItem(paperIcon(KisStudioPaperLibrary::load(entry)), entry.name, m_library);
    }
    updateControls();
}

void KisStudioPaperDocker::slotPaperPicked(QListWidgetItem *item)
{
    if (!image()) return;
    const int index = m_library->row(item) - 1;
    if (index < 0) {
        KisStudioPaper::setForImage(image(), KisStudioPaper());
        return;
    }

    // Keep the settings when changing from one paper to another
    KisStudioPaper paper = KisStudioPaper::forImage(image());
    if (!paper.isValid()) {
        paper.shadow = 0.35;
        paper.highlight = 0.25;
    }
    paper.name = m_entries[index].name;
    paper.imageData = KisStudioPaperLibrary::load(m_entries[index]);
    paper.enabled = true;
    KisStudioPaper::setForImage(image(), paper);
}

void KisStudioPaperDocker::slotApplySettings()
{
    KisStudioPaper paper = KisStudioPaper::forImage(image());
    if (!paper.isValid()) return;
    paper.scale = m_scale->value() / 100.0;
    paper.tooth = m_tooth->value() / 100.0;
    paper.shadow = m_shadow->value() / 100.0;
    paper.highlight = m_highlight->value() / 100.0;
    paper.allBrushes = m_allBrushes->isChecked();
    paper.includeInExport = m_includeInExport->isChecked();
    m_updating = true; // the controls show this already
    KisStudioPaper::setForImage(image(), paper);
    m_updating = false;
    m_includeInExport->setEnabled(paper.isVisible());
}

void KisStudioPaperDocker::slotRotate()
{
    KisStudioPaper paper = KisStudioPaper::forImage(image());
    if (!paper.isValid()) return;
    paper.rotation = (paper.rotation + 90) % 360;
    KisStudioPaper::setForImage(image(), paper);
}

void KisStudioPaperDocker::slotImport()
{
    KoFileDialog dialog(this, KoFileDialog::OpenFile, "StudioPaperImport");
    dialog.setCaption(i18n("Import Paper"));
    dialog.setDefaultDir(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
    dialog.setMimeTypeFilters({"image/png", "image/jpeg", "image/webp", "image/tiff"}, "image/png");
    const QString source = dialog.filename();
    if (source.isEmpty()) return;

    const QString error = importFile(source);
    if (!error.isEmpty()) {
        QMessageBox::warning(this, i18nc("@title:window", "Krita"), error);
    }
}

QString KisStudioPaperDocker::importFile(const QString &source)
{
    QString error;
    const QString added = KisStudioPaperLibrary::import(source, &error);
    if (added.isEmpty()) return error;

    reloadLibrary();
    for (int i = 0; i < m_entries.size(); i++) {
        if (m_entries[i].isImported && QFileInfo(m_entries[i].fileName) == QFileInfo(added)) {
            slotPaperPicked(m_library->item(i + 1));
        }
    }
    return QString();
}

void KisStudioPaperDocker::slotRemove()
{
    const int index = m_library->currentRow() - 1;
    if (index < 0 || !m_entries[index].isImported) return;
    const auto answer = QMessageBox::question(
        this, i18nc("@title:window", "Delete Paper"),
        i18n("Delete \"%1\" from the library? Pictures that use it keep their copy.", m_entries[index].name));
    if (answer == QMessageBox::Yes && KisStudioPaperLibrary::remove(m_entries[index])) reloadLibrary();
}

void KisStudioPaperDocker::slotPaperChanged(KisImageSP changed)
{
    if (!m_updating && changed == image()) updateControls();
}

void KisStudioPaperDocker::updateControls()
{
    const KisStudioPaper paper = KisStudioPaper::forImage(image());

    KisSignalsBlocker blocker(m_scale, m_tooth, m_shadow, m_highlight, m_allBrushes, m_includeInExport);
    m_scale->setValue(paper.scale * 100.0);
    m_tooth->setValue(qRound(paper.tooth * 100.0));
    m_shadow->setValue(qRound(paper.shadow * 100.0));
    m_highlight->setValue(qRound(paper.highlight * 100.0));
    m_allBrushes->setChecked(paper.allBrushes);
    m_includeInExport->setChecked(paper.includeInExport);

    m_library->setEnabled(image());
    m_settings->setEnabled(paper.isActive());
    m_rotate->setEnabled(paper.isActive());
    m_includeInExport->setEnabled(paper.isVisible());

    int current = 0;
    if (paper.isActive()) {
        current = -1;
        for (int i = 0; i < m_entries.size(); i++) {
            if (m_entries[i].name == paper.name) current = i + 1;
        }
    }
    m_library->setCurrentRow(current);
    m_remove->setEnabled(current > 0 && m_entries[current - 1].isImported);
}

void KisStudioPaperDocker::slotQuickShapeEdited()
{
    KisStudioQuickShapeConfig config = KisStudioQuickShapeConfig::load();
    config.enabled = m_quickShape->isChecked();
    config.holdTime = qRound(m_holdTime->value() * 1000);
    config.perfect = m_perfect->isChecked();
    config.straightRuler = m_straightRuler->isChecked();
    config.save();
}

void KisStudioPaperDocker::slotQuickShapeConfigChanged()
{
    const KisStudioQuickShapeConfig config = KisStudioQuickShapeConfig::load();
    KisSignalsBlocker blocker(m_quickShape, m_holdTime, m_perfect, m_straightRuler);
    m_quickShape->setChecked(config.enabled);
    m_holdTime->setValue(config.holdTime / 1000.0);
    m_perfect->setChecked(config.perfect);
    m_straightRuler->setChecked(config.straightRuler);
}

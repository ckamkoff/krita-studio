/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISSTUDIOPAPERDOCKER_H
#define KISSTUDIOPAPERDOCKER_H

#include <QDockWidget>
#include <QPointer>
#include <QVector>

#include <KoCanvasObserverBase.h>
#include <kis_canvas2.h>
#include <kis_signal_compressor.h>
#include <kis_types.h>

#include <studio/KisStudioPaperLibrary.h>

class KisDoubleSliderSpinBox;
class KisSliderSpinBox;
class QCheckBox;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QToolButton;

/// Pick and adjust the paper of the document, and set up QuickShape
class KisStudioPaperDocker : public QDockWidget, public KoCanvasObserverBase
{
    Q_OBJECT
public:
    KisStudioPaperDocker();

    QString observerName() override { return QStringLiteral("KisStudioPaperDocker"); }
    void setCanvas(KoCanvasBase *canvas) override;
    void unsetCanvas() override;

protected:
    void showEvent(QShowEvent *event) override;

    /// Add an image to the library and draw on it. Returns what went wrong, if anything.
    Q_INVOKABLE QString importFile(const QString &source);

private Q_SLOTS:
    void slotLibraryChanged();
    void slotPaperPicked(QListWidgetItem *item);
    void slotApplySettings();
    void slotRotate();
    void slotImport();
    void slotRemove();
    void slotPaperChanged(KisImageSP image);
    void slotQuickShapeEdited();
    void slotQuickShapeConfigChanged();

private:
    void reloadLibrary();
    void updateControls();
    KisImageSP image() const;

private:
    QPointer<KisCanvas2> m_canvas;
    QVector<KisStudioPaperLibrary::Entry> m_entries;
    bool m_libraryLoaded {false};
    bool m_updating {false};
    KisSignalCompressor m_applyCompressor;

    QListWidget *m_library;
    QToolButton *m_rotate;
    QToolButton *m_remove;
    QToolButton *m_colorBackground {nullptr};
    QWidget *m_settings;
    KisDoubleSliderSpinBox *m_scale;
    KisSliderSpinBox *m_tooth;
    KisSliderSpinBox *m_shadow;
    KisSliderSpinBox *m_highlight;
    QCheckBox *m_allBrushes;
    QCheckBox *m_includeInExport;

    QCheckBox *m_quickShape;
    KisDoubleSliderSpinBox *m_holdTime;
    QCheckBox *m_perfect;
    QCheckBox *m_straightRuler;
};

#endif // KISSTUDIOPAPERDOCKER_H

/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef KISSTUDIOTOUCHPANELS_H
#define KISSTUDIOTOUCHPANELS_H

#include <QHash>
#include <QPointer>
#include <QStandardItemModel>
#include <QTimer>

#include <kis_image.h>
#include <kis_signal_compressor.h>
#include <kis_types.h>

#include <studio/KisStudioPaper.h>
#include <studio/KisStudioPaperLibrary.h>

class KisViewManager;

/// The paper of the current document and the paper library, for qml/PaperPanel.qml
class KisStudioPaperPanel : public QObject
{
    Q_OBJECT
    /// Rows with "name", "picture" (a data URL) and "imported". Row 0 is "No paper".
    Q_PROPERTY(QAbstractItemModel *papers READ papers CONSTANT)
    Q_PROPERTY(int current READ current NOTIFY changed)
    Q_PROPERTY(bool currentImported READ currentImported NOTIFY changed)
    Q_PROPERTY(bool hasDocument READ hasDocument NOTIFY changed)
    Q_PROPERTY(bool hasPaper READ hasPaper NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    /// The colour of the sheet, empty if the paper has none
    Q_PROPERTY(QString paperColor READ paperColor NOTIFY changed)
    Q_PROPERTY(bool active READ isActive WRITE setActive NOTIFY changed)
    Q_PROPERTY(bool visibleGrain READ hasVisibleGrain NOTIFY changed)
    Q_PROPERTY(qreal scale READ scale WRITE setScale NOTIFY changed)
    Q_PROPERTY(qreal tooth READ tooth WRITE setTooth NOTIFY changed)
    Q_PROPERTY(qreal shadow READ shadow WRITE setShadow NOTIFY changed)
    Q_PROPERTY(qreal highlight READ highlight WRITE setHighlight NOTIFY changed)
    Q_PROPERTY(int rotation READ rotation NOTIFY changed)
    Q_PROPERTY(bool allBrushes READ allBrushes WRITE setAllBrushes NOTIFY changed)
    Q_PROPERTY(bool includeInExport READ includeInExport WRITE setIncludeInExport NOTIFY changed)
public:
    KisStudioPaperPanel(KisViewManager *view, QObject *parent);

    QAbstractItemModel *papers() { return &m_papers; }
    int current() const { return m_current; }
    bool currentImported() const;
    bool hasDocument() const;
    bool hasPaper() const { return m_paper.isValid(); }
    QString name() const { return m_paper.name; }
    QString paperColor() const;
    bool isActive() const { return m_paper.isActive(); }
    bool hasVisibleGrain() const { return m_paper.isVisible(); }
    qreal scale() const { return m_paper.scale; }
    qreal tooth() const { return m_paper.tooth; }
    qreal shadow() const { return m_paper.shadow; }
    qreal highlight() const { return m_paper.highlight; }
    int rotation() const { return m_paper.rotation; }
    bool allBrushes() const { return m_paper.allBrushes; }
    bool includeInExport() const { return m_paper.includeInExport; }

    void setActive(bool value) { edit(&KisStudioPaper::enabled, value); }
    void setScale(qreal value) { edit(&KisStudioPaper::scale, qBound(0.1, value, 4.0)); }
    void setTooth(qreal value) { edit(&KisStudioPaper::tooth, qBound(0.0, value, 2.0)); }
    void setShadow(qreal value) { edit(&KisStudioPaper::shadow, qBound(0.0, value, 1.0)); }
    void setHighlight(qreal value) { edit(&KisStudioPaper::highlight, qBound(0.0, value, 1.0)); }
    void setAllBrushes(bool value) { edit(&KisStudioPaper::allBrushes, value); }
    void setIncludeInExport(bool value) { edit(&KisStudioPaper::includeInExport, value); }

    /// The panel was opened: read the library, which the start of Krita shouldn't wait for
    Q_INVOKABLE void open();
    Q_INVOKABLE void use(int row);
    Q_INVOKABLE void rotate();
    Q_INVOKABLE void colorBackground();
    Q_INVOKABLE void importPaper();
    Q_INVOKABLE void removeCurrent();

    /// Follow the document that is shown now
    void update();

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void slotApply();
    void slotPaperChanged(KisImageSP image);
    void slotLibraryChanged();
    void slotNextPicture();
    void slotImport();
    void slotRemove();

private:
    enum Roles { NameRole = Qt::UserRole + 1, PictureRole, ImportedRole };

    template<typename T>
    void edit(T KisStudioPaper::*field, T value)
    {
        if (!m_paper.isValid() || m_paper.*field == value) return;
        m_paper.*field = value;
        m_pending = true;
        m_applyCompressor.start();
        updateCurrent();
    }
    void updateCurrent();

private:
    QPointer<KisViewManager> m_view;
    KisImageWSP m_image;
    KisStudioPaper m_paper;
    bool m_pending {false}; ///< m_paper has changes that the document doesn't have yet
    bool m_applying {false};
    KisSignalCompressor m_applyCompressor;

    QVector<KisStudioPaperLibrary::Entry> m_entries;
    QStandardItemModel m_papers;
    bool m_libraryLoaded {false};
    int m_nextPicture {0};
    QHash<QString, QString> m_pictures; ///< by file name
    QTimer m_pictureTimer;
    int m_current {0};
};

/// Settings of QuickShape, for qml/ShapePanel.qml
class KisStudioShapePanel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool quickShape READ quickShape WRITE setQuickShape NOTIFY changed)
    Q_PROPERTY(qreal holdTime READ holdTime WRITE setHoldTime NOTIFY changed)
    Q_PROPERTY(bool perfect READ perfect WRITE setPerfect NOTIFY changed)
public:
    explicit KisStudioShapePanel(QObject *parent);

    bool quickShape() const;
    void setQuickShape(bool value);
    /// Seconds, 0.3 to 2
    qreal holdTime() const;
    void setHoldTime(qreal value);
    bool perfect() const;
    void setPerfect(bool value);

Q_SIGNALS:
    void changed();
};

#endif // KISSTUDIOTOUCHPANELS_H

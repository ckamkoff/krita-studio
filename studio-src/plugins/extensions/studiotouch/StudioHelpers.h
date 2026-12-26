/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef STUDIO_HELPERS_H
#define STUDIO_HELPERS_H

#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QUrl>
#include <QVariantList>
#include <QVector>

#include <kis_types.h>

class KisCanvas2;
class KisDocument;
class KisReferenceImage;
class KisViewManager;
class KoToolBase;

/**
 * What helps while drawing: symmetry, drawing guides (Krita's painting
 * assistants), reference pictures and filters. Krita has all of it, but behind
 * tools and dockers made for a mouse; this is what the panels need of it.
 */
class StudioHelpers : public QObject
{
    Q_OBJECT
    // Symmetry
    Q_PROPERTY(bool mirrorSides READ mirrorSides WRITE setMirrorSides NOTIFY changed)
    Q_PROPERTY(bool mirrorTopBottom READ mirrorTopBottom WRITE setMirrorTopBottom NOTIFY changed)
    /// The lines stay where they are, also when they are touched
    Q_PROPERTY(bool mirrorLocked READ mirrorLocked WRITE setMirrorLocked NOTIFY changed)
    /// Around a point: a brush in several hands
    Q_PROPERTY(bool radial READ radial WRITE setRadial NOTIFY changed)
    Q_PROPERTY(int radialCount READ radialCount WRITE setRadialCount NOTIFY changed)
    Q_PROPERTY(bool radialMirrored READ radialMirrored WRITE setRadialMirrored NOTIFY changed)
    // Guides
    Q_PROPERTY(QVariantList guides READ guides NOTIFY changed)
    Q_PROPERTY(bool guidesShown READ guidesShown WRITE setGuidesShown NOTIFY changed)
    Q_PROPERTY(bool snapping READ snapping WRITE setSnapping NOTIFY changed)
    // Reference pictures
    Q_PROPERTY(int referenceCount READ referenceCount NOTIFY changed)
    Q_PROPERTY(bool referencesShown READ referencesShown WRITE setReferencesShown NOTIFY changed)
    Q_PROPERTY(qreal referenceOpacity READ referenceOpacity WRITE setReferenceOpacity NOTIFY changed)
    /// Pictures in "Krita Studio/references", newest first
    Q_PROPERTY(QStringList referenceFiles READ referenceFiles NOTIFY filesChanged)
    Q_PROPERTY(bool hasReferenceFolder READ hasReferenceFolder NOTIFY filesChanged)

    Q_PROPERTY(bool hasDocument READ hasDocument NOTIFY changed)
public:
    StudioHelpers(KisViewManager *view, QObject *parent);
    void attach();

    bool hasDocument() const;

    bool mirrorSides() const;
    void setMirrorSides(bool on);
    bool mirrorTopBottom() const;
    void setMirrorTopBottom(bool on);
    bool mirrorLocked() const;
    void setMirrorLocked(bool on);
    bool radial() const;
    void setRadial(bool on);
    int radialCount() const;
    void setRadialCount(int count);
    bool radialMirrored() const;
    void setRadialMirrored(bool on);
    /// Puts the mirror lines and the middle of the circle back in the centre.
    Q_INVOKABLE void centerSymmetry();

    QVariantList guides() const;
    bool guidesShown() const;
    void setGuidesShown(bool on);
    bool snapping() const;
    void setSnapping(bool on);
    /// Puts a guide in the middle of what is in view, ready to be moved.
    Q_INVOKABLE void addGuide(const QString &kind);
    Q_INVOKABLE void removeGuide(int index);
    Q_INVOKABLE void removeGuides();

    int referenceCount() const;
    bool referencesShown() const;
    void setReferencesShown(bool on);
    qreal referenceOpacity() const;
    void setReferenceOpacity(qreal value);
    QStringList referenceFiles() const { return m_files; }
    bool hasReferenceFolder() const { return m_hasFolder; }
    Q_INVOKABLE void refreshFiles();
    /// For a QML picture; a file name may have characters that mean something in a URL
    Q_INVOKABLE QUrl fileUrl(const QString &file) const { return QUrl::fromLocalFile(file); }
    Q_INVOKABLE void addReference(const QString &file);
    Q_INVOKABLE void pickReference();
    Q_INVOKABLE void removeReferences();

    /// Every filter that can be used on a layer: [{title, filters: [{id, name}]}]
    Q_INVOKABLE QVariantList filters() const;

Q_SIGNALS:
    void changed();
    void filesChanged();

private:
    KisCanvas2 *canvas() const;
    KisDocument *document() const;
    /// What is in view of the picture, in the document's own units
    QRectF inView() const;
    void toolChanged();
    /// The tool, if it has been used: before that Krita has not set up its options
    class KoToolBase *readyTool(const QString &id) const;
    /// The options Krita keeps in the tool option widgets of a tool
    template<typename T> T *toolOption(const QString &tool, const QString &name) const;
    QVector<class QCheckBox *> snapBoxes() const;
    void replaceGuides(const QList<QSharedPointer<class KisPaintingAssistant>> &after);
    void showReference(KisReferenceImage *reference);

    QPointer<KisViewManager> m_view;
    QPointer<KisDocument> m_document;
    QVector<QPointer<KoToolBase>> m_readyTools;
    /// Asked for while no brush tool was ready yet
    bool m_snapping {false};
    QStringList m_files;
    bool m_hasFolder {false};
};

#endif

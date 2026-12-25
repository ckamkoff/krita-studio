/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef STUDIO_ANIMATION_H
#define STUDIO_ANIMATION_H

#include <QColor>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantList>

#include <functional>

#include <kis_types.h>
#include <kundo2magicstring.h>

class KisCanvas2;
class KisImageAnimationInterface;
class KisViewManager;
class KUndo2Command;
class KisKeyframeChannel;

/**
 * State and frame editing for the animation strip (design section 12). Works
 * on the active layer's keyframes directly: the timeline docker's own actions
 * need its selection, and that docker is normally closed here.
 */
class StudioAnimation : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int frame READ frame WRITE setFrame NOTIFY frameChanged)
    Q_PROPERTY(int start READ start NOTIFY rangeChanged)
    Q_PROPERTY(int end READ end WRITE setEnd NOTIFY rangeChanged)
    Q_PROPERTY(int fps READ fps WRITE setFps NOTIFY rangeChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    /// Drawings on the active layer: [{time, hold}], hold = frames it stays
    Q_PROPERTY(QVariantList drawings READ drawings NOTIFY drawingsChanged)
    Q_PROPERTY(bool onionSkin READ onionSkin WRITE setOnionSkin NOTIFY onionChanged)
    Q_PROPERTY(int onionCount READ onionCount WRITE setOnionCount NOTIFY onionChanged)
    Q_PROPERTY(QColor onionBefore READ onionBefore WRITE setOnionBefore NOTIFY onionChanged)
    Q_PROPERTY(QColor onionAfter READ onionAfter WRITE setOnionAfter NOTIFY onionChanged)
public:
    StudioAnimation(KisViewManager *view, QObject *parent);
    void attach();

    int frame() const;
    void setFrame(int frame);
    int start() const;
    int end() const;
    void setEnd(int end);
    int fps() const;
    void setFps(int fps);
    bool playing() const;
    QVariantList drawings() const { return m_drawings; }

    bool onionSkin() const;
    void setOnionSkin(bool on);
    int onionCount() const;
    void setOnionCount(int count);
    QColor onionBefore() const;
    void setOnionBefore(const QColor &color);
    QColor onionAfter() const;
    void setOnionAfter(const QColor &color);

    Q_INVOKABLE void togglePlay();
    /// While a finger drags along the strip: shows cached frames, no undo.
    Q_INVOKABLE void scrub(int frame);
    Q_INVOKABLE void finishScrub();
    Q_INVOKABLE void step(int frames);
    /// Previous (-1) or next (+1) drawing on this layer, wrapping round.
    Q_INVOKABLE void flip(int direction);

    // Edit like a flipbook: what comes after the current drawing on this layer
    // moves along, so nothing is ever drawn over and no gaps appear.
    /// A new drawing after the current one, empty or as a copy of it.
    Q_INVOKABLE void addDrawing(bool copy);
    /// Shows the current drawing for longer (+1) or shorter (-1).
    Q_INVOKABLE void changeHold(int frames);
    Q_INVOKABLE void removeDrawing();

    /// What this device can export, simplest first: [{id, name}]
    Q_INVOKABLE QVariantList exportPresets() const;
    /// Opens Krita's own render dialog with that format already chosen.
    Q_INVOKABLE void exportAs(const QString &id);

Q_SIGNALS:
    void frameChanged();
    void rangeChanged();
    void playingChanged();
    void drawingsChanged();
    void onionChanged();

private:
    KisImageAnimationInterface *interface() const;
    KisCanvas2 *canvas() const;
    void updateDrawings();
    /// Index in m_drawings of the drawing on screen, or -1.
    int currentDrawing() const;
    KisNodeSP activePaintNode() const;
    /// The last frame when this many are added or removed, but never so short
    /// that another layer loses a drawing.
    int changedEnd(int frames) const;
    void pushSettings(int fps, int end);
    /// Runs an edit and the new length as one undo step.
    void run(const KUndo2MagicString &title, std::function<void(KisKeyframeChannel *, KUndo2Command *)> edit,
             int showFrame, int newEnd);

    QPointer<KisViewManager> m_view;
    KisImageWSP m_image;
    QVariantList m_drawings;
    QTimer m_drawingsTimer;
    int m_scrubFrame {-1};
    /// Go here once the strip has caught up with an edit.
    int m_showFrame {-1};
};

#endif

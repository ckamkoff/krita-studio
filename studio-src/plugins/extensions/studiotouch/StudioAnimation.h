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

#include <kis_types.h>

class KisCanvas2;
class KisImageAnimationInterface;
class KisViewManager;

/**
 * State for the animation strip (design section 12). Frame editing goes
 * through Krita's own timeline actions, so undo and rules are the same.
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

    QPointer<KisViewManager> m_view;
    KisImageWSP m_image;
    QVariantList m_drawings;
    QTimer m_drawingsTimer;
    int m_scrubFrame {-1};
};

#endif

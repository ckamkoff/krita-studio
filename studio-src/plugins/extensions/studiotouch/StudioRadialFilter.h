/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef STUDIO_RADIAL_FILTER_H
#define STUDIO_RADIAL_FILTER_H

#include <QObject>
#include <QPointer>

class KisViewManager;
class StudioOverlay;

/**
 * Opens our radial menu from the S Pen's side button (design section 10.3).
 *
 * Hold the button and touch down: the menu opens under the pen; slide to an
 * item and lift to choose it. Lift without sliding and the menu stays open to
 * be tapped. Sits in front of Krita's shortcut handling and swallows the whole
 * press-to-release sequence, so no half gesture reaches the brush.
 */
class StudioRadialFilter : public QObject
{
    Q_OBJECT
public:
    StudioRadialFilter(KisViewManager *view, QObject *parent);
    ~StudioRadialFilter() override;

    void setOverlay(StudioOverlay *overlay);
    void setActive(bool active);
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QPointer<KisViewManager> m_view;
    QPointer<StudioOverlay> m_overlay;
    bool m_active {false};
    bool m_tracking {false};
    bool m_dismissing {false};
};

#endif

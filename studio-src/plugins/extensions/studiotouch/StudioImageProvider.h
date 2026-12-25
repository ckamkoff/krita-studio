/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef STUDIO_IMAGE_PROVIDER_H
#define STUDIO_IMAGE_PROVIDER_H

#include <QQuickImageProvider>

class StudioBridge;

/**
 * Pictures for QML:
 *   image://studio/action/<action id>   Krita's icon as a white mask-coloured shape
 *   image://studio/icon/<icon name>     same, by icon name
 *   image://studio/preset/<row>/<id>    brush preset thumbnail
 *   image://studio/layer/<row>/<rev>    layer thumbnail
 * Append "?rrggbb" to an icon to colour it.
 */
class StudioImageProvider : public QQuickImageProvider
{
public:
    explicit StudioImageProvider(StudioBridge *bridge);
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    static QImage tinted(const QIcon &icon, const QSize &size, const QColor &color);
    StudioBridge *m_bridge;
};

#endif

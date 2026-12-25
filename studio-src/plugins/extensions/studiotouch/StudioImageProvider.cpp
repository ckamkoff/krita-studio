/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "StudioImageProvider.h"
#include "StudioBridge.h"
#include "StudioLayerModel.h"
#include "StudioModels.h"

#include <QAction>
#include <QFile>
#include <QIcon>
#include <QPainter>

#include <KisResourceModel.h>
#include <KisTagFilterResourceProxyModel.h>
#include <kis_icon_utils.h>

namespace {
/// Our own drawings first, then Krita's icon set.
QIcon namedIcon(const QString &name)
{
    const QString own = QStringLiteral(":/studiotouch/icons/%1.svg").arg(name);
    return QFile::exists(own) ? QIcon(own) : KisIconUtils::loadIcon(name);
}
}

// Requests without "asynchronous" run in the GUI thread for QQuickWidget,
// which is what the models below need.
StudioImageProvider::StudioImageProvider(StudioBridge *bridge)
    : QQuickImageProvider(QQmlImageProviderBase::Image)
    , m_bridge(bridge)
{
}

QImage StudioImageProvider::tinted(const QIcon &icon, const QSize &size, const QColor &color)
{
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    if (icon.isNull()) {
        return image;
    }
    QPainter painter(&image);
    icon.paint(&painter, QRect(QPoint(), size));
    // Krita's icons are single-colour, dark or light depending on its theme.
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(image.rect(), color);
    return image;
}

QImage StudioImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const QSize wanted = requestedSize.isValid() && !requestedSize.isEmpty() ? requestedSize : QSize(48, 48);
    const int slash = id.indexOf(QLatin1Char('/'));
    const QString kind = id.left(slash);
    QString rest = id.mid(slash + 1);
    QImage image;

    if (kind == QLatin1String("layer")) {
        image = static_cast<StudioLayerModel *>(m_bridge->layers())->thumbnail(rest.section(QLatin1Char('/'), 0, 0).toInt());
    } else if (kind == QLatin1String("preset")) {
        KisTagFilterResourceProxyModel *model = static_cast<StudioPresetModel *>(m_bridge->presets())->filter();
        const QModelIndex index = model->index(rest.section(QLatin1Char('/'), 0, 0).toInt(), 0);
        image = model->data(index, Qt::UserRole + KisAbstractResourceModel::Thumbnail).value<QImage>();
        if (!image.isNull()) {
            image = image.scaled(wanted, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        }
    } else {
        QColor color(QStringLiteral("#e6e6e6"));
        const int question = rest.lastIndexOf(QLatin1Char('?'));
        if (question >= 0) {
            color = QColor(QLatin1Char('#') + rest.mid(question + 1));
            rest.truncate(question);
        }
        QIcon icon;
        if (kind == QLatin1String("icon")) {
            icon = namedIcon(rest);
        } else {
            const QString name = m_bridge->actionIconName(rest);
            if (!name.isEmpty()) {
                icon = namedIcon(name);
            } else if (QAction *action = m_bridge->findAction(rest)) {
                icon = action->icon();
            }
        }
        if (!icon.isNull()) {
            image = tinted(icon, wanted, color);
        }
    }

    if (image.isNull()) {
        // A null image makes QML print a warning for every repaint.
        image = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
    }
    if (size) {
        *size = image.size();
    }
    return image;
}

/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "StudioPalettes.h"

#include <QColor>

#include <algorithm>

#include <kconfiggroup.h>
#include <klocalizedstring.h>
#include <ksharedconfig.h>

#include <KisResourceModel.h>
#include <KisResourceTypes.h>
#include <KisSwatch.h>
#include <KisSwatchGroup.h>
#include <KisViewManager.h>
#include <KoColorSet.h>
#include <kis_canvas2.h>
#include <kis_canvas_resource_provider.h>
#include <kis_display_color_converter.h>

namespace {
KConfigGroup config()
{
    return KSharedConfig::openConfig()->group("StudioTouch");
}
}

StudioPalettes::StudioPalettes(KisViewManager *view, QObject *parent)
    : QObject(parent)
    , m_view(view)
{
}

void StudioPalettes::load()
{
    if (!m_model) {
        m_model = new KisResourceModel(ResourceType::Palettes, this);
        connect(m_model, &QAbstractItemModel::modelReset, this, &StudioPalettes::namesChanged);
        connect(m_model, &QAbstractItemModel::rowsInserted, this, &StudioPalettes::namesChanged);
        connect(m_model, &QAbstractItemModel::rowsRemoved, this, &StudioPalettes::namesChanged);
        Q_EMIT namesChanged();

        const QString wanted = config().readEntry("palette", QStringLiteral("Default"));
        setCurrent(qMax(0, names().indexOf(wanted)));
    } else {
        // It may have been changed in the desktop interface meanwhile.
        read();
    }
}

QStringList StudioPalettes::names() const
{
    QStringList result;
    for (int i = 0; m_model && i < m_model->rowCount(); ++i) {
        result << m_model->data(m_model->index(i, KisAbstractResourceModel::Name), Qt::DisplayRole).toString();
    }
    return result;
}

int StudioPalettes::current() const
{
    return m_palette ? m_model->indexForResource(m_palette).row() : -1;
}

QString StudioPalettes::name() const
{
    return m_palette ? m_palette->name() : QString();
}

void StudioPalettes::setCurrent(int row)
{
    if (!m_model || row < 0 || row >= m_model->rowCount()) {
        return;
    }
    m_palette = m_model->resourceForIndex(m_model->index(row, 0)).dynamicCast<KoColorSet>();
    config().writeEntry("palette", name());
    read();
}

void StudioPalettes::read()
{
    m_places.clear();
    if (m_palette) {
        const QStringList groups = m_palette->swatchGroupNames();
        for (const QString &group : groups) {
            const KisSwatchGroupSP swatches = m_palette->getGroup(group);
            if (!swatches) {
                continue;
            }
            QList<KisSwatchGroup::SwatchInfo> infos = swatches->infoList();
            std::sort(infos.begin(), infos.end(), [](const KisSwatchGroup::SwatchInfo &a, const KisSwatchGroup::SwatchInfo &b) {
                return a.row != b.row ? a.row < b.row : a.column < b.column;
            });
            for (const KisSwatchGroup::SwatchInfo &info : qAsConst(infos)) {
                m_places << Place{group, info.column, info.row};
            }
        }
    }
    Q_EMIT changed();
}

QVariantList StudioPalettes::colors() const
{
    QVariantList result;
    if (!m_palette || !m_view || !m_view->canvasBase()) {
        return result;
    }
    const KisDisplayColorConverter *display = m_view->canvasBase()->displayColorConverter();
    for (const Place &place : m_places) {
        result << display->toQColor(m_palette->getSwatchFromGroup(place.column, place.row, place.group).color());
    }
    return result;
}

void StudioPalettes::pick(int index)
{
    if (m_palette && m_view && index >= 0 && index < m_places.size()) {
        const Place &place = m_places.at(index);
        // The color itself and not what the display made of it
        m_view->canvasResourceProvider()->setFGColor(
            m_palette->getSwatchFromGroup(place.column, place.row, place.group).color());
    }
}

void StudioPalettes::addColor()
{
    if (!m_palette || !m_view) {
        return;
    }
    if (m_palette->isLocked()) {
        m_palette->setLocked(false);
    }
    const QString number = QString::number(m_palette->colorCount() + 1);
    KisSwatch swatch(m_view->canvasResourceProvider()->fgColor(), i18nc("Default name for a color swatch", "Color %1", number));
    swatch.setId(number);
    m_palette->addSwatch(swatch);
    save();
}

void StudioPalettes::removeColor(int index)
{
    if (!m_palette || index < 0 || index >= m_places.size()) {
        return;
    }
    if (m_palette->isLocked()) {
        m_palette->setLocked(false);
    }
    const Place place = m_places.at(index);
    m_palette->removeSwatch(place.column, place.row, m_palette->getGroup(place.group));
    save();
}

void StudioPalettes::save()
{
    m_model->updateResource(m_palette);
    read();
}

void StudioPalettes::createPalette()
{
    const QStringList taken = names();
    QString name;
    for (int i = 1; name.isEmpty() || taken.contains(name); ++i) {
        name = i == 1 ? i18n("My colors") : i18n("My colors %1", i);
    }
    QSharedPointer<KoColorSet> palette(new KoColorSet());
    palette->setPaletteType(KoColorSet::KPL);
    palette->setName(name);
    palette->setFilename(QString(name).replace(QLatin1Char(' '), QLatin1Char('_')) + palette->defaultFileExtension());
    palette->setValid(true);
    if (m_model->addResource(palette)) {
        setCurrent(names().indexOf(name));
    }
}

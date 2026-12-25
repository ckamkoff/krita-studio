/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef STUDIO_PALETTES_H
#define STUDIO_PALETTES_H

#include <QObject>
#include <QPointer>
#include <QSharedPointer>
#include <QVariantList>
#include <QVector>

class KisResourceModel;
class KisViewManager;
class KoColorSet;

/**
 * One color palette at a time, for the color panel. The palettes are Krita's
 * own resources, so the palette docker and other pictures see every change.
 */
class StudioPalettes : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList names READ names NOTIFY namesChanged)
    Q_PROPERTY(int current READ current WRITE setCurrent NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    /// As shown on this display
    Q_PROPERTY(QVariantList colors READ colors NOTIFY changed)
public:
    StudioPalettes(KisViewManager *view, QObject *parent);

    QStringList names() const;
    int current() const;
    void setCurrent(int row);
    QString name() const;
    QVariantList colors() const;

    /// The palettes are only read when the panel is opened.
    void load();
    Q_INVOKABLE void pick(int index);
    Q_INVOKABLE void addColor();
    Q_INVOKABLE void removeColor(int index);
    Q_INVOKABLE void createPalette();

Q_SIGNALS:
    void changed();
    void namesChanged();

private:
    struct Place {
        QString group;
        int column;
        int row;
    };
    void read();
    void save();

    QPointer<KisViewManager> m_view;
    KisResourceModel *m_model {nullptr};
    QSharedPointer<KoColorSet> m_palette;
    QVector<Place> m_places;
};

#endif

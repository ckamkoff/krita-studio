/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisStudioQuickShape.h"

#include "KisStudioNotifier.h"

#include <QtMath>

#include <kconfiggroup.h>
#include <ksharedconfig.h>

#include <kis_algebra_2d.h>
#include <kis_global.h>

namespace
{
const QString configGroup = QStringLiteral("KritaStudio");
/// How far a pen that is being "held still" may tremble, in screen pixels
const qreal holdRadius = 5.0;
/// How far the pen has to move before a snapped shape starts to follow it
const qreal adjustRadius = 10.0;
/// Every adjustment paints the shape again, so don't do it for every event
const int repaintInterval = 33;
}

KisStudioQuickShapeConfig KisStudioQuickShapeConfig::load()
{
    const KConfigGroup group = KSharedConfig::openConfig()->group(configGroup);
    KisStudioQuickShapeConfig config;
    config.enabled = group.readEntry("quickShapeEnabled", config.enabled);
    config.holdTime = qBound(200, group.readEntry("quickShapeHoldTime", config.holdTime), 3000);
    config.perfect = group.readEntry("quickShapePerfect", config.perfect);
    config.straightRuler = group.readEntry("straightRuler", config.straightRuler);
    return config;
}

void KisStudioQuickShapeConfig::save() const
{
    KConfigGroup group = KSharedConfig::openConfig()->group(configGroup);
    group.writeEntry("quickShapeEnabled", enabled);
    group.writeEntry("quickShapeHoldTime", holdTime);
    group.writeEntry("quickShapePerfect", perfect);
    group.writeEntry("straightRuler", straightRuler);
    Q_EMIT KisStudioNotifier::instance()->sigQuickShapeConfigChanged();
}

KisStudioQuickShape::KisStudioQuickShape(QObject *parent)
    : QObject(parent)
    , m_changeCompressor(repaintInterval, KisSignalCompressor::FIRST_ACTIVE)
{
    m_holdTimer.setSingleShot(true);
    connect(&m_holdTimer, &QTimer::timeout, this, &KisStudioQuickShape::slotHeld);
    connect(&m_changeCompressor, &KisSignalCompressor::timeout, this, &KisStudioQuickShape::sigShapeChanged);
}

void KisStudioQuickShape::strokeStarted(const KisPaintInformation &info, qreal zoom, bool holdAllowed)
{
    m_config = KisStudioQuickShapeConfig::load();
    m_config.enabled &= holdAllowed;
    m_zoom = zoom > 0 ? zoom : 1.0;
    m_active = true;
    m_adjusting = false;
    m_recognized = KisStudioShape();
    m_shape = KisStudioShape();
    m_stroke.clear();
    m_stroke << info;
    m_holdPos = info.pos();
    m_holdStart = 0;
}

bool KisStudioQuickShape::strokeMoved(const KisPaintInformation &info)
{
    if (!m_active) return false;

    if (m_config.straightRuler) {
        m_stroke << info;
        if (kisDistance(m_stroke.first().pos(), info.pos()) * m_zoom >= 2.0) {
            m_shape = KisStudioShapeRecognizer::makeLine(m_stroke.first().pos(), info.pos());
            if (m_config.perfect) m_shape = m_shape.adjusted(info.pos(), true);
            m_changeCompressor.start();
        }
        return true;
    }

    if (m_shape.isValid()) {
        if (!m_adjusting && kisDistance(m_penAtSnap, info.pos()) * m_zoom < adjustRadius) return true;
        if (!m_adjusting) {
            // start from here, so that the shape doesn't jump
            m_adjusting = true;
            m_penAtSnap = info.pos();
        }
        m_shape = m_recognized.adjusted(m_recognized.grip + info.pos() - m_penAtSnap, m_config.perfect);
        m_changeCompressor.start();
        return true;
    }

    if (m_config.enabled) {
        m_penPos = info.pos();
        m_stroke << info;
        if (!m_holdTimer.isActive() || kisDistance(m_holdPos, info.pos()) * m_zoom > holdRadius) {
            m_holdPos = info.pos();
            m_holdStart = m_stroke.size();
            m_holdTimer.start(m_config.holdTime);
        }
    }
    return false;
}

void KisStudioQuickShape::slotHeld()
{
    if (!m_active || m_shape.isValid()) return;

    // The trembling while holding isn't part of the drawing, and neither is
    // the pressure it was done with
    if (m_holdStart >= 2) m_stroke.resize(m_holdStart);

    QVector<QPointF> points;
    points.reserve(m_stroke.size());
    for (const KisPaintInformation &info : m_stroke) points << info.pos();

    KisStudioShapeRecognizer::Options options;
    options.pixelSize = 1.0 / m_zoom;
    options.perfect = m_config.perfect;

    m_recognized = KisStudioShapeRecognizer::recognize(points, options);
    if (m_recognized.isValid()) {
        m_shape = m_recognized;
        m_penAtSnap = m_penPos;
        Q_EMIT sigShapeChanged();
    }
}

void KisStudioQuickShape::strokeFinished()
{
    m_holdTimer.stop();
    if (m_changeCompressor.isActive()) {
        m_changeCompressor.stop();
        if (m_active && m_shape.isValid()) Q_EMIT sigShapeChanged();
    }
    m_active = false;
}

QVector<KisPaintInformation> KisStudioQuickShape::shapeStroke() const
{
    QVector<KisPaintInformation> result;
    if (!m_shape.isValid() || m_stroke.isEmpty()) return result;

    // Long straight sides are split, so that they carry changes of pressure
    qreal shapeLength = 0.0;
    for (int i = 1; i < m_shape.path.size(); i++) shapeLength += kisDistance(m_shape.path[i - 1], m_shape.path[i]);
    const qreal maxStep = shapeLength / 64;

    QVector<QPointF> path;
    path << m_shape.path.first();
    for (int i = 1; i < m_shape.path.size(); i++) {
        const QPointF from = m_shape.path[i - 1];
        const QPointF to = m_shape.path[i];
        const int parts = maxStep > 0 ? qBound(1, qCeil(kisDistance(from, to) / maxStep), 64) : 1;
        for (int j = 1; j <= parts; j++) path << from + (to - from) * j / parts;
    }

    QVector<qreal> travelled;
    travelled.reserve(m_stroke.size());
    travelled << 0.0;
    for (int i = 1; i < m_stroke.size(); i++) {
        travelled << travelled.last() + kisDistance(m_stroke[i - 1].pos(), m_stroke[i].pos());
    }

    result.reserve(path.size());
    qreal position = 0.0;
    int source = 0;
    for (int i = 0; i < path.size(); i++) {
        if (i > 0) position += kisDistance(path[i - 1], path[i]);
        const qreal target = shapeLength > 0 ? position / shapeLength * travelled.last() : 0.0;
        while (source < m_stroke.size() - 2 && travelled[source + 1] < target) source++;

        if (m_stroke.size() == 1) {
            KisPaintInformation info = m_stroke.first();
            info.setPos(path[i]);
            result << info;
        } else {
            const qreal span = travelled[source + 1] - travelled[source];
            const qreal t = span > 0 ? qBound(0.0, (target - travelled[source]) / span, 1.0) : 0.0;
            result << KisPaintInformation::mix(path[i], t, m_stroke[source], m_stroke[source + 1]);
        }
    }
    return result;
}

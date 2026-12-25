/*
 *  SPDX-FileCopyrightText: 2026 Krita Studio
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "KisStudioShapeRecognizer.h"

#include <QLineF>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
using Points = QVector<QPointF>;

qreal dot(const QPointF &a, const QPointF &b) { return a.x() * b.x() + a.y() * b.y(); }
qreal cross(const QPointF &a, const QPointF &b) { return a.x() * b.y() - a.y() * b.x(); }
qreal length(const QPointF &a) { return std::hypot(a.x(), a.y()); }
qreal distance(const QPointF &a, const QPointF &b) { return length(a - b); }

/// Difference of two angles, in -pi..pi
qreal angleDiff(qreal a, qreal b) { return std::remainder(a - b, 2 * M_PI); }

QPointF rotated(const QPointF &p, qreal angle)
{
    const qreal c = std::cos(angle);
    const qreal s = std::sin(angle);
    return QPointF(p.x() * c - p.y() * s, p.x() * s + p.y() * c);
}

qreal distanceToSegment(const QPointF &p, const QPointF &a, const QPointF &b)
{
    const QPointF d = b - a;
    const qreal len2 = dot(d, d);
    if (len2 <= 0.0) return distance(p, a);
    return distance(p, a + d * qBound(0.0, dot(p - a, d) / len2, 1.0));
}

qreal pathLength(const Points &pts)
{
    qreal result = 0.0;
    for (int i = 1; i < pts.size(); i++) result += distance(pts[i - 1], pts[i]);
    return result;
}

qreal diagonal(const Points &pts)
{
    qreal x1 = pts[0].x(), x2 = x1, y1 = pts[0].y(), y2 = y1;
    for (const QPointF &p : pts) {
        x1 = qMin(x1, p.x());
        x2 = qMax(x2, p.x());
        y1 = qMin(y1, p.y());
        y2 = qMax(y2, p.y());
    }
    return std::hypot(x2 - x1, y2 - y1);
}

/// Drop points closer than \p minStep, so that the pen trembling in one spot
/// while it is being held doesn't count as drawing. The real end is kept.
Points withoutJitter(const Points &pts, qreal minStep)
{
    Points result;
    for (const QPointF &p : pts) {
        if (result.isEmpty() || distance(result.last(), p) >= minStep) result << p;
    }
    if (result.size() > 1) {
        result.last() = pts.last();
    }
    return result;
}

Points resampled(const Points &pts, int count)
{
    const qreal step = pathLength(pts) / (count - 1);
    Points result;
    result.reserve(count);
    result << pts.first();

    qreal travelled = 0.0;
    for (int i = 1; i < pts.size() && result.size() < count - 1; i++) {
        const qreal segment = distance(pts[i - 1], pts[i]);
        while (segment > 0.0 && travelled + segment >= step * result.size() && result.size() < count - 1) {
            const qreal t = (step * result.size() - travelled) / segment;
            result << pts[i - 1] + (pts[i] - pts[i - 1]) * t;
        }
        travelled += segment;
    }
    result << pts.last();
    return result;
}

/// Ramer-Douglas-Peucker; collects indices of the kept points between first and last
void simplify(const Points &pts, int first, int last, qreal epsilon, QVector<int> *corners)
{
    qreal worst = 0.0;
    int index = -1;
    for (int i = first + 1; i < last; i++) {
        const qreal d = distanceToSegment(pts[i], pts[first], pts[last]);
        if (d > worst) {
            worst = d;
            index = i;
        }
    }
    if (index < 0 || worst <= epsilon) return;
    simplify(pts, first, index, epsilon, corners);
    *corners << index;
    simplify(pts, index, last, epsilon, corners);
}

/// Line fitted to points first..last by total least squares
struct FittedLine {
    QPointF centre;
    QPointF direction;
};

FittedLine fitLine(const Points &pts, int first, int last)
{
    QPointF c;
    const int n = last - first + 1;
    for (int i = first; i <= last; i++) c += pts[i];
    c /= n;
    qreal xx = 0, xy = 0, yy = 0;
    for (int i = first; i <= last; i++) {
        const QPointF d = pts[i] - c;
        xx += d.x() * d.x();
        xy += d.x() * d.y();
        yy += d.y() * d.y();
    }
    const qreal angle = 0.5 * std::atan2(2 * xy, xx - yy);
    return {c, QPointF(std::cos(angle), std::sin(angle))};
}

bool intersection(const FittedLine &a, const FittedLine &b, QPointF *result)
{
    const qreal d = cross(a.direction, b.direction);
    if (qAbs(d) < 0.15) return false; // nearly parallel
    *result = a.centre + a.direction * (cross(b.centre - a.centre, b.direction) / d);
    return true;
}

/// How much of the turn at \p index happens right there (a corner: close
/// to 1), as opposed to being spread along the neighbourhood (a curve)
qreal sharpness(const Points &pts, int prev, int index, int next, bool closed)
{
    const int n = pts.size();
    const int window = qMax(3, n / 24);
    auto at = [&](int i) { return closed ? pts[((i % n) + n) % n] : pts[qBound(0, i, n - 1)]; };

    const QPointF in = at(index) - at(prev);
    const QPointF out = at(next) - at(index);
    const qreal full = qAbs(angleDiff(std::atan2(out.y(), out.x()), std::atan2(in.y(), in.x())));
    if (full < 0.05) return 0.0;

    // Compare directions a little way before and after the corner
    const QPointF localIn = at(index - window / 2) - at(index - window / 2 - window);
    const QPointF localOut = at(index + window / 2 + window) - at(index + window / 2);
    const qreal local = qAbs(angleDiff(std::atan2(localOut.y(), localOut.x()), std::atan2(localIn.y(), localIn.x())));
    return local / full;
}

qreal cornerAngle(const QPointF &prev, const QPointF &corner, const QPointF &next)
{
    const QPointF a = corner - prev;
    const QPointF b = next - corner;
    return qAbs(angleDiff(std::atan2(b.y(), b.x()), std::atan2(a.y(), a.x())));
}

/// Angle moved onto the closest multiple of \p step if it is within \p tolerance
qreal snappedAngle(qreal angle, qreal step, qreal tolerance)
{
    const qreal nearest = std::round(angle / step) * step;
    return qAbs(angle - nearest) <= tolerance ? nearest : angle;
}

const qreal lineSnapStep = qDegreesToRadians(45.0);
const qreal lineSnapTolerance = qDegreesToRadians(3.0);

// ---------------------------------------------------------------- open shapes

/// Arc through both ends of the stroke that rises \p sagitta above the chord
Points makeArc(const QPointF &a, const QPointF &b, qreal sagitta, qreal step)
{
    const QPointF chord = b - a;
    const qreal half = length(chord) / 2;
    const QPointF normal(-chord.y() / (2 * half), chord.x() / (2 * half));
    // half of the angle covered, from the inscribed angle at the top of the arc
    const qreal halfSweep = 2 * std::atan2(qAbs(sagitta), half);
    const qreal radius = half / std::sin(halfSweep);
    const qreal sign = sagitta < 0 ? -1.0 : 1.0;
    const QPointF centre = (a + b) / 2 + normal * (sagitta - sign * radius);
    const QPointF top = normal * (sign * radius);

    const int count = qBound(12, qCeil(radius * 2 * halfSweep / step), 720);
    Points result;
    for (int i = 0; i <= count; i++) {
        const qreal angle = halfSweep * (2.0 * i / count - 1.0);
        result << centre + rotated(top, sign * angle);
    }
    // rotation direction depends on the side; make sure we go from a to b
    if (distance(result.first(), a) > distance(result.last(), a)) {
        std::reverse(result.begin(), result.end());
    }
    result.first() = a;
    result.last() = b;
    return result;
}

struct ArcFit {
    bool valid {false};
    qreal sagitta {0.0};
    qreal error {std::numeric_limits<qreal>::max()}; ///< largest distance to the stroke
};

ArcFit fitArc(const Points &pts)
{
    ArcFit best;
    const QPointF a = pts.first();
    const QPointF b = pts.last();
    const QPointF chord = b - a;
    const qreal c = length(chord);
    if (c <= 0.0) return best;
    const QPointF normal(-chord.y() / c, chord.x() / c);

    qreal low = 0.0, high = 0.0;
    for (const QPointF &p : pts) {
        const qreal h = dot(p - a, normal);
        low = qMin(low, h);
        high = qMax(high, h);
    }
    const qreal peak = high > -low ? high : low;
    if (qFuzzyIsNull(peak)) return best;

    auto errorFor = [&](qreal sagitta) {
        const qreal radius = (c * c / 4 + sagitta * sagitta) / (2 * qAbs(sagitta));
        const QPointF centre = (a + b) / 2 + normal * (sagitta - (sagitta < 0 ? -radius : radius));
        qreal worst = 0.0;
        for (const QPointF &p : pts) worst = qMax(worst, qAbs(distance(p, centre) - radius));
        return worst;
    };
    // The error has a single minimum near the measured height
    for (int i = -20; i <= 20; i++) {
        const qreal sagitta = peak * (1.0 + i * 0.01);
        const qreal error = errorFor(sagitta);
        if (error < best.error) best = {true, sagitta, error};
    }
    return best;
}

/// Replace corners of the drawn path by intersections of lines fitted to its
/// sides: hand-drawn corners are rounded and overshoot
Points refinedCorners(const Points &pts, const QVector<int> &corners, bool closed)
{
    const int n = pts.size();
    Points unrolled = pts;
    if (closed) unrolled += pts;

    const int sides = closed ? corners.size() : corners.size() - 1;
    QVector<FittedLine> lines;
    for (int i = 0; i < sides; i++) {
        const int from = corners[i];
        int to = corners[(i + 1) % corners.size()];
        if (closed && to <= from) to += n;
        const int margin = qMin((to - from) / 5, (to - from - 1) / 2);
        lines << fitLine(unrolled, from + margin, to - margin);
    }

    Points result;
    for (int i = 0; i < corners.size(); i++) {
        const QPointF drawn = pts[corners[i]];
        QPointF crossing = drawn;
        if (closed || (i > 0 && i < corners.size() - 1)) {
            const FittedLine &before = lines[(i + sides - 1) % sides];
            const FittedLine &after = lines[i % sides];
            const qreal shortest = qMin(distance(drawn, pts[corners[(i + corners.size() - 1) % corners.size()]]),
                                        distance(drawn, pts[corners[(i + 1) % corners.size()]]));
            if (!intersection(before, after, &crossing) || distance(crossing, drawn) > 0.35 * shortest) {
                crossing = drawn;
            }
        }
        result << crossing;
    }
    return result;
}

KisStudioShape recognizeOpen(const Points &pts, qreal size, const KisStudioShapeRecognizer::Options &options)
{
    KisStudioShape shape;
    const QPointF a = pts.first();
    const QPointF b = pts.last();
    const qreal chord = distance(a, b);

    shape.anchor = a;
    shape.grip = b;

    qreal deviation = 0.0;
    for (const QPointF &p : pts) deviation = qMax(deviation, distanceToSegment(p, a, b));

    if (deviation < qMax(0.05 * chord, 2.0 * options.pixelSize) && pathLength(pts) < 1.2 * chord) {
        shape = KisStudioShapeRecognizer::makeLine(a, b);
        return options.perfect ? shape.adjusted(b, true) : shape;
    }

    const ArcFit arc = fitArc(pts);

    QVector<int> corners;
    corners << 0;
    simplify(pts, 0, pts.size() - 1, 0.05 * size, &corners);
    corners << pts.size() - 1;

    // Pen-down and pen-up hooks show up as tiny sides; ignore them
    for (int i = corners.size() - 2; i > 0; i--) {
        const bool shortSide = distance(pts[corners[i]], pts[corners[i - 1]]) < 0.08 * size
            || distance(pts[corners[i]], pts[corners[i + 1]]) < 0.08 * size;
        const qreal turn = cornerAngle(pts[corners[i - 1]], pts[corners[i]], pts[corners[i + 1]]);
        if (shortSide || turn < qDegreesToRadians(18.0)) corners.remove(i);
    }

    bool sharp = corners.size() > 2 && corners.size() <= 9;
    for (int i = 1; sharp && i < corners.size() - 1; i++) {
        sharp = sharpness(pts, corners[i - 1], corners[i], corners[i + 1], false) > 0.72;
    }
    qreal polylineError = std::numeric_limits<qreal>::max();
    if (sharp) {
        polylineError = 0.0;
        for (int i = 1; i < corners.size(); i++) {
            for (int j = corners[i - 1]; j <= corners[i]; j++) {
                polylineError = qMax(polylineError, distanceToSegment(pts[j], pts[corners[i - 1]], pts[corners[i]]));
            }
        }
    }

    if (arc.valid && arc.error < 0.05 * size && arc.error < 1.6 * polylineError) {
        shape.type = KisStudioShape::Arc;
        shape.path = makeArc(a, b, arc.sagitta, 3.0 * options.pixelSize);
    } else if (sharp && polylineError < 0.07 * size) {
        shape.type = KisStudioShape::Polyline;
        shape.path = refinedCorners(pts, corners, false);
    }
    return shape;
}

// -------------------------------------------------------------- closed shapes

struct EllipseFit {
    QPointF centre;
    qreal a {0.0};
    qreal b {0.0};
    qreal angle {0.0};
    qreal error {std::numeric_limits<qreal>::max()}; ///< average distance to the stroke
    qreal signedArea {0.0};
};

/// Ellipse with the same area moments as the inside of the drawn loop. Much
/// calmer than fitting a conic to the points themselves.
EllipseFit fitEllipse(const Points &loop)
{
    EllipseFit fit;
    qreal area = 0, cx = 0, cy = 0;
    const QPointF origin = loop.first();
    const int n = loop.size();
    for (int i = 0; i < n; i++) {
        const QPointF p = loop[i] - origin, q = loop[(i + 1) % n] - origin;
        const qreal k = cross(p, q);
        area += k / 2;
        cx += (p.x() + q.x()) * k / 6;
        cy += (p.y() + q.y()) * k / 6;
    }
    fit.signedArea = area;
    if (qFuzzyIsNull(area)) return fit;
    fit.centre = origin + QPointF(cx, cy) / area;

    qreal xx = 0, xy = 0, yy = 0;
    for (int i = 0; i < n; i++) {
        const QPointF p = loop[i] - fit.centre, q = loop[(i + 1) % n] - fit.centre;
        const qreal k = cross(p, q);
        xx += (p.x() * p.x() + p.x() * q.x() + q.x() * q.x()) * k / 12;
        yy += (p.y() * p.y() + p.y() * q.y() + q.y() * q.y()) * k / 12;
        xy += (p.x() * q.y() + 2 * p.x() * p.y() + 2 * q.x() * q.y() + q.x() * p.y()) * k / 24;
    }
    xx /= area;
    yy /= area;
    xy /= area;
    const qreal mean = (xx + yy) / 2;
    const qreal spread = std::hypot((xx - yy) / 2, xy);
    if (mean - spread <= 0) return fit;
    fit.a = 2 * std::sqrt(mean + spread);
    fit.b = 2 * std::sqrt(mean - spread);
    fit.angle = 0.5 * std::atan2(2 * xy, xx - yy);

    qreal sum = 0.0;
    for (const QPointF &p : loop) {
        const QPointF q = rotated(p - fit.centre, -fit.angle);
        const qreal r = std::hypot(q.x() / fit.a, q.y() / fit.b);
        // distance along the ray from the centre
        sum += r > 0 ? length(q) * qAbs(1.0 - 1.0 / r) : fit.b;
    }
    fit.error = sum / n;
    return fit;
}

QVector<int> loopCorners(const Points &loop, const QPointF &centre, qreal size)
{
    const int n = loop.size();
    int start = 0;
    for (int i = 1; i < n; i++) {
        if (distance(loop[i], centre) > distance(loop[start], centre)) start = i;
    }
    Points unrolled = loop.mid(start) + loop.mid(0, start);
    unrolled << unrolled.first();

    QVector<int> corners;
    corners << 0;
    simplify(unrolled, 0, n, 0.055 * size, &corners);
    for (int &c : corners) c = (c + start) % n;
    std::sort(corners.begin(), corners.end());

    // Remove false corners, flattest first
    while (corners.size() > 3) {
        const int count = corners.size();
        int worst = -1;
        qreal worstScore = 1.0;
        for (int i = 0; i < count; i++) {
            const QPointF prev = loop[corners[(i + count - 1) % count]];
            const QPointF here = loop[corners[i]];
            const QPointF next = loop[corners[(i + 1) % count]];
            const qreal turn = cornerAngle(prev, here, next) / qDegreesToRadians(25.0);
            const qreal side = qMin(distance(prev, here), distance(here, next)) / (0.14 * size);
            // of two corners drawn close together, drop the flatter one
            const qreal score = side < 1.0 ? qMin(side, 0.5 * turn) : turn;
            if (score < worstScore) {
                worstScore = score;
                worst = i;
            }
        }
        if (worst < 0) break;
        corners.remove(worst);
    }
    return corners;
}

qreal polygonError(const Points &loop, const Points &polygon)
{
    qreal sum = 0.0;
    for (const QPointF &p : loop) {
        qreal nearest = std::numeric_limits<qreal>::max();
        for (int i = 0; i < polygon.size(); i++) {
            nearest = qMin(nearest, distanceToSegment(p, polygon[i], polygon[(i + 1) % polygon.size()]));
        }
        sum += nearest;
    }
    return sum / loop.size();
}

bool isConvex(const Points &loop, const QVector<int> &corners)
{
    const int n = corners.size();
    int left = 0;
    for (int i = 0; i < n; i++) {
        const QPointF a = loop[corners[i]], b = loop[corners[(i + 1) % n]], c = loop[corners[(i + 2) % n]];
        if (cross(b - a, c - b) > 0) left++;
    }
    return left == 0 || left == n;
}

/// Straighten a four-sided polygon whose corners are all nearly square
bool makeRectangle(Points *corners, bool perfect, bool *isSquare)
{
    Points &c = *corners;
    qreal sumCos = 0.0, sumSin = 0.0;
    QPointF centre;
    for (int i = 0; i < 4; i++) {
        const qreal turn = cornerAngle(c[(i + 3) % 4], c[i], c[(i + 1) % 4]);
        if (qAbs(turn - M_PI_2) > qDegreesToRadians(15.0)) return false;
        const QPointF side = c[(i + 1) % 4] - c[i];
        // four sides differ by 90 degrees each; multiplying by 4 makes them agree
        const qreal angle = 4 * std::atan2(side.y(), side.x());
        sumCos += length(side) * std::cos(angle);
        sumSin += length(side) * std::sin(angle);
        centre += c[i] / 4;
    }
    qreal angle = std::atan2(sumSin, sumCos) / 4;
    if (perfect) angle = snappedAngle(angle, M_PI_2, qDegreesToRadians(6.0));

    qreal halfWidth = 0.0, halfHeight = 0.0;
    for (const QPointF &p : c) {
        const QPointF q = rotated(p - centre, -angle);
        halfWidth += qAbs(q.x()) / 4;
        halfHeight += qAbs(q.y()) / 4;
    }
    *isSquare = perfect && qMin(halfWidth, halfHeight) > 0.9 * qMax(halfWidth, halfHeight);
    if (*isSquare) halfWidth = halfHeight = (halfWidth + halfHeight) / 2;

    for (QPointF &p : c) {
        const QPointF q = rotated(p - centre, -angle);
        p = centre + rotated(QPointF(q.x() < 0 ? -halfWidth : halfWidth, q.y() < 0 ? -halfHeight : halfHeight), angle);
    }
    return true;
}

/// Closed path through the corners that starts next to where the pen went down
Points closedPath(const Points &corners, const QPointF &start)
{
    int first = 0;
    for (int i = 1; i < corners.size(); i++) {
        if (distance(corners[i], start) < distance(corners[first], start)) first = i;
    }
    Points path = corners.mid(first) + corners.mid(0, first);
    path << path.first();
    return path;
}

KisStudioShape recognizeClosed(const Points &loop, qreal size, const KisStudioShapeRecognizer::Options &options)
{
    KisStudioShape shape;
    EllipseFit ellipse = fitEllipse(loop);
    // A line drawn there and back encloses next to nothing
    if (qAbs(ellipse.signedArea) < 0.03 * size * size || ellipse.a <= 0.0) return shape;

    const QVector<int> corners = loopCorners(loop, ellipse.centre, size);
    Points polygon;
    qreal error = std::numeric_limits<qreal>::max();
    qreal sharp = 0.0;
    qreal dullest = 1.0;
    if (corners.size() >= 3 && corners.size() <= 6 && (corners.size() == 3 || isConvex(loop, corners))) {
        polygon = refinedCorners(loop, corners, true);
        error = polygonError(loop, polygon);
        const int count = corners.size();
        for (int i = 0; i < count; i++) {
            const qreal corner =
                sharpness(loop, corners[(i + count - 1) % count], corners[i], corners[(i + 1) % count], true);
            sharp += corner / count;
            dullest = qMin(dullest, corner);
        }
    }

    const bool polygonFits = error < 0.03 * size && sharp > 0.75 && dullest > 0.5;
    // Ramanujan's perimeter; a spiral goes round more than once
    const qreal h = std::pow((ellipse.a - ellipse.b) / (ellipse.a + ellipse.b), 2);
    const qreal perimeter = M_PI * (ellipse.a + ellipse.b) * (1 + 3 * h / (10 + std::sqrt(4 - 3 * h)));
    const bool ellipseFits = ellipse.error < 0.035 * size && pathLength(loop) < 1.2 * perimeter;

    if (polygonFits && (!ellipseFits || error < 0.9 * ellipse.error)) {
        shape.type = KisStudioShape::Polygon;
        if (polygon.size() == 3) {
            shape.type = KisStudioShape::Triangle;
        } else if (polygon.size() == 4) {
            bool isSquare = false;
            shape.type = !makeRectangle(&polygon, options.perfect, &isSquare) ? KisStudioShape::Quadrilateral
                : isSquare                                                    ? KisStudioShape::Square
                                                                              : KisStudioShape::Rectangle;
        }
        shape.path = closedPath(polygon, loop.first());
        shape.anchor = QPointF();
        for (const QPointF &p : polygon) shape.anchor += p / polygon.size();
    } else if (ellipseFits) {
        shape.type = KisStudioShape::Ellipse;
        if (options.perfect) {
            if (ellipse.b > 0.88 * ellipse.a) {
                shape.type = KisStudioShape::Circle;
                ellipse.a = ellipse.b = std::sqrt(ellipse.a * ellipse.b);
            } else {
                ellipse.angle = snappedAngle(ellipse.angle, M_PI_2, qDegreesToRadians(6.0));
            }
        }
        // Start where the pen went down and go the same way round, so that
        // pressure changes stay where they were drawn
        const QPointF s = rotated(loop.first() - ellipse.centre, -ellipse.angle);
        const qreal startAngle = std::atan2(s.y() / ellipse.b, s.x() / ellipse.a);
        const qreal direction = ellipse.signedArea < 0 ? -1.0 : 1.0;
        const int count = qBound(48, qCeil(2 * M_PI * ellipse.a / (3.0 * options.pixelSize)), 1440);
        for (int i = 0; i <= count; i++) {
            const qreal t = startAngle + direction * 2 * M_PI * i / count;
            shape.path << ellipse.centre
                    + rotated(QPointF(ellipse.a * std::cos(t), ellipse.b * std::sin(t)), ellipse.angle);
        }
        shape.anchor = ellipse.centre;
    }
    return shape;
}

/// Cut the loop out of a stroke that returns to its start, dropping the short
/// tails that stick out when the ends cross instead of meeting
bool findLoop(const Points &pts, qreal size, Points *loop)
{
    const int n = pts.size();
    int from = 0, to = n - 1;
    qreal best = distance(pts.first(), pts.last());
    for (int i = 0; i < n / 5; i++) {
        for (int j = n - 1; j > n * 7 / 10; j--) {
            // prefer keeping the whole stroke unless cutting is clearly better
            const qreal d = distance(pts[i], pts[j]) + 0.15 * size * (i + n - 1 - j) / n;
            if (d < best) {
                best = d;
                from = i;
                to = j;
            }
        }
    }
    if (best > 0.17 * size) return false;
    *loop = resampled(pts.mid(from, to - from + 1) << pts[from], n);
    loop->removeLast();
    return true;
}
}

KisStudioShape KisStudioShape::adjusted(const QPointF &newGrip, bool snapAngles) const
{
    const QPointF before = grip - anchor;
    const QPointF after = newGrip - anchor;
    const qreal lengthBefore = length(before);
    if (!isValid() || lengthBefore <= 0.0 || length(after) <= 0.0) return *this;

    const qreal scale = length(after) / lengthBefore;
    const qreal angleBefore = std::atan2(before.y(), before.x());
    qreal angleAfter = std::atan2(after.y(), after.x());
    qreal rotation = angleDiff(angleAfter, angleBefore);
    if (snapAngles) {
        if (type == Line) {
            rotation = snappedAngle(angleAfter, lineSnapStep, lineSnapTolerance) - angleBefore;
        } else {
            rotation = snappedAngle(rotation, lineSnapStep, qDegreesToRadians(5.0));
        }
    }

    KisStudioShape result = *this;
    for (QPointF &p : result.path) p = anchor + rotated(p - anchor, rotation) * scale;
    result.grip = anchor + rotated(before, rotation) * scale;
    return result;
}

KisStudioShape KisStudioShapeRecognizer::makeLine(const QPointF &start, const QPointF &end)
{
    KisStudioShape shape;
    shape.type = KisStudioShape::Line;
    shape.path << start << end;
    shape.anchor = start;
    shape.grip = end;
    return shape;
}

KisStudioShape KisStudioShapeRecognizer::recognize(const QVector<QPointF> &stroke, const Options &options)
{
    if (stroke.size() < 2) return KisStudioShape();

    const Points clean = withoutJitter(stroke, 1.5 * options.pixelSize);
    if (clean.size() < 2) return KisStudioShape();

    const qreal size = diagonal(clean);
    if (size < 24.0 * options.pixelSize) return KisStudioShape();

    const Points pts = resampled(clean, 192);

    Points loop;
    KisStudioShape shape =
        findLoop(pts, size, &loop) ? recognizeClosed(loop, size, options) : recognizeOpen(pts, size, options);
    if (shape.isClosed()) shape.grip = pts.last();
    return shape;
}

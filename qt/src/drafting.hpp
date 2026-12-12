#pragma once
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 ArtCraft Team and the CADCraft contributors.
// C++ adaptation of CADCraft 8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0:
// engine/src/snap.rs (grid_snap, finish, snap_score), render/src/dim/linear.rs
// (aligned feet, text fit and line breaks), dim/arrowheads.rs (ArchTick),
// ui-egui/src/canvas/grid.rs (adaptive).
#include <QLineF>
#include <QSizeF>
#include <QPolygonF>
#include <QVector>
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace drafting {
inline double length(QPointF point) { return std::hypot(point.x(), point.y()); }
inline QPointF unit(QPointF point) {
    const auto magnitude = length(point);
    return magnitude > 1.0e-12 ? point / magnitude : QPointF{};
}
inline QPointF perpendicular(QPointF point) { return {-point.y(), point.x()}; }
inline double cross(QPointF a, QPointF b) { return a.x() * b.y() - a.y() * b.x(); }

inline QPointF gridSnap(QPointF point, double spacing) {
    if (spacing <= 1.0e-12) return point;
    return {std::round(point.x() / spacing) * spacing,
            std::round(point.y() / spacing) * spacing};
}
inline double adaptiveGrid(double unit, double scale, double minimum) {
    auto step = std::max(unit, 1.0e-12);
    for (int guard = 0; step * scale < minimum && guard < 40; ++guard) step *= 5.0;
    return step;
}
inline QPointF closest(QLineF line, QPointF point) {
    const auto axis = line.p2() - line.p1();
    const auto squared = QPointF::dotProduct(axis, axis);
    if (squared <= 1.0e-12) return line.p1();
    return line.p1() + axis * std::clamp(QPointF::dotProduct(point - line.p1(), axis) / squared, 0.0, 1.0);
}
enum class Snap { Endpoint, Midpoint, Intersection, Perpendicular, Nearest };
struct Hit { Snap kind; QPointF point; };

inline std::optional<Hit> objectSnap(const QVector<QLineF> &lines, QPointF cursor,
                                     double aperture, std::optional<QPointF> base = {},
                                     bool allowNearest = false) {
    std::optional<Hit> best, foot, nearest;
    auto bestScore = std::numeric_limits<double>::infinity();
    auto footScore = bestScore;
    auto nearScore = bestScore;
    auto consider = [&](Snap kind, QPointF point) {
        const auto distance = length(point - cursor);
        if (distance > aperture || !std::isfinite(distance)) return;
        const auto score = distance -
            ((kind == Snap::Endpoint || kind == Snap::Intersection) ? aperture * 0.15 : 0.0);
        if (score < bestScore) { bestScore = score; best = Hit{kind, point}; }
    };
    QVector<QLineF> nearby;
    for (const auto &line : lines) {
        consider(Snap::Endpoint, line.p1());
        consider(Snap::Endpoint, line.p2());
        consider(Snap::Midpoint, line.center());
        const auto on = closest(line, cursor);
        const auto distance = length(on - cursor);
        if (distance > aperture) continue;
        nearby.append(line);
        if (allowNearest && distance < nearScore) {
            nearScore = distance;
            nearest = Hit{Snap::Nearest, on};
        }
        if (base) {
            const auto projection = closest(line, *base);
            if (length(projection - line.p1()) > 1.0e-4 && length(projection - line.p2()) > 1.0e-4) {
                consider(Snap::Perpendicular, projection);
                if (distance < footScore) {
                    footScore = distance;
                    foot = Hit{Snap::Perpendicular, projection};
                }
            }
        }
    }
    for (qsizetype i = 0; i < nearby.size(); ++i) {
        for (auto j = i + 1; j < nearby.size(); ++j) {
            QPointF crossing;
            if (nearby[i].intersects(nearby[j], &crossing) == QLineF::BoundedIntersection)
                consider(Snap::Intersection, crossing);
        }
    }
    if (best) return best;
    if (foot) return foot;
    return nearest;
}

inline QPolygonF architecturalTick(QPointF tip,QPointF axis,double size) {
    auto direction=axis+perpendicular(axis);
    if (direction.x() < -1e-12 || (std::abs(direction.x())<=1e-12 && direction.y()<0)) direction=-direction;
    const auto t=unit(direction)*(size*.5);
    const auto w=unit(perpendicular(t))*(size/16.0);
    return {tip-t-w,tip+t-w,tip+t+w,tip-t+w};
}

struct Dimension {
    QPointF first, last, caption;
    QVector<QLineF> lines;
};
inline Dimension dimension(QPointF a, QPointF b, QPointF on, QSizeF text, double gap = 5.0) {
    const auto axis = unit(b - a);
    const auto first = on + axis * QPointF::dotProduct(a - on, axis);
    const auto last = on + axis * QPointF::dotProduct(b - on, axis);
    const auto halfExtent = (text.width() * std::abs(axis.x()) + text.height() * std::abs(axis.y())) * 0.5;
    const auto halfGap = halfExtent + gap;
    auto label = (first + last) * 0.5;
    if (length(last - first) >= 2 * halfGap) {
        return {first, last, label, {QLineF(first, label - axis * halfGap),
                                     QLineF(label + axis * halfGap, last)}};
    }
    label = last + axis * (8.0 + halfGap);
    return {first, last, label, {QLineF(first, last), QLineF(last, label - axis * halfGap)}};
}
}

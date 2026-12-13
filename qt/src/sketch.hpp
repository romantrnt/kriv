#pragma once
#include <QJsonArray>
#include <QPointF>
#include <QPolygonF>
#include <QString>
#include <optional>

namespace kriv {
struct SolvedSketch {
    QPolygonF points;
    int degreesOfFreedom;
};
QPolygonF readSketchPoints(const QJsonArray &data);
QJsonArray writeSketchPoints(const QPolygonF &points);
std::optional<SolvedSketch> solveSketch(const QPolygonF &points,const QJsonArray &constraints,QString *error);
}

#pragma once
#include "glb.hpp"
#include <QJsonArray>
#include <QPolygonF>
namespace kriv {
struct GraphPort {QString label,type;};
struct GraphField {QString key,label;double minimum,maximum,value;};
struct GraphSpec {QString title;QVector<GraphPort> inputs,outputs;QVector<GraphField> fields;};
GraphSpec objectNodeSpec(const QString &kind);
QJsonObject defaultObjectGraph(const QString &domain);
bool validateObjectGraph(const QJsonObject &,const QString &domain,QString *error=nullptr);
SurfaceMaterial evaluateMaterialGraph(const QJsonObject &graph);
QVector<Vertex> evaluateGeometryGraph(const QJsonObject &graph);
bool objectGraphDimensions(QJsonObject &item,const QJsonObject &graph,QString *error=nullptr);
QPolygonF proceduralFootprint(const QJsonObject &item,double clearance=0);
}

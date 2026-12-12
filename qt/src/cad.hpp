#pragma once
#include "glb.hpp"
#include <QPolygonF>
#include <memory>

namespace kriv {
struct CadGeometry {
    QVector<Vertex> mesh;
    QVector3D sizeMm, originMm;
    double volumeMm3=0;
    bool solid=false;
};

bool isCad(const QJsonObject &item);
QPolygonF profileMm(const QJsonObject &cad);
QPointF holeCentre(const QJsonObject &cad,const QJsonObject &hole);
QPointF cadToWorld(const QJsonObject &item,QPointF localMm);
QJsonObject profileFromWorld(const QPolygonF &points);
std::shared_ptr<const CadGeometry> evaluateCad(const QJsonObject &cad,QString *error=nullptr);
bool exportCadStep(const QJsonObject &item,const QString &path,QString *error);
}

#pragma once
#include "glb.hpp"

namespace kriv {
struct WallFace {
    int wall=-1,side=0;
    bool operator==(const WallFace &) const = default;
};

QString wallPaintLocator(const QJsonObject &room,WallFace face);
QString wallPaintKey(const QJsonObject &paint,const QString &locator,int side);
QJsonObject wallFinish(const QJsonObject &room,WallFace face);
SurfaceMaterial wallPaintMaterial(const QJsonObject &finish,const QColor &base,double length,double height);
}

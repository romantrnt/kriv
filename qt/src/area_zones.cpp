// SPDX-License-Identifier: MIT
#include "area_zones.hpp"
#include <algorithm>
#include "document.hpp"
#include "wall_layers.hpp"
#include <QSet>
#include <QCoreApplication>
#include <QLocale>
#include <cmath>
namespace kriv::areazones {
namespace {
bool fail(QString *error,const QString &message){if(error)*error=message;return false;}
QPainterPath shape(const QJsonObject &zone){QPolygonF polygon;for(const auto &v:zone.value("points").toArray())polygon.append(point(v));return polygonPath(polygon);}
}
bool validate(const QJsonObject &room,QString *error){
    if(!room.contains("areaZones"))return true;
    const auto zones=room.value("areaZones").toArray();
    if(!room.value("areaZones").isArray() || zones.size()>64)return fail(error,"Area zones must be an array of up to 64 polygons.");
    if(zones.isEmpty())return true;
    if(outline(room).size()<3)return fail(error,"Area zones require a room outline.");
    const auto floor=finishedFloorFootprint(room);QPainterPath occupied;QSet<QString> ids;
    for(const auto &value:zones){
        const auto z=value.toObject();const auto id=z.value("id").toString(),name=z.value("name").toString(),kind=z.value("kind").toString();
        if(!value.isObject() || id.isEmpty() || id.size()>80 || ids.contains(id) || name.trimmed().isEmpty() || name.size()>64 || name!=name.trimmed() || name.contains('\n') || name.contains('\r') || (kind!="interior" && kind!="balcony"))return fail(error,"Area zones need unique identities, names and an explicit interior or balcony kind.");
        ids.insert(id);const auto points=z.value("points").toArray();
        if(!z.value("points").isArray() || points.size()<3 || points.size()>64)return fail(error,"An area zone needs 3–64 corners in metres.");
        QPolygonF polygon;
        for(const auto &v:points){const auto p=v.toArray();if(!v.isArray() || p.size()!=2 || !p[0].isDouble() || !p[1].isDouble() || !std::isfinite(p[0].toDouble()) || !std::isfinite(p[1].toDouble()) || std::abs(p[0].toDouble())>30 || std::abs(p[1].toDouble())>30)return fail(error,"Area zone coordinates must be finite metres within ±30 m.");polygon.append(point(v));}
        if(area(polygon)<.0001)return fail(error,"An area zone has no measurable polygon area.");
        for(int i=0;i<polygon.size();++i){const QLineF edge(polygon[i],polygon[(i+1)%polygon.size()]);if(edge.length()<1e-6)return fail(error,"An area zone contains a zero-length edge.");for(int j=i+2;j<polygon.size();++j){if(i==0 && j==polygon.size()-1)continue;if(edge.intersects({polygon[j],polygon[(j+1)%polygon.size()]})==QLineF::BoundedIntersection)return fail(error,"An area zone intersects itself.");}}
        const auto clipped=shape(z).intersected(floor);
        if(walllayers::pathArea(clipped.intersected(occupied))>1e-8)return fail(error,"Area zones overlap on the finished floor. Define a shared boundary instead.");
        occupied=occupied.united(clipped);
    }
    return true;
}
Report report(const QJsonObject &room){
    Report r;const auto floor=finishedFloorFootprint(room);r.total=walllayers::pathArea(floor);const auto zones=room.value("areaZones").toArray();r.classified=!zones.isEmpty();QPainterPath accounted;
    for(const auto &v:zones){const auto z=v.toObject();const auto clipped=shape(z).intersected(floor).subtracted(accounted);const auto size=walllayers::pathArea(clipped);if(z.value("kind")=="interior")r.interior+=size;else if(z.value("kind")=="balcony")r.balcony+=size;else continue;accounted=accounted.united(clipped);}
    r.unclassified=std::max(0.,r.total-r.interior-r.balcony);return r;
}
QString description(const Report &r,int precision){
    precision=std::clamp(precision,0,6);
    QString text=QCoreApplication::translate("kriv::AreaZones","Finished floor: %1 m²").arg(QLocale().toString(r.total,'f',precision));
    if(r.classified){text+=QCoreApplication::translate("kriv::AreaZones","\nInterior: %1 m²\nBalcony: %2 m²").arg(QLocale().toString(r.interior,'f',precision)).arg(QLocale().toString(r.balcony,'f',precision));if(r.unclassified>1e-8)text+=QCoreApplication::translate("kriv::AreaZones","\nUnclassified: %1 m²").arg(QLocale().toString(r.unclassified,'f',precision));}
    return text;
}
}

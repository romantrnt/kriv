// SPDX-License-Identifier: MIT
#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QColor>
#include <QVector3D>
#include <cmath>
#include <algorithm>

namespace kriv {
inline bool flatTextile(const QJsonObject &item){
    const auto b=item["behavior"].toObject();
    return item["kind"]=="import" && b["type"]=="textile" && b["state"]=="flat";
}
inline bool rugTextile(const QJsonObject &item){
    return (item["kind"]=="rug" && item["textile"]!="tablecloth") || flatTextile(item);
}
inline bool catalogLight(const QJsonObject &item){
    return item["kind"]=="import" && item["behavior"].toObject()["type"]=="light";
}
inline QString placementHint(const QJsonObject &item) {
    const auto b=item.value("behavior").toObject();
    if(b["type"]=="textile")return item.value("hung").toBool()?QStringLiteral("wall"):QStringLiteral("floor");
    if(item.value("hung").toBool())return QStringLiteral("wall");
    return b.value("mount").toString(b.value("placement").toString());
}
inline bool canHangImport(const QJsonObject &item) {
    return item.value("kind")=="import" && (item.value("behavior").toObject().isEmpty() ||
           item.value("behavior").toObject().value("type")=="decor" || placementHint(item)=="wall");
}
inline bool validLightProfile(const QString &id) {
    return id=="down" || id=="up" || id=="forward" || id=="ember";
}
// Angles are full cone widths in degrees. Local +Z faces the room when
// mounted on a wall. Direction is independent of the mesh's aspect ratio.
inline bool validBeam(const QJsonObject &e) {
    if(!e.contains("direction") && !e.contains("coneDegrees"))return true;
    const auto v=e["direction"].toArray();
    const auto angle=e["coneDegrees"].toDouble(-1.);
    if(v.size()!=3 || !(angle>=4 && angle<=170))return false;
    double sq=0;
    for(auto c:v){
        if(!c.isDouble() || std::abs(c.toDouble())>1e4)return false;
        sq+=c.toDouble()*c.toDouble();
    }
    return sq>1e-10;
}
inline bool validFixtureTint(const QJsonValue &value){
    const auto text=value.toString();
    return text.size()==7 && text.startsWith('#') && QColor(text).isValid();
}
inline bool validDiffuser(const QJsonObject &mask){
    const auto material=mask["material"].toString();
    if(material.trimmed().isEmpty() || material.size()>512)return false;
    if(mask.contains("color") && !validFixtureTint(mask["color"]))return false;
    if(mask.contains("materialOccurrence") && mask["materialOccurrence"].toInt(-1)<0)return false;
    if(mask.contains("strength")){
        const auto value=mask["strength"].toDouble(-1.);
        if(!std::isfinite(value) || value<0 || value>4)return false;
    }
    if(!mask.contains("min") && !mask.contains("max"))return true;
    const auto lo=mask["min"].toArray(),hi=mask["max"].toArray();
    if(lo.size()!=3 || hi.size()!=3)return false;
    for(int i=0;i<3;i++){
        const auto a=lo[i].toDouble(-1.),z=hi[i].toDouble(-1.);
        if(!(0<=a && a<z && z<=1))return false;
    }
    return true;
}
inline bool validBehavior(const QJsonObject &b){
    if(b.contains("placement") && b.contains("mount") && b["placement"]!=b["mount"])return false;
    if(b["type"]=="decor" || (!b.contains("type") && b["placement"]=="wall")){
        for(const auto &key:b.keys())if(key!="type" && key!="placement")return false;
        return b["placement"]=="wall";
    }
    if(b["type"]=="textile"){
        const auto state=b["state"].toString(),surface=b["placement"].toString();
        const int turn=b["turn"].toInt(-1);
        const auto family=b["familyId"].toString().trimmed();
        return !family.isEmpty() && family.size()<=256 && (turn==0 || turn==90) &&
            ((surface=="floor" && (state=="flat" || state=="rolled" || state=="folded")) ||
             (surface=="wall" && state=="flat"));
    }
    if(b["type"]!="light" || !b["defaultOn"].isBool())return false;
    const auto mount=b["mount"].toString(b["placement"].toString()),src=b["anchorSource"].toString();
    if(mount!="wall" && mount!="ceiling" && mount!="floor" && mount!="surface")return false;
    if(src!="estimated" && src!="material")return false;
    const auto emitters=b["emitters"].toArray();
    if(emitters.isEmpty() || emitters.size()>8)return false;
    for(const auto entry:emitters){
        const auto light=entry.toObject();
        const auto p=light["position"].toArray();
        if(p.size()!=3 || !validBeam(light))return false;
        if(light.contains("diffuser") && !validDiffuser(light["diffuser"].toObject()))return false;
        for(const auto v:p)if(!v.isDouble() || !std::isfinite(v.toDouble()) || v.toDouble()<0 || v.toDouble()>1)return false;
        const auto intensity=light["intensity"].toDouble(-1.);
        if(!validFixtureTint(light["color"]) ||
           !std::isfinite(intensity) || intensity<0 || intensity>100)return false;
    }
    return true;
}
inline QVector3D localEmitter(const QJsonObject &item,const QJsonArray &uv){
    const auto a=item["angle"].toDouble()*std::acos(-1.)/180.;
    const auto dx=(uv.at(0).toDouble()-.5)*item["w"].toDouble();
    const auto dz=(uv.at(2).toDouble()-.5)*item["d"].toDouble();
    return {float(item["x"].toDouble()+std::cos(a)*dx+std::sin(a)*dz),
            float(item["y"].toDouble()+uv.at(1).toDouble()*item["h"].toDouble()),
            float(item["z"].toDouble()-std::sin(a)*dx+std::cos(a)*dz)};
}
struct Beam {
    QVector3D axis;
    float radians=0;
};
// Resolved only on the render/export copy. Never bake world directions into
// the catalogue or the document when moving and rotating a fixture.
inline Beam emitterBeam(const QJsonObject &item) {
    const auto preset=item["lightProfile"].toString();
    const auto v=item["direction"].toArray();
    QVector3D d;
    double width=70;
    if(preset=="down")d={0,-1,0};
    else if(preset=="up")d={0,1,0};
    else if(preset=="forward")d={0,0,1};
    else if(preset.isEmpty() && v.size()==3 && validBeam(item)){
        d={float(v[0].toDouble()),float(v[1].toDouble()),float(v[2].toDouble())};
        width=item["coneDegrees"].toDouble();
    }else return {};
    const double a=item["angle"].toDouble()*std::acos(-1.)/180.;
    return {QVector3D(float(d.x()*std::cos(a)+d.z()*std::sin(a)),d.y(),
                      float(-d.x()*std::sin(a)+d.z()*std::cos(a))).normalized(),
            float(width*std::acos(-1.)/180.)};
}
inline QJsonArray lightInstances(const QJsonArray &items,const QJsonArray &bindings){
    QJsonArray result;
    for(const auto value:items){
        const auto item=value.toObject();
        if(item["kind"]=="lamp" || item.contains("attachedLight")){result.append(item);continue;}
        if(!catalogLight(item) || !item["on"].toBool())continue;
        for(const auto entry:item["behavior"].toObject()["emitters"].toArray()){
            const auto emitter=entry.toObject();const auto p=emitter["position"].toArray();
            if(p.size()!=3)continue;
            const auto at=localEmitter(item,p);
            QJsonObject lamp{{"kind","lamp"},{"on",true},{"name",item["name"]},
                {"x",at.x()},{"y",at.y()},{"z",at.z()},{"h",0},{"angle",item["angle"]},
                {"sourceTint",emitter["color"]},{"brightness",emitter["intensity"]}};
            if(item.contains("lightProfile"))lamp["lightProfile"]=item["lightProfile"];
            if(emitter.contains("direction")){
                lamp["direction"]=emitter["direction"];lamp["coneDegrees"]=emitter["coneDegrees"];
            }
            result.append(lamp);
        }
    }
    for(const auto value:bindings){
        const auto m=value.toObject();
        if(m["type"]!="light" || !m["active"].toBool())continue;
        const auto p=m["position"].toArray();if(p.size()!=3)continue;
        bool owned=false;
        for(auto raw:items)if(raw.toObject()["id"]==m["id"] && (catalogLight(raw.toObject()) || raw.toObject()["kind"]=="lamp")){owned=true;break;}
        if(owned)continue;
        result.append(QJsonObject{{"kind","lamp"},{"on",true},{"name",m["name"].toString("Light")},
            {"x",p[0].toDouble()},{"y",p[1].toDouble()},{"z",p[2].toDouble()},{"h",0},
            {"brightness",std::clamp(m["energy"].toDouble(),0.,100.)/1.1}});
    }
    return result;
}
}

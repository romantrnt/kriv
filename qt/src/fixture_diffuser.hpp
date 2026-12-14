// SPDX-License-Identifier: MIT
#pragma once
#include "light_graph.hpp"
#include "wall_roll.hpp"
#include <QMatrix4x4>

namespace kriv {
// A shade is a local, luminous patch of a named surface, *not* an extra
// point light or a replacement for the user's material. The frame maps
// resting mesh coordinates back to the same [0,1] box as localEmitter.
// Moving/duplicating an object leaves this frame attached to its mesh.
struct FixtureDiffusers {
    struct Patch { QString material; int occurrence; QVector3D low,high,source,radiance; };
    QMatrix4x4 unitBox;
    QVector<Patch> patches;
};
inline FixtureDiffusers fixtureDiffusers(const QJsonObject &item) {
    FixtureDiffusers result;
    if(!item["on"].toBool() || !catalogLight(item))return result;
    for(const auto entry:item["behavior"].toObject()["emitters"].toArray()){
        const auto e=entry.toObject();
        const auto mask=e["diffuser"].toObject();
        if(mask.isEmpty() || !validDiffuser(mask))continue;
        const double strength=mask["strength"].toDouble(1.)*std::sqrt(e["intensity"].toDouble());
        if(!(strength>0))continue;
        const auto corner=[](const QJsonArray &v,float fallback){
            if(v.size()!=3)return QVector3D(fallback,fallback,fallback);
            return QVector3D(v.at(0).toDouble(),v.at(1).toDouble(),v.at(2).toDouble());
        };
        const auto colour=mask.contains("color")?mask["color"]:e["color"];
        const auto tint=emitterTint({{"sourceTint",colour},{"lightProfile",item["lightProfile"]}});
        result.patches.append({mask["material"].toString(),mask["materialOccurrence"].toInt(-1),
                               corner(mask["min"].toArray(),0),corner(mask["max"].toArray(),1),
                               corner(e["position"].toArray(),.5f),tint*float(strength)});
    }
    if(result.patches.isEmpty())return result;
    const auto w=item["w"].toDouble(),h=item["h"].toDouble(),d=item["d"].toDouble();
    if(!(w>0 && h>0 && d>0))return {};
    auto &m=result.unitBox;
    m.translate(.5f,.5f,.5f);
    m.scale(1./w,1./h,1./d);
    m.rotate(-wallRoll(item),0,0,1);
    m.rotate(-item["angle"].toDouble(),0,1,0);
    m.translate(-item["x"].toDouble(),-item["y"].toDouble()-h*.5,-item["z"].toDouble());
    return result;
}
}

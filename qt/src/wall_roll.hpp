// SPDX-License-Identifier: MIT
#pragma once
#include "asset_behavior.hpp"
#include <QSizeF>
#include <QtMath>

namespace kriv {
// Facing (angle) aligns local +Z with the wall normal. A wall turn is
// independent: rotate local XY about the object's centre, before yaw.
inline bool wallTurnEnabled(const QJsonObject &item) {
    return item["hung"].toBool() && (rugTextile(item) || item["kind"]=="picture") &&
           item["wallAnchor"].toObject()["wall"].toInt(-1)>=0;
}
inline double wallRoll(const QJsonObject &item) {
    if(!item["hung"].toBool())return 0.;
    return item.contains("wallAnchor") ? item["wallAnchor"].toObject()["roll"].toDouble()
                                       : item["looseRoll"].toDouble();
}
inline double toolRotation(const QJsonObject &item,bool planner) {
    return planner && wallTurnEnabled(item)?wallRoll(item):item["angle"].toDouble();
}
inline void setToolRotation(QJsonObject &item,bool planner,double degrees) {
    if(!planner || !wallTurnEnabled(item)){item["angle"]=degrees;return;}
    auto mount=item["wallAnchor"].toObject();
    const auto angle=std::remainder(degrees,360.);
    if(std::abs(angle)<1.e-8)mount.remove("roll");
    else mount["roll"]=angle;
    item["wallAnchor"]=mount;
}
inline void releaseWall(QJsonObject &item) {
    // A Free edit releases contact, not the current visual pose.
    const double roll=wallRoll(item);
    item.remove("wallAnchor");
    if(roll!=0.)item["looseRoll"]=roll;
}
inline QSizeF wallSpan(const QJsonObject &item) {
    const auto w=item["w"].toDouble(),h=item["h"].toDouble();
    const auto roll=wallRoll(item);
    if(!roll)return {w,h};
    const auto a=qDegreesToRadians(roll);
    const auto c=std::abs(std::cos(a)),s=std::abs(std::sin(a));
    return {w*c+h*s,w*s+h*c};
}
inline double wallBase(const QJsonObject &item,double spanHeight) {
    return item["y"].toDouble()+(item["h"].toDouble()-spanHeight)*.5;
}
}

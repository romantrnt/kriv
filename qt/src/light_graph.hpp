#pragma once
#include <QJsonObject>
#include "asset_behavior.hpp"
#include <QVector3D>
#include <QVector4D>
#include <QVector>

namespace kriv {
// Linear light values are shared by the viewport and standalone exporter.
struct SceneLightPreset {
    QVector3D worldColour,backdrop;
    double worldStrength,sunLux,sunAngle,key,ambient;
};
SceneLightPreset sceneLightPreset(int index,bool interior=false);
QJsonObject defaultWindowLook();
QVector3D sunVector(const QJsonObject &look);
QVector3D emitterTint(const QJsonObject &item);
QVector3D emitterPosition(const QJsonObject &item);
inline bool isLuminaire(const QJsonObject &item) {
    return item["kind"]=="lamp" || catalogLight(item) || (item["kind"]=="import" && item["attachedLight"].isObject());
}
inline bool validEmitter(const QJsonObject &settings) {
    auto bounded=[&](const char *key,double low,double high){
        return !settings.contains(key) || (settings[key].isDouble() && settings[key].toDouble()>=low && settings[key].toDouble()<=high);
    };
    return bounded("height",0,3) && bounded("kelvin",1800,7000) && bounded("power",0,30)
        && (!settings.contains("on") || settings["on"].isBool());
}
inline double emitterPower(const QJsonObject &item) {
    return item["attachedLight"].toObject()["power"].toDouble(item["brightness"].toDouble(1.));
}
bool validWindowLook(const QJsonObject &look);
struct WindowOpening { QVector3D inward; double width, height; bool crossbar=true; };
QVector<QVector4D> windowEmitters(const QJsonObject &room,QVector<WindowOpening> *openings=nullptr);
struct LightSettings { double gain=1, kelvin=4700; QVector3D colour={1,.87f,.69f}; };
QJsonObject defaultLightGraph();
bool validLightGraph(const QJsonObject &graph);
LightSettings evaluateLightGraph(const QJsonObject &room);
}

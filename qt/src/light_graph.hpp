#pragma once
#include <QJsonObject>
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
bool validWindowLook(const QJsonObject &look);
QVector<QVector4D> windowEmitters(const QJsonObject &room);
struct LightSettings { double gain=1, kelvin=4700; QVector3D colour={1,.87f,.69f}; };
QJsonObject defaultLightGraph();
bool validLightGraph(const QJsonObject &graph);
LightSettings evaluateLightGraph(const QJsonObject &room);
}

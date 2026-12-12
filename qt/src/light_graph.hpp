#pragma once
#include <QJsonObject>
#include <QVector3D>

namespace kriv {
struct LightSettings { double gain=1, kelvin=4700; QVector3D colour={1,.87f,.69f}; };
QJsonObject defaultLightGraph();
bool validLightGraph(const QJsonObject &graph);
LightSettings evaluateLightGraph(const QJsonObject &room);
}

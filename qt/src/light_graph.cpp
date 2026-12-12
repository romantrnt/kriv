#include "light_graph.hpp"
#include <QHash>
#include <QJsonArray>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace kriv {
namespace {
QJsonObject node(QString id,QString kind,int x,int y,double gain=1,double kelvin=4700) {
    return {{"id",id},{"kind",kind},{"x",x},{"y",y},{"gain",gain},{"kelvin",kelvin}};
}
QHash<QString,QJsonObject> nodesOf(const QJsonObject &graph) {
    QHash<QString,QJsonObject> nodes;
    for (const auto &entry : graph.value("nodes").toArray()) {
        const auto item=entry.toObject();
        nodes.insert(item.value("id").toString(),item);
    }
    return nodes;
}
QVector3D tint(double kelvin) {
    const float warm=std::clamp(float((4700-kelvin)/3000),-.85f,1.0f);
    return {std::min(1.0f,1.0f+.33f*warm),std::min(1.0f,.87f-.22f*warm),
            std::min(1.0f,.69f-.48f*warm)};
}
}

QJsonObject defaultLightGraph() {
    return {{"nodes",QJsonArray{node("source","source",0,0),node("gain","gain",200,0),
                              node("temperature","temperature",200,160),node("output","output",410,130)}},
            {"links",QJsonObject{{"gain","source"},{"output","gain"},{"color","temperature"}}}};
}
bool validLightGraph(const QJsonObject &graph) {
    const auto entries=graph.value("nodes").toArray();
    if (entries.isEmpty() || entries.size()>24 || !graph.value("links").isObject()) return false;
    const auto nodes=nodesOf(graph);
    if (nodes.size()!=entries.size() || nodes.value("output").value("kind")!="output") return false;
    const auto links=graph.value("links").toObject();
    for (auto i=nodes.constBegin();i!=nodes.constEnd();++i) {
        const auto &n=i.value();
        if (i.key().isEmpty() || i.key()=="color") return false;
        const auto kind=n.value("kind").toString();
        if (kind!="source" && kind!="gain" && kind!="temperature" && !(kind=="output" && i.key()=="output"))
            return false;
        const auto energy=n.value("gain").toDouble(-1);
        const auto input=n.value("input").toDouble(1);
        const auto degrees=n.value("kelvin").toDouble();
        if (energy<0 || energy>8 || input<0 || input>8 || degrees<1800 || degrees>10000 ||
            std::abs(n.value("x").toDouble())>30000 || std::abs(n.value("y").toDouble())>30000) return false;
    }
    for (auto i=links.constBegin();i!=links.constEnd();++i) {
        const auto from=i.value().toString();
        const auto source=nodes.value(from).value("kind").toString();
        if (i.key()=="color") {
            if (source!="temperature") return false;
            continue;
        }
        const auto target=nodes.value(i.key()).value("kind").toString();
        if ((source!="source" && source!="gain") || (target!="gain" && target!="output") || i.key()==from)
            return false;
        QSet<QString> visited{i.key()};
        auto step=from;
        while (!step.isEmpty()) {
            if (visited.contains(step)) return false;
            visited.insert(step);
            step=links.value(step).toString();
        }
    }
    return true;
}
LightSettings evaluateLightGraph(const QJsonObject &room) {
    auto graph=room.value("lightGraph").toObject();
    if (!validLightGraph(graph)) graph=defaultLightGraph();
    const auto nodes=nodesOf(graph);
    const auto links=graph.value("links").toObject();
    LightSettings light;
    light.kelvin=nodes.value(links.value("color").toString()).value("kelvin").toDouble(4700);
    light.colour=tint(light.kelvin);
    auto upstream=links.value("output").toString();
    if (upstream.isEmpty()) light.gain=nodes.value("output").value("gain").toDouble(1);
    while (!upstream.isEmpty()) {
        const auto n=nodes.value(upstream);
        light.gain*=n.value("gain").toDouble(1);
        upstream=links.value(upstream).toString();
        if (upstream.isEmpty() && n.value("kind")=="gain") light.gain*=n.value("input").toDouble(1);
    }
    light.gain=std::clamp(light.gain,0.0,12.0);
    return light;
}
}

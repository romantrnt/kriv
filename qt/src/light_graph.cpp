#include "light_graph.hpp"
#include <QPolygonF>
#include <QLineF>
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

SceneLightPreset sceneLightPreset(int index,bool interior) {
    if(!interior) {
        switch(std::clamp(index,0,2)) {
        case 1:return {{.58f,.65f,.76f},{},.68,936,.05,.52,.61};
        case 2:return {{.58f,.65f,.76f},{},.12,144,.05,.08,.18};
        default:return {{.58f,.65f,.76f},{},.55,1944,.05,1.08,.46};
        }
    }
    switch(std::clamp(index,0,2)) {
    case 1: return {{.72f,.76f,.82f},{.075f,.10f,.12f},.95,550,.35,.35,.74};
    case 2: return {{.40f,.50f,.72f},{.028f,.042f,.065f},.80,90,.20,.07,.38};
    default:return {{.66f,.72f,.82f},{.095f,.14f,.16f},.85,1800,.035,1.0,.62};
    }
}

QVector3D emitterTint(const QJsonObject &item) {
    if(item["lightProfile"]=="ember")return {1.f,.145f,.038f};
    if(item.contains("sourceTint")){
        const auto col=QColor(item["sourceTint"].toString());
        // The manifest stores display hex colours. Both the GL shader and
        // the scene exporters operate on linear light, just like glTF.
        const auto linear=[](float c){return c<=.04045f?c/12.92f:std::pow((c+.055f)/1.055f,2.4f);};
        return {linear(col.redF()),linear(col.greenF()),linear(col.blueF())};
    }
    const auto params=item["attachedLight"].toObject();
    return params.isEmpty()?QVector3D(1,.72f,.41f):tint(params["kelvin"].toDouble(3000.));
}
QVector3D emitterPosition(const QJsonObject &item) {
    const auto h=item["attachedLight"].toObject()["height"].toDouble(.83);
    return {float(item["x"].toDouble()),float(item["y"].toDouble()+item["h"].toDouble()*h),float(item["z"].toDouble())};
}
QVector3D sunVector(const QJsonObject &look) {
    if(!look.contains("azimuth") && !look.contains("altitude"))return QVector3D(-.48f,.82f,-.43f).normalized();
    const double yaw=look["azimuth"].toDouble(228.)*std::acos(-1.)/180.;
    const double pitch=look["altitude"].toDouble(52.)*std::acos(-1.)/180.;
    return {float(std::sin(yaw)*std::cos(pitch)),float(std::sin(pitch)),float(std::cos(yaw)*std::cos(pitch))};
}
QJsonObject defaultWindowLook(){return {{"exposure",.35},{"windows",2.05},{"lamps",2.15},
    {"azimuth",210.},{"altitude",41.},{"sky",.94},{"softness",5.},{"sun",1.32}};}
bool validWindowLook(const QJsonObject &look) {
    auto optional=[&](const char *k,double lo,double hi){
        return !look.contains(k)||(look[k].isDouble()&&look[k].toDouble()>=lo&&look[k].toDouble()<=hi);
    };
    if(!optional("azimuth",0,360)||!optional("altitude",1,89)||!optional("sky",0,4)
       ||!optional("softness",.1,30)||!optional("sun",0,4))return false;
    for(auto key:{"exposure","windows","lamps"}){
        const auto v=look.value(key);
        if(!v.isDouble() || v.toDouble()<(QStringView(u"exposure")==QLatin1String(key)?-4.:0.) || v.toDouble()>4.)return false;
    }
    return true;
}
QVector<QVector4D> windowEmitters(const QJsonObject &room,QVector<WindowOpening> *openings) {
    if(openings)openings->clear();
    QVector<QVector4D> emitters;
    const auto look=room["windowLook"].toObject();
    if(room["renderStyle"]!="interior" || !validWindowLook(look))return emitters;
    QPolygonF p;
    for(auto raw:room["points"].toArray()){
        auto a=raw.toArray();if(a.size()!=2)return {};
        p<<QPointF(a.at(0).toDouble(),a.at(1).toDouble());
    }
    for(auto raw:room["windows"].toArray()){
        const auto w=raw.toObject();const int index=w["wall"].toInt(-1);
        if(index<0 || index>=p.size() || emitters.size()>=8)continue;
        const QLineF line(p[index],p[(index+1)%p.size()]);if(line.length()<.001)continue;
        const auto at=line.pointAt(w["offset"].toDouble()/line.length());
        QPointF n(-line.dy()/line.length(),line.dx()/line.length());
        if(!p.containsPoint(at+n*.01,Qt::OddEvenFill))n=-n;
        const auto centre=at+n*(room["thickness"].toDouble()*.5+.12);
        const double h=w["height"].toDouble(),y=w["sill"].toDouble()+h*.5;
        const double area=std::clamp(h*w["width"].toDouble(),0.,8.);
        const double power=area*look["windows"].toDouble()*(room["lighting"].toInt()==2?.08:1.);
        if(power>0) {
            emitters.append(QVector4D(centre.x(),y,centre.y(),power));
            if(openings)openings->append(WindowOpening{{float(n.x()),0,float(n.y())},w["width"].toDouble(),h,w["crossbar"].toBool(true)});
        }
    }
    return emitters;
}
QJsonObject defaultLightGraph() {
    return {{"nodes",QJsonArray{node("source","source",0,0),node("gain","gain",320,0),
                              node("temperature","temperature",320,200),node("output","output",800,110)}},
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
        if (n.contains("clamp") && (kind!="gain" || !n.value("clamp").isBool())) return false;
        if (n.contains("color")) {
            const auto rgb=n.value("color").toArray();
            if (kind!="output" || rgb.size()!=3) return false;
            for (const auto &channel : rgb)
                if (!channel.isDouble() || channel.toDouble()<0 || channel.toDouble()>1) return false;
        }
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
    const auto output=nodes.value("output");
    const auto temperature=links.value("color").toString();
    if (temperature.isEmpty()) {
        const auto rgb=output.value("color").toArray();
        light.colour=rgb.size()==3?QVector3D(rgb[0].toDouble(),rgb[1].toDouble(),rgb[2].toDouble()):QVector3D(1,1,1);
    } else {
        light.kelvin=nodes.value(temperature).value("kelvin").toDouble(4700);
        light.colour=tint(light.kelvin);
    }
    auto upstream=links.value("output").toString();
    light.gain=output.value("gain").toDouble(1);
    QVector<QJsonObject> multipliers;
    while (!upstream.isEmpty()) {
        const auto n=nodes.value(upstream);
        if (n.value("kind")=="gain") {
            multipliers.append(n);
            light.gain=n.value("input").toDouble(1);
        } else {
            light.gain=n.value("gain").toDouble(1);
        }
        upstream=links.value(upstream).toString();
    }
    // Each Multiply owns its Clamp. Evaluate from the source towards the output.
    for (auto i=multipliers.crbegin();i!=multipliers.crend();++i) {
        light.gain*=i->value("gain").toDouble(1);
        if (i->value("clamp").toBool()) light.gain=std::clamp(light.gain,0.0,1.0);
    }
    light.gain=std::clamp(light.gain,0.0,12.0);
    return light;
}
}

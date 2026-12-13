// SPDX-License-Identifier: MIT
#include "wall_layers.hpp"
#include "document.hpp"
#include "drafting.hpp"
#include <QColor>
#include <QSet>
#include <cmath>
#include <algorithm>
namespace kriv::walllayers {
using namespace drafting;
namespace {
bool reject(QString *error,const QString &message) {if(error)*error=message;return false;}
bool text(const QJsonValue &value,int maximum=64) {
    const auto s=value.toString();return value.isString() && !s.isEmpty() && s.size()<=maximum &&
        s==s.trimmed() && !s.contains('\n') && !s.contains('\r');
}
bool number(const QJsonValue &value,double low,double high) {
    return value.isDouble() && std::isfinite(value.toDouble()) && value.toDouble()>=low && value.toDouble()<=high;
}
QPainterPath band(const QLineF &axis,QPointF normal,double near,double far,double extend) {
    const auto direction=unit(axis.p2()-axis.p1());
    const auto a=axis.p1()-direction*extend,b=axis.p2()+direction*extend;
    return polygonPath({a+normal*near,b+normal*near,b+normal*far,a+normal*far});
}
QPainterPath cutOpenings(QPainterPath path,const QJsonObject &room,int wall,double y) {
    const auto axis=wallAxis(room,wall);const auto direction=unit(axis.p2()-axis.p1());
    for(const auto &opening:roomOpenings(room,wall)) {
        const auto o=opening.data;const double bottom=opening.ref.window?o.value("sill").toDouble():0;
        if(y<bottom || y>=bottom+o.value("height").toDouble())continue;
        const double at=o.value("offset").toDouble(),half=o.value("width").toDouble()*.5;
        const QLineF span(axis.p1()+direction*(at-half),axis.p1()+direction*(at+half));
        path=path.subtracted(band(span,inwardNormal(room,wall),-4,4,0));
    }
    return path.simplified();
}
QJsonObject coreMaterial(const QJsonObject &room) {
    return {{"name","Wall core"},{"color",room.value("wallColor").toString("#c4b9a4")},{"roughness",.9}};
}
}
bool enabled(const QJsonObject &room) {return !room.value("wallLayers").toArray().isEmpty();}
QJsonArray stack(const QJsonObject &room,int wall,bool positive) {
    for(const auto &value:room.value("wallLayers").toArray()) {
        const auto s=value.toObject();
        if(s.value("wall").toInt()==wall && s.value("side").toString()==(positive?"positive":"negative"))return s.value("layers").toArray();
    }
    return {};
}
double total(const QJsonObject &room,int wall,bool positive) {
    double sum=0;for(const auto &value:stack(room,wall,positive))sum+=value.toObject().value("thickness").toDouble();return sum;
}
QPolygonF offsetOutline(const QJsonObject &room,bool outside,bool finished) {
    const auto vertices=outline(room);QPolygonF result;
    const double half=room.value("thickness").toDouble()*.5,sign=outside?-1:1;
    const auto line=[&](int i) {
        const double depth=half+(finished?total(room,i,!outside):0);
        const auto shift=inwardNormal(room,i)*(sign*depth);
        return QLineF(vertices[i]+shift,vertices[(i+1)%vertices.size()]+shift);
    };
    for(int i=0;i<vertices.size();++i) {
        const auto previous=line((i+vertices.size()-1)%vertices.size()),next=line(i);QPointF join;
        if(previous.intersects(next,&join)==QLineF::NoIntersection)join=next.p1();
        result.append(join);
    }
    return result;
}
bool validate(const QJsonObject &room,QString *error) {
    if(!room.contains("wallLayers"))return true;
    if(!room.value("wallLayers").isArray())return reject(error,"Wall layers must be an array.");
    const auto assignments=room.value("wallLayers").toArray();
    const int wallCount=outline(room).size()+room.value("partitions").toArray().size();
    if(assignments.size()>2*wallCount)return reject(error,"A wall side can have one layer stack.");
    QSet<QString> sides,ids;int count=0;
    for(const auto &raw:assignments) {
        const auto s=raw.toObject();const auto index=s.value("wall");const int wall=index.toInt(-1);const auto side=s.value("side").toString();
        if(!raw.isObject() || !number(index,0,wallCount-1) || index.toDouble()!=wall || (side!="positive" && side!="negative"))return reject(error,"Select an existing wall and side for each layer stack.");
        const auto key=QString::number(wall)+side;
        if(sides.contains(key))return reject(error,"A wall side has duplicate layer stacks.");
        sides.insert(key);
        const auto layers=s.value("layers").toArray();
        if(!s.value("layers").isArray() || layers.isEmpty() || layers.size()>8)return reject(error,"A wall side needs 1–8 layers.");
        double sum=0;
        for(const auto &v:layers) {
            const auto l=v.toObject();const auto id=l.value("id").toString();const auto material=l.value("material").toObject();
            if(!v.isObject() || !text(l.value("id"),80) || ids.contains(id) || !text(l.value("name")))return reject(error,"Layer names and unique identities must be valid single-line text.");
            if(!number(l.value("thickness"),.0005,.2))return reject(error,"Layer thickness must be between 0.5 and 200 mm.");
            const auto color=material.value("color").toString();
            if(!l.value("material").isObject() || !text(material.value("name")) || color.size()!=7 || !color.startsWith('#') || !QColor(color).isValid() || !number(material.value("roughness"),0,1))return reject(error,"Each layer needs a material name, #RRGGBB colour and roughness from 0 to 1.");
            ids.insert(id);sum+=l.value("thickness").toDouble();++count;
        }
        if(sum>.30000001)return reject(error,"Layers on one wall side must total at most 300 mm.");
    }
    if(count>128)return reject(error,"A room supports up to 128 wall layers.");
    if(!enabled(room))return true;
    if(outline(room).size()<3)return reject(error,"Create a room before adding wall layers.");
    const auto openings=roomOpenings(room);
    if(openings.size()>64)return reject(error,"Layered rooms support up to 64 openings.");
    for(const auto &opening:openings){
        const auto o=opening.data;const double sill=opening.ref.window?o.value("sill").toDouble():0;
        if(!number(o.value("offset"),0,60) || !number(o.value("width"),.001,60) || !number(o.value("height"),.001,room.value("height").toDouble()) ||
           !std::isfinite(sill) || sill<0 || (opening.ref.window && o.contains("sill") && !number(o.value("sill"),0,room.value("height").toDouble())) || sill+o.value("height").toDouble()>room.value("height").toDouble()+1e-8)
            return reject(error,"An opening must have finite dimensions and fit within the layered wall height.");
    }
    const auto vertices=outline(room);
    for(int i=0;i<vertices.size();++i) {
        const int previous=(i+vertices.size()-1)%vertices.size();
        if(std::abs(cross(unit(vertices[i]-vertices[previous]),unit(vertices[(i+1)%vertices.size()]-vertices[i])))<1e-8 &&
           (std::abs(total(room,i,true)-total(room,previous,true))>1e-8 || std::abs(total(room,i,false)-total(room,previous,false))>1e-8))
            return reject(error,"Collinear wall segments need matching layer depths at their join.");
    }
    for(const bool outside:{false,true}) {
        const auto polygon=offsetOutline(room,outside,true);const auto base=outline(room);
        if(polygon.size()!=base.size() || area(polygon)<.25)return reject(error,"The layers leave too little room or an invalid corner.");
        for(int i=0;i<polygon.size();++i) {
            if(!std::isfinite(polygon[i].x()) || !std::isfinite(polygon[i].y()) || length(polygon[i]-base[i])>3)return reject(error,"The layer join is too long for this corner.");
            const QLineF edge(polygon[i],polygon[(i+1)%polygon.size()]);
            if(edge.length()<.005)return reject(error,"The layers collapse a wall edge.");
            if(QPointF::dotProduct(edge.p2()-edge.p1(),base[(i+1)%base.size()]-base[i])<=0)return reject(error,"The layers reverse a finished wall edge.");
            for(int j=i+2;j<polygon.size();++j) {
                if(i==0 && j==polygon.size()-1)continue;
                if(edge.intersects({polygon[j],polygon[(j+1)%polygon.size()]})==QLineF::BoundedIntersection)return reject(error,"The layer outlines intersect. Reduce the thickness.");
            }
        }
    }
    return true;
}
QVector<Piece> section(const QJsonObject &room,double y) {
    QVector<Piece> result;const double height=room.value("height").toDouble();
    if(y<0 || y>=height || outline(room).isEmpty())return result;
    const int perimeter=outline(room).size(),count=perimeter+room.value("partitions").toArray().size();
    const double half=room.value("thickness").toDouble()*.5;
    const auto inside=polygonPath(offsetOutline(room,false,false));
    const auto outside=polygonPath(offsetOutline(room,true,false));
    const auto coreInner=offsetOutline(room,false,false),coreOuter=offsetOutline(room,true,false);
    const auto finishedInner=offsetOutline(room,false,true),finishedOuter=offsetOutline(room,true,true);
    const auto outerFinish=polygonPath(offsetOutline(room,true,true));
    QPainterPath occupied;occupied.setFillRule(Qt::WindingFill);
    // Core owns the joints first. Every later layer gets disjoint coverage.
    for(int wall=0;wall<count;++wall) {
        const auto axis=wallAxis(room,wall);
        auto raw=wall<perimeter?polygonPath({coreOuter[wall],coreOuter[(wall+1)%perimeter],coreInner[(wall+1)%perimeter],coreInner[wall]}):band(axis,inwardNormal(room,wall),-half,half,0).intersected(inside);
        raw=cutOpenings(raw,room,wall,y).subtracted(occupied).simplified();
        if(raw.isEmpty())continue;
        result.append({wall,true,{},"Wall core",coreMaterial(room),raw,0,height});occupied=occupied.united(raw);
    }
    for(int wall=0;wall<count;++wall)for(const bool positive:{true,false}) {
        double depth=half;const double sign=positive?1:-1;const auto normal=inwardNormal(room,wall);
        for(const auto &value:stack(room,wall,positive)) {
            const auto layer=value.toObject();const double next=depth+layer.value("thickness").toDouble();
            auto axis=wallAxis(room,wall);
            if(wall<perimeter) {
                const auto d=unit(axis.p2()-axis.p1());double low=0,high=axis.length();
                for(const auto &contour:{coreInner,coreOuter,finishedInner,finishedOuter}) {
                    low=std::min(low,QPointF::dotProduct(contour[wall]-axis.p1(),d));
                    high=std::max(high,QPointF::dotProduct(contour[(wall+1)%perimeter]-axis.p1(),d));
                }
                axis={axis.p1()+d*low,axis.p1()+d*high};
            }
            auto raw=band(axis,normal,sign*depth,sign*next,0);
            if(wall>=perimeter || positive)raw=raw.intersected(inside);
            else raw=raw.intersected(outerFinish).subtracted(outside);
            raw=cutOpenings(raw,room,wall,y).subtracted(occupied).simplified();
            if(!raw.isEmpty()) {result.append({wall,false,layer.value("id").toString(),layer.value("name").toString(),layer.value("material").toObject(),raw,0,height});occupied=occupied.united(raw);}
            depth=next;
        }
    }
    return result;
}
QVector<Piece> geometry(const QJsonObject &room) {
    const double height=room.value("height").toDouble();
    QVector<double> heights{0,height};
    for(const auto &opening:roomOpenings(room)) {
        const double bottom=opening.ref.window?opening.data.value("sill").toDouble():0;
        heights<<std::clamp(bottom,0.0,height)<<std::clamp(bottom+opening.data.value("height").toDouble(),0.0,room.value("height").toDouble());
    }
    std::sort(heights.begin(),heights.end());heights.erase(std::unique(heights.begin(),heights.end()),heights.end());
    QVector<Piece> result;
    for(int i=1;i<heights.size();++i) {
        if(heights[i]-heights[i-1]<1e-8)continue;
        auto slices=section(room,(heights[i]+heights[i-1])*.5);
        for(auto &piece:slices){piece.bottom=heights[i-1];piece.top=heights[i];result.append(std::move(piece));}
    }
    return result;
}
QPainterPath solidFootprint(const QJsonObject &room,double y,bool partitionsOnly) {
    QPainterPath result;for(const auto &piece:section(room,y))if(!partitionsOnly || piece.wall>=outline(room).size())result=result.united(piece.footprint);return result.simplified();
}
QPainterPath obstacle(const QJsonObject &room,int wall,double bottom,double top) {
    QPainterPath result;for(const auto &piece:geometry(room))if(piece.wall==wall && piece.bottom<top && piece.top>bottom)result=result.united(piece.footprint);return result.simplified();
}
double pathArea(const QPainterPath &path) {
    QVector<QLineF> edges;QVector<double> levels;
    for(const auto &polygon:path.simplified().toSubpathPolygons())for(int i=0;i<polygon.size();++i) {
        const auto a=polygon[i],b=polygon[(i+1)%polygon.size()];if(a.y()==b.y())continue;edges.append({a,b});levels<<a.y()<<b.y();
    }
    std::sort(levels.begin(),levels.end());levels.erase(std::unique(levels.begin(),levels.end()),levels.end());double result=0;
    for(int i=1;i<levels.size();++i) {
        const double low=levels[i-1],high=levels[i],mid=(low+high)*.5;QVector<double> crossings;
        for(const auto &edge:edges)if(mid>std::min(edge.y1(),edge.y2()) && mid<std::max(edge.y1(),edge.y2()))crossings.append(edge.x1()+(mid-edge.y1())*edge.dx()/edge.dy());
        std::sort(crossings.begin(),crossings.end());for(int j=1;j<crossings.size();j+=2)result+=(crossings[j]-crossings[j-1])*(high-low);
    }
    return result;
}
}

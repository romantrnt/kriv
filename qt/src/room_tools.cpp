#include "room_tools.hpp"
#include "document.hpp"
#include "wall_roll.hpp"
#include "drafting.hpp"
#include "wall_layers.hpp"
#include <QHash>
#include <QSet>
#include <QtMath>
#include <algorithm>

namespace kriv {
using namespace drafting;

QLineF wallAxis(const QJsonObject &room,int wall) {
    const auto outside=outline(room);
    const auto partitions=room.value("partitions").toArray();
    if (wall<0 || wall>=outside.size()+partitions.size()) return {};
    if (wall<outside.size()) return {outside[wall],outside[(wall+1)%outside.size()]};
    const auto partition=partitions[wall-outside.size()].toObject();
    return {point(partition.value("a")),point(partition.value("b"))};
}
QVector<RoomOpening> roomOpenings(const QJsonObject &room,int wall) {
    QVector<RoomOpening> result;
    for (const auto window : {false,true}) {
        const auto entries=room.value(window?"windows":"doors").toArray();
        for (int i=0;i<entries.size();++i) {
            const auto entry=entries[i].toObject();
            const auto location=entry.value("wall").toInt(-2);
            if (wall<0 || wall==location) result.append({{location,i,window},entry});
        }
    }
    const auto partitions=room.value("partitions").toArray();
    const auto outerCount=outline(room).size();
    for (int i=0;i<partitions.size();++i) {
        const auto door=partitions[i].toObject().value("door").toObject();
        const int location=outerCount+i;
        if (!door.isEmpty() && (wall<0 || wall==location))
            result.append({{location,0,false},door});
    }
    return result;
}
QPointF inwardNormal(const QJsonObject &room,int wall) {
    const auto axis=wallAxis(room,wall);
    auto normal=perpendicular(unit(axis.p2()-axis.p1()));
    const auto corners=outline(room);
    if (wall<corners.size() && !corners.containsPoint(axis.center()+normal*.02,Qt::OddEvenFill))
        normal=-normal;
    return normal;
}
QPointF doorTip(const QJsonObject &room,const RoomOpening &opening,double angle,QPointF *hingeOut) {
    const auto axis=wallAxis(room,opening.ref.wall);
    auto forward=unit(axis.p2()-axis.p1());
    const auto width=opening.data.value("width").toDouble(), offset=opening.data.value("offset").toDouble();
    const auto right=opening.data.value("rightHinge").toBool();
    const auto hinge=axis.p1()+forward*(offset+(right?.5:-.5)*width);
    if (hingeOut) *hingeOut=hinge;
    if (right) forward=-forward;
    auto inward=inwardNormal(room,opening.ref.wall);
    if (opening.data.value("outward").toBool()) inward=-inward;
    const auto radians=qDegreesToRadians(angle);
    return hinge+width*(forward*std::cos(radians)+inward*std::sin(radians));
}
namespace {
struct Obstacle { QPainterPath shape; QString name; };
QVector<Obstacle> obstacles(const QJsonObject &room,const QJsonArray &objects,double height,int wallIgnored=-1) {
    QVector<Obstacle> result;
    for (const auto &entry : objects) {
        const auto item=entry.toObject();
        const auto h=wallSpan(item).height(),bottom=wallBase(item,h);
        if (item.value("solid").toBool(true) && bottom<height && bottom+h>0)
            result.append({objectFootprint(item),item.value("name").toString()});
    }
    const auto count=outline(room).size();
    for (int wall=0;wall<count+room.value("partitions").toArray().size();++wall) {
        if (wall==wallIgnored) continue;
        if(walllayers::enabled(room)) {
            auto shape=walllayers::obstacle(room,wall,0,height);
            if(!shape.isEmpty())result.append({shape,wall<count?QString("Wall %1").arg(wall+1):QString("Partition %1").arg(wall-count+1)});
            continue;
        }
        const auto axis=wallAxis(room,wall);
        const auto unitAxis=unit(axis.p2()-axis.p1());
        const auto across=perpendicular(unitAxis)*room.value("thickness").toDouble()*.5;
        QVector<QPair<double,double>> gaps;
        for (const auto &opening : roomOpenings(room,wall)) {
            if (opening.ref.window || opening.data.value("height").toDouble()<height-.001) continue;
            const auto offset=opening.data.value("offset").toDouble(), half=opening.data.value("width").toDouble()*.5;
            gaps.append({offset-half,offset+half});
        }
        std::sort(gaps.begin(),gaps.end());
        double start=0;
        gaps.append({axis.length(),axis.length()});
        for (const auto &gap : gaps) {
            if (gap.first>start) {
                const auto a=axis.p1()+unitAxis*start, b=axis.p1()+unitAxis*gap.first;
                const auto name=wall<count?QString("Wall %1").arg(wall+1):QString("Partition %1").arg(wall-count+1);
                result.append({polygonPath({a-across,b-across,b+across,a+across}),name});
            }
            start=std::max(start,gap.second);
        }
    }
    return result;
}
}
DoorCheck checkDoor(const QJsonObject &room,const QJsonArray &objects,const RoomOpening &door) {
    DoorCheck result;
    if (door.ref.window || door.data.isEmpty()) return result;
    result.exists=true;
    const auto width=door.data.value("width").toDouble();
    const auto solids=obstacles(room,objects,door.data.value("height").toDouble(),door.ref.wall);
    const auto pad=2*width*std::sin(qDegreesToRadians(.125))+.0001;
    for (int step=0;step<=180;++step) {
        const auto tip=doorTip(room,door,step*.5,&result.hinge);
        const auto direction=unit(tip-result.hinge), across=perpendicular(direction)*(.0175+pad);
        const auto a=result.hinge-direction*pad, b=tip+direction*pad;
        const auto leaf=polygonPath({a-across,b-across,b+across,a+across});
        for (const auto &obstacle : solids) {
            if (!leaf.intersects(obstacle.shape)) continue;
            result.degrees=step*.5;
            result.blockedBy=obstacle.name;
            result.leaf=tip;
            return result;
        }
    }
    result.leaf=doorTip(room,door,90,&result.hinge);
    return result;
}
PassageCheck checkPassage(const QJsonObject &room,const QJsonArray &items,double width) {
    PassageCheck result;
    const auto shell=outline(room);
    const auto bounds=shell.boundingRect();
    const auto floor=polygonPath(shell);
    const auto solid=obstacles(room,items,1.8);
    const auto n=qCeil(bounds.width()/result.spacing), m=qCeil(bounds.height()/result.spacing);
    if (n<=0 || m<=0) return result;
    QVector<bool> free(n*m,false);
    auto world=[&](int x,int y) { return bounds.topLeft()+QPointF((x+.5)*result.spacing,(y+.5)*result.spacing); };
    auto square=[&](QPointF at) { return QRectF(at-QPointF(width*.5,width*.5),QSizeF(width,width)); };
    for (int y=0;y<m;++y) for (int x=0;x<n;++x) {
        const auto area=square(world(x,y));
        if (!floor.contains(area)) continue;
        bool blocked=false;
        for (const auto &o : solid) {
            if (o.shape.boundingRect().intersects(area) && o.shape.intersects(area)) { blocked=true; break; }
        }
        if (!blocked) { free[y*n+x]=true; ++result.free; }
    }
    QVector<int> frontier;
    for (const auto &opening : roomOpenings(room)) {
        if (opening.ref.window || opening.ref.wall>=shell.size() ||
            opening.data.value("width").toDouble()+1e-6<width || opening.data.value("height").toDouble()<1.8) continue;
        const auto axis=wallAxis(room,opening.ref.wall);
        const auto door=axis.p1()+unit(axis.p2()-axis.p1())*opening.data.value("offset").toDouble();
        const auto in=door+inwardNormal(room,opening.ref.wall)*(width*.5+room.value("thickness").toDouble()*.5);
        int candidate=-1;
        double nearest=2*result.spacing;
        for (int i=0;i<free.size();++i) {
            if (!free[i]) continue;
            const auto distance=length(world(i%n,i/n)-in);
            if (distance<nearest) { nearest=distance; candidate=i; }
        }
        if (candidate>=0) { frontier.append(candidate); free[candidate]=false; }
    }
    result.entry=!frontier.isEmpty();
    for (int head=0;head<frontier.size();++head) {
        const auto cell=frontier[head];
        const auto x=cell%n,y=cell/n;
        const auto from=world(x,y);
        result.reachable.append(from);
        for (const auto delta : {QPoint(-1,0),QPoint(1,0),QPoint(0,-1),QPoint(0,1)}) {
            const auto next=QPoint(x,y)+delta;
            if (next.x()<0 || next.x()>=n || next.y()<0 || next.y()>=m) continue;
            const auto index=next.y()*n+next.x();
            if (!free[index]) continue;
            const auto route=square((from+world(next.x(),next.y()))*.5);
            bool blocked=false;
            for (const auto &o : solid) {
                if (o.shape.boundingRect().intersects(route) && o.shape.intersects(route)) { blocked=true; break; }
            }
            if (!blocked) { free[index]=false; frontier.append(index); }
        }
    }
    return result;
}
bool updateOpening(QJsonObject &room,OpeningRef ref,QJsonObject value,QString *error) {
    const auto axis=wallAxis(room,ref.wall);
    const auto outlineCount=outline(room).size();
    auto reject=[&](const QString &text) { if (error) *error=text; return false; };
    if (axis.isNull()) return reject("Choose a wall first.");
    if (!value.isEmpty()) {
        const auto width=value.value("width").toDouble(), offset=value.value("offset").toDouble();
        const auto height=value.value("height").toDouble(), sill=value.value("sill").toDouble();
        if (width<.25 || height<.25 || sill<0 || offset-width*.5<.0499 ||
            offset+width*.5>axis.length()-.0499 || sill+height>room.value("height").toDouble()+.0001)
            return reject("The opening needs 50 mm at each end and must fit below the ceiling.");
        for (const auto &other : roomOpenings(room,ref.wall)) {
            if (other.ref==ref) continue;
            if (ref.wall>=outlineCount) return reject("This partition already has a door.");
            const auto o=other.data;
            if (std::abs(offset-o.value("offset").toDouble())<(width+o.value("width").toDouble())*.5+.02)
                return reject("Leave at least 20 mm between openings along this wall.");
        }
    }
    if (ref.wall>=outlineCount) {
        if (ref.window) return reject("A partition can have a door. Choose an exterior wall for a window.");
        auto parts=room.value("partitions").toArray();
        const auto index=ref.wall-outlineCount;
        auto part=parts[index].toObject();
        if (value.isEmpty()) part.remove("door"); else part.insert("door",value);
        parts.replace(index,part);
        room.insert("partitions",parts);
        return true;
    }
    const auto *key=ref.window?"windows":"doors";
    auto entries=room.value(key).toArray();
    if (value.isEmpty()) {
        if (ref.index<0 || ref.index>=entries.size()) return false;
        entries.removeAt(ref.index);
    } else {
        value.insert("wall",ref.wall);
        if (ref.index>=0 && ref.index<entries.size()) entries.replace(ref.index,value);
        else entries.append(value);
    }
    room.insert(key,entries);
    return true;
}
}

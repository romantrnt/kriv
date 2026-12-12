#include "document.hpp"
#include "drafting.hpp"
#include "glb.hpp"
#include "light_graph.hpp"
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>
#include <QUuid>
#include <QtMath>
#include <algorithm>

namespace kriv {
using namespace drafting;

const QVector<CatalogItem> &catalog() {
    static const QVector<CatalogItem> items{
        {"sofa","Sofa",2.1,.90,.85,"#b26548"}, {"table","Coffee table",1.2,.7,.42,"#927849"},
        {"chair","Armchair",.78,.8,.92,"#6b9290"}, {"bed","Bed",1.6,2,.62,"#a79a88"},
        {"shelf","Bookshelf",1.2,.42,1.7,"#738b80"}, {"lamp","Floor lamp",.45,.45,1.5,"#d9ad58"},
        {"plant","Plant",.65,.65,1.25,"#456952"}, {"rug","Rug",2.4,1.7,.015,"#98715b"},
        {"desk","Desk",1.3,.65,.76,"#98704b"}, {"cabinet","Sideboard",1.5,.42,.72,"#987059"},
        {"side_table","Side table",.50,.50,.52,"#87573a"}, {"stool","Stool",.42,.42,.47,"#68716b"},
        {"books","Books",.24,.17,.065,"#b59e7b"}, {"vase","Vase",.18,.18,.25,"#567f7a"},
        {"radio","Radio",.32,.14,.20,"#4c5558"}, {"picture","Picture",.55,.045,.70,"#c09a66"}
    };
    return items;
}
QPointF point(const QJsonValue &value) {
    const auto pair = value.toArray();
    return {pair.at(0).toDouble(), pair.at(1).toDouble()};
}
QJsonArray jsonPoint(QPointF value) { return {value.x(), value.y()}; }
QPolygonF outline(const QJsonObject &room) {
    QPolygonF result;
    for (const auto &entry : room.value("points").toArray()) result.append(point(entry));
    return result;
}
QPolygonF footprint(const QJsonObject &item, double clearance) {
    const QPointF center(item.value("x").toDouble(), item.value("z").toDouble());
    const auto w = item.value("w").toDouble() / 2.0 + clearance;
    const auto d = item.value("d").toDouble() / 2.0 + clearance;
    const auto radians = qDegreesToRadians(-item.value("angle").toDouble());
    const auto c = std::cos(radians);
    const auto s = std::sin(radians);
    QPolygonF polygon;
    for (const auto &p : {QPointF(-w,-d), QPointF(w,-d), QPointF(w,d), QPointF(-w,d)})
        polygon.append(center + QPointF(p.x()*c - p.y()*s,p.x()*s + p.y()*c));
    return polygon;
}
QPainterPath polygonPath(const QPolygonF &polygon) {
    QPainterPath path;
    path.addPolygon(polygon);
    path.closeSubpath();
    return path;
}
static double signedArea(const QPolygonF &polygon) {
    double sum = 0.0;
    for (qsizetype i=0; i<polygon.size(); ++i)
        sum += cross(polygon[i], polygon[(i+1) % polygon.size()]);
    return sum * 0.5;
}
double area(const QPolygonF &polygon) { return std::abs(signedArea(polygon)); }

QPolygonF insideOutline(const QJsonObject &room) {
    const auto outer = outline(room);
    QPolygonF inner;
    const auto half = room.value("thickness").toDouble() / 2.0;
    const auto direction = signedArea(outer) >= 0 ? half : -half;
    for (qsizetype i=0; i<outer.size(); ++i) {
        const auto a = outer[(i+outer.size()-1)%outer.size()];
        const auto b = outer[i];
        const auto c = outer[(i+1)%outer.size()];
        const auto first = perpendicular(unit(b-a))*direction;
        const auto second = perpendicular(unit(c-b))*direction;
        QPointF join;
        if (QLineF(a+first,b+first).intersects(QLineF(b+second,c+second),&join) == QLineF::NoIntersection)
            join = b + second;
        inner.append(join);
    }
    return inner;
}
QLineF insideEdge(const QJsonObject &room, int edge) {
    const auto polygon = insideOutline(room);
    if (edge < 0 || edge >= polygon.size()) return {};
    return {polygon[edge], polygon[(edge+1)%polygon.size()]};
}
static QPainterPath strip(QPointF a, QPointF b, double halfWidth) {
    const auto across = perpendicular(unit(b-a))*halfWidth;
    return polygonPath({a-across,b-across,b+across,a+across});
}
double finishedArea(const QJsonObject &room) {
    auto floor = polygonPath(insideOutline(room));
    for (const auto &value : room.value("partitions").toArray()) {
        const auto part = value.toObject();
        const auto a = point(part.value("a"));
        const auto b = point(part.value("b"));
        const auto axis = unit(b-a);
        const auto half = room.value("thickness").toDouble() * .5;
        const auto door = part.value("door").toObject();
        if (door.isEmpty()) {
            floor = floor.subtracted(strip(a,b,half));
        } else {
            const auto center = door.value("offset").toDouble();
            const auto radius = door.value("width").toDouble()*.5;
            floor = floor.subtracted(strip(a,a+axis*(center-radius),half));
            floor = floor.subtracted(strip(a+axis*(center+radius),b,half));
        }
    }
    double result = 0;
    for (const auto &contour : floor.toFillPolygons()) result += area(contour);
    return result;
}

static bool fail(QString *error, const QString &message) {
    if (error) *error = message;
    return false;
}
static bool validPoint(const QJsonValue &value) {
    const auto pair = value.toArray();
    return pair.size()==2 && pair[0].isDouble() && pair[1].isDouble() &&
           std::abs(pair[0].toDouble()) <= 30.0 && std::abs(pair[1].toDouble()) <= 30.0;
}
static bool validRoom(const QJsonObject &room, QString *error) {
    const auto entries = room.value("points").toArray();
    if (entries.size()<3 || entries.size()>24)
        return fail(error,"A room needs 3–24 corners.");
    for (const auto &entry : entries)
        if (!validPoint(entry)) return fail(error,"Wall coordinates must be numeric and within ±30 m.");
    const auto height=room.value("height").toDouble();
    const auto thickness=room.value("thickness").toDouble();
    if (height<2 || height>6 || thickness<.06 || thickness>.50)
        return fail(error,"Ceiling height or wall thickness is out of range.");
    const auto corners=outline(room);
    if (area(corners)<1) return fail(error,"The outline needs at least 1 m².");
    for (int i=0;i<corners.size();++i) {
        const QLineF wall(corners[i],corners[(i+1)%corners.size()]);
        if (wall.length()<.1999) return fail(error,"Wall edges must be at least 200 mm.");
        for (int j=i+2;j<corners.size();++j) {
            if (i==0 && j==corners.size()-1) continue;
            if (wall.intersects(QLineF(corners[j],corners[(j+1)%corners.size()]))==QLineF::BoundedIntersection)
                return fail(error,"The walls intersect.");
        }
    }
    for (const auto *key : {"doors","windows"}) {
        for (const auto &raw : room.value(key).toArray()) {
            const auto opening = raw.toObject();
            const auto index = opening.value("wall").toInt(-1);
            if (index<0 || index>=corners.size()) return fail(error,"An opening has no wall.");
            const auto center=opening.value("offset").toDouble();
            const auto half=opening.value("width").toDouble()*.5;
            const auto span=QLineF(corners[index],corners[(index+1)%corners.size()]).length();
            if (half<=0 || center-half<.0499 || center+half>span-.0499)
                return fail(error,"The change would leave an opening beyond its wall.");
        }
    }
    return true;
}
static bool validDocument(const QJsonObject &json, QString *error) {
    if (json.value("version").toInt()!=1 || json.value("units").toString()!="m" ||
        !json.value("name").isString() || !json.value("room").isObject() ||
        !json.value("objects").isArray() || !json.value("assets").isObject())
        return fail(error,"Expected a version 1 .kriv room in metres.");
    if (!validRoom(json.value("room").toObject(),error)) return false;
    QSet<QString> seen;
    const auto objects=json.value("objects").toArray();
    if (objects.size()>300) return fail(error,"The document exceeds 300 objects.");
    for (const auto &entry : objects) {
        const auto item=entry.toObject();
        const auto id=item.value("id").toString();
        if (id.isEmpty() || seen.contains(id) || !item.value("kind").isString())
            return fail(error,"Object identities in the document are invalid.");
        seen.insert(id);
        for (const auto *field : {"x","y","z","w","d","h","angle"}) {
            if (!item.value(field).isDouble() || !std::isfinite(item.value(field).toDouble()))
                return fail(error,"An object has invalid dimensions or coordinates.");
        }
        for (const auto *field : {"w","d","h"})
            if (item.value(field).toDouble()<=0 || item.value(field).toDouble()>30)
                return fail(error,"An object has invalid dimensions.");
    }
    return true;
}

class Edit final : public QUndoCommand {
public:
    Edit(Document &model, QJsonObject next, QString name, QString selection)
        : QUndoCommand(std::move(name)), model(model), previous(model.data()),
          next(std::move(next)), previousSelection(model.selection()), nextSelection(std::move(selection)) {}
    void redo() override { model.apply(next,nextSelection); }
    void undo() override { model.apply(previous,previousSelection); }
private:
    Document &model;
    QJsonObject previous,next;
    QString previousSelection,nextSelection;
};

Document::Document(QObject *parent) : QObject(parent), undo(this) {}
bool Document::load(const QString &path, QString *error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return fail(error,file.errorString());
    if (file.size()>40'000'000) return fail(error,"The document exceeds 40 MB.");
    QJsonParseError parse;
    const auto next=QJsonDocument::fromJson(file.readAll(),&parse).object();
    if (parse.error!=QJsonParseError::NoError) return fail(error,parse.errorString());
    if (!validDocument(next,error)) return false;
    undo.clear();
    m_path=path.startsWith(":/") ? QString{} : path;
    apply(next,{});
    emit replaced();
    return true;
}
bool Document::recover(const QString &snapshot,QString *error) {
    if (!load(snapshot,error)) return false;
    m_path.clear();
    undo.resetClean();
    return true;
}
bool Document::save(const QString &path, QString *error) {
    if (!validDocument(m_data,error)) return false;
    const auto bytes=QJsonDocument(m_data).toJson(QJsonDocument::Indented);
    if (bytes.size()>40'000'000) return fail(error,"The document exceeds 40 MB.");
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit())
        return fail(error,file.errorString());
    m_path=path;
    undo.setClean();
    emit changed();
    return true;
}
void Document::apply(const QJsonObject &state,const QString &selection) {
    m_data=state;
    m_selected=selection;
    emit changed();
    emit selectionChanged();
}
void Document::edit(QJsonObject next,const QString &label,QString selection) {
    if (next!=m_data) undo.push(new Edit(*this,std::move(next),label,std::move(selection)));
}
bool Document::newRoom(const QPolygonF &points,QString *error) {
    QJsonArray encoded;
    for (const auto &position : points) encoded.append(jsonPoint(position));
    const QJsonObject room{{"points",encoded},{"height",2.7},{"thickness",.20},
                           {"doors",QJsonArray{}},{"windows",QJsonArray{}},{"partitions",QJsonArray{}},
                           {"wallColor","#d4c9b7"},{"floorColor","#9a7355"}};
    if (!validRoom(room,error)) return false;
    undo.clear();
    m_path.clear();
    apply({{"version",1},{"units","m"},{"name","Untitled room"},{"room",room},
           {"assets",QJsonObject{}},{"objects",QJsonArray{}}},{});
    undo.resetClean();
    emit replaced();
    return true;
}
// Version 1 rooms store endpoints in world space. Resolve joins on the
// original outline before testing the edited geometry.
static QPointF followWall(QPointF endpoint,const QPolygonF &before,const QPolygonF &after) {
    constexpr double joinTolerance=.001;
    for (int i=0;i<before.size();++i)
        if (length(endpoint-before[i])<=joinTolerance) return after[i];

    double distance=joinTolerance;
    QPointF result=endpoint;
    for (int i=0;i<before.size();++i) {
        const auto next=(i+1)%before.size();
        const QLineF original(before[i],before[next]), moved(after[i],after[next]);
        const auto projection=closest(original,endpoint);
        const auto gap=length(projection-endpoint);
        if (gap>=distance) continue;
        distance=gap;
        if (original==moved) {
            result=endpoint;
            continue;
        }
        // Keep the position along an unchanged end of a lengthened wall.
        // A translated or rotated wall carries the join along the segment.
        if (before[i]==after[i]) {
            result=moved.p1()+unit(moved.p2()-moved.p1())*std::min(moved.length(),length(projection-original.p1()));
        } else if (before[next]==after[next]) {
            result=moved.p2()+unit(moved.p1()-moved.p2())*std::min(moved.length(),length(projection-original.p2()));
        } else {
            result=moved.pointAt(length(projection-original.p1())/original.length());
        }
    }
    return result;
}
static bool partitionInside(const QPolygonF &shell,const QLineF &span) {
    QVector<double> breaks{0,1};
    for (int i=0;i<shell.size();++i) {
        QPointF crossing;
        if (span.intersects({shell[i],shell[(i+1)%shell.size()]},&crossing)==QLineF::BoundedIntersection)
            breaks.append(length(crossing-span.p1())/span.length());
    }
    std::sort(breaks.begin(),breaks.end());
    for (int i=1;i<breaks.size();++i) {
        if (breaks[i]-breaks[i-1]<1.0e-8) continue;
        const auto here=span.pointAt((breaks[i]+breaks[i-1])*.5);
        if (shell.containsPoint(here,Qt::OddEvenFill)) continue;
        bool onBoundary=false;
        for (int j=0;j<shell.size();++j)
            onBoundary |= length(closest({shell[j],shell[(j+1)%shell.size()]},here)-here)<1.0e-7;
        if (!onBoundary) return false;
    }
    return true;
}
static QJsonObject shiftedRoom(const QJsonObject &room,int edge,double displacement) {
    auto coordinates=room.value("points").toArray();
    const auto count=coordinates.size();
    const auto finish=(edge+1)%count;
    const auto following=(edge+2)%count;
    const auto a=point(coordinates[edge]);
    const auto b=point(coordinates[finish]);
    const auto c=point(coordinates[following]);
    const auto axis=unit(b-a);
    const auto shift=axis*displacement;
    coordinates.replace(finish,jsonPoint(b+shift));
    if (count>=4 && std::abs(QPointF::dotProduct(unit(c-b),axis))<1.0e-5)
        coordinates.replace(following,jsonPoint(c+shift));
    auto next=room;
    next.insert("points",coordinates);
    const auto before=outline(room), after=outline(next);
    auto partitions=room.value("partitions").toArray();
    for (int i=0;i<partitions.size();++i) {
        auto partition=partitions[i].toObject();
        for (const auto *key : {"a","b"}) {
            const auto endpoint=point(partition.value(key));
            const auto attached=followWall(endpoint,before,after);
            if (attached!=endpoint) partition.insert(key,jsonPoint(attached));
        }
        partitions.replace(i,partition);
    }
    if (room.contains("partitions")) next.insert("partitions",partitions);
    return next;
}
QJsonObject Document::previewLength(int edge,double metres,QString *error) const {
    const auto current=room();
    const auto original=outline(current);
    if (edge<0 || edge>=original.size() || !std::isfinite(metres) || metres<.2 || metres>60) {
        fail(error,"Enter a finished wall length between 200 and 60,000 mm.");
        return {};
    }
    double displacement=0;
    for (int i=0;i<18;++i) {
        auto trial=shiftedRoom(current,edge,displacement);
        const auto difference=metres-insideEdge(trial,edge).length();
        if (std::abs(difference)<.00001) return checkRoomEdit(trial,error)?trial:QJsonObject{};
        displacement+=difference;
        if (QLineF(original[edge],original[(edge+1)%original.size()]).length()+displacement<.20) break;
    }
    fail(error,"That length does not fit the adjacent walls.");
    return {};
}
bool Document::resizeWall(int edge,double metres,QString *error) {
    const auto next=previewLength(edge,metres,error);
    return !next.isEmpty() && editRoom(next,"Set wall length",error);
}
bool Document::setOpening(OpeningRef ref,const QJsonObject &opening,QString *reason) {
    auto next=room();
    if (!updateOpening(next,ref,opening,reason)) return false;
    return editRoom(next,opening.isEmpty()?"Remove opening":"Edit opening",reason);
}
bool Document::setThickness(double metres,QString *error) {
    auto next=room();
    next.insert("thickness",metres);
    return editRoom(next,"Set wall thickness",error);
}
static QPainterPath partitionWalls(const QJsonObject &room) {
    QPainterPath walls;
    walls.setFillRule(Qt::WindingFill);
    const auto half=room.value("thickness").toDouble()*.5;
    for (const auto &raw : room.value("partitions").toArray()) {
        const auto part=raw.toObject();
        const auto a=point(part.value("a")), b=point(part.value("b"));
        const auto door=part.value("door").toObject();
        if (door.isEmpty()) {
            walls.addPath(strip(a,b,half));
        } else {
            const auto axis=unit(b-a);
            const auto at=door.value("offset").toDouble();
            const auto radius=door.value("width").toDouble()*.5;
            walls.addPath(strip(a,a+axis*(at-radius),half));
            walls.addPath(strip(a+axis*(at+radius),b,half));
        }
    }
    return walls;
}
bool Document::addPartition(QPointF a,QPointF b,QString *error) {
    auto next=room();
    const auto shell=outline(next);
    const QLineF span(a,b);
    if (span.length()<.1999) return fail(error,"A partition must be at least 200 mm long.");
    if (!partitionInside(shell,span)) return fail(error,"A partition must stay inside the room outline.");
    auto parts=next.value("partitions").toArray();
    parts.append(QJsonObject{{"a",jsonPoint(a)},{"b",jsonPoint(b)}});
    next.insert("partitions",parts);
    return editRoom(next,"Draw partition",error);
}
bool Document::checkRoomEdit(const QJsonObject &next,QString *reason) const {
    if (!validRoom(next,reason)) return false;
    const auto nextOutline=outline(next);
    if (next.value("points")!=room().value("points") || next.value("partitions")!=room().value("partitions")) {
        for (const auto &value : next.value("partitions").toArray()) {
            const auto part=value.toObject();
            const QLineF span(point(part.value("a")),point(part.value("b")));
            if (span.length()<.1999 || !partitionInside(nextOutline,span))
                return fail(reason,"The edit would leave a partition beyond the room outline.");
            const auto door=part.value("door").toObject();
            if (!door.isEmpty() && door.value("offset").toDouble()+door.value("width").toDouble()*.5>span.length()-.05)
                return fail(reason,"The edit would leave a door beyond its partition.");
        }
    }
    const auto updatedFloor=polygonPath(insideOutline(next));
    const auto previousFloor=polygonPath(insideOutline(room()));
    const auto addedWalls=partitionWalls(next).subtracted(partitionWalls(room()));
    for (const auto &value : objects()) {
        const auto item=value.toObject();
        if (item.value("kind").toString()=="picture") continue;
        const auto occupied=polygonPath(footprint(item));
        if (previousFloor.contains(occupied) && !updatedFloor.contains(occupied))
            return fail(reason,"This edit would leave "+item.value("name").toString()+" outside the floor.");
        if (item.value("solid").toBool(true) && item.value("y").toDouble()<next.value("height").toDouble() &&
            occupied.intersected(addedWalls).toFillPolygon().size()>2)
            return fail(reason,"The new wall would cross "+item.value("name").toString()+".");
    }
    return true;
}
bool Document::editRoom(QJsonObject next,const QString &label,QString *reason) {
    if (!checkRoomEdit(next,reason)) return false;
    auto state=data();
    state.insert("room",next);
    edit(state,label,selection());
    return true;
}
QJsonObject Document::selectedObject() const {
    for (const auto &value : objects()) {
        const auto item=value.toObject();
        if (item.value("id").toString()==m_selected) return item;
    }
    return {};
}
void Document::select(const QString &id) {
    if (m_selected==id) return;
    m_selected=id;
    emit selectionChanged();
}
QString Document::objectAt(QPointF world) const {
    const auto values=objects();
    for (qsizetype i=values.size(); i>0; --i) {
        const auto item=values[i-1].toObject();
        if (item.value("kind").toString()!="rug" && footprint(item).containsPoint(world,Qt::OddEvenFill))
            return item.value("id").toString();
    }
    return {};
}
QJsonObject Document::candidate(const QString &kind,QPointF position) const {
    for (const auto &entry : catalog()) {
        if (kind!=QLatin1String(entry.kind)) continue;
        const auto onGrid=gridSnap(position,.1);
        return {{"id",QString{}},{"kind",kind},{"name",entry.label},{"color",entry.color},
                {"x",onGrid.x()},{"z",onGrid.y()},{"y",kind=="rug"?.004:0.0},
                {"w",entry.width},{"d",entry.depth},{"h",entry.height},{"angle",0},
                {"solid",kind!="rug"},{"on",kind=="lamp"}};
    }
    return {};
}
QJsonObject Document::moved(QPointF position) const {
    auto item=selectedObject();
    if (item.isEmpty()) return {};
    const auto snapped=gridSnap(position,.1);
    item.insert("x",snapped.x());
    item.insert("z",snapped.y());
    return item;
}
bool Document::fits(const QJsonObject &item,QString *reason) const {
    if (item.isEmpty()) return false;
    const auto shape=polygonPath(footprint(item));
    const auto shell=room();
    if (!polygonPath(insideOutline(shell)).contains(shape))
        return fail(reason,"Outside the finished floor.");
    if (!item.value("solid").toBool(true)) return true;
    if (item.value("y").toDouble()<shell.value("height").toDouble() && shape.intersects(partitionWalls(shell)))
        return fail(reason,"The item crosses a partition.");
    const auto base=item.value("y").toDouble();
    const auto top=base+item.value("h").toDouble();
    for (const auto &value : objects()) {
        const auto other=value.toObject();
        if (item.value("id")==other.value("id") || !other.value("solid").toBool(true)) continue;
        const auto otherBase=other.value("y").toDouble();
        if (base >= otherBase+other.value("h").toDouble()-.0001 || top<=otherBase+.0001) continue;
        if (shape.intersected(polygonPath(footprint(other))).toFillPolygon().size()>2)
            return fail(reason,"Blocked by "+other.value("name").toString()+".");
    }
    return true;
}
bool Document::place(const QJsonObject &item) {
    if (!fits(item)) return false;
    auto placed=item;
    const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    placed.insert("id",id);
    auto list=objects();
    list.append(placed);
    auto next=data();
    next.insert("objects",list);
    edit(next,"Place "+placed.value("name").toString(),id);
    return true;
}
bool Document::move(const QJsonObject &item) {
    if (!fits(item)) return false;
    auto list=objects();
    for (qsizetype index=0;index<list.size();++index) {
        if (list[index].toObject().value("id")==item.value("id")) {
            list.replace(index,item);
            auto next=data();
            next.insert("objects",list);
            edit(next,"Move furniture",m_selected);
            return true;
        }
    }
    return false;
}
bool Document::addImported(const QByteArray &bytes,int node,double scale,QString *reason) {
    const auto roots=readGlb(bytes,reason);
    if (node<0 || node>=roots.size() || roots[node].mesh.isEmpty() || roots[node].architecture)
        return fail(reason,"Choose a GLB mesh for furniture.");
    if (objects().size()>=300 || !std::isfinite(scale) || scale<.001 || scale>1000)
        return fail(reason,"This import exceeds the object limit or scale range.");
    const auto &root=roots[node];
    const auto extents=(root.maximum-root.minimum)*scale;
    if (extents.x()>30 || extents.y()>30 || extents.z()>30)
        return fail(reason,"Set the source scale so the furniture is below 30 metres in each dimension.");
    const auto asset=QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
    const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    QJsonObject furniture{{"id",id},{"kind","import"},{"name",root.name},{"asset",asset},{"node",node},
                          {"w",std::max(.001f,extents.x())},{"d",std::max(.001f,extents.z())},
                          {"h",std::max(.001f,extents.y())},{"color","#9d8870"},{"y",0},{"angle",0},{"solid",true},{"on",false}};
    const auto bounds=insideOutline(room()).boundingRect();
    const auto centre=gridSnap(bounds.center(),.1);
    auto placeAt=[&](QPointF p) {
        furniture.insert("x",p.x()); furniture.insert("z",p.y());
        return fits(furniture);
    };
    auto found=placeAt(centre);
    for (int ring=1;!found && ring<=std::ceil(std::max(bounds.width(),bounds.height())*5);++ring) {
        for (int offset=-ring;!found && offset<=ring;++offset) {
            for (const auto &point : {QPointF(ring,offset),QPointF(-ring,offset),QPointF(offset,ring),QPointF(offset,-ring)}) {
                if (const auto to=centre+point*.1; bounds.contains(to) && placeAt(to)) { found=true; break; }
            }
        }
    }
    if (!found) return fail(reason,"No clear position for this model. Try a smaller import scale.");
    auto next=data();
    auto assets=next.value("assets").toObject();
    assets.insert(asset,QString::fromLatin1(bytes.toBase64()));
    next.insert("assets",assets);
    auto items=objects();
    items.append(furniture);
    next.insert("objects",items);
    if (QJsonDocument(next).toJson(QJsonDocument::Compact).size()>39'500'000)
        return fail(reason,"This import would exceed the 40 MB document limit.");
    edit(next,"Import embedded furniture",id);
    return true;
}
void Document::removeSelection() {
    if (m_selected.isEmpty()) return;
    QJsonArray list;
    for (const auto &raw : objects())
        if (raw.toObject().value("id").toString()!=m_selected) list.append(raw);
    auto next=data();
    next.insert("objects",list);
    edit(next,"Delete furniture",{});
}
void Document::setSection(bool enabled,int axis,double offset) {
    auto state=data(), settings=room();
    settings.insert("section",QJsonObject{{"enabled",enabled},{"axis",axis==1?1:0},{"offset",offset}});
    state.insert("room",settings);
    edit(state,"Set section plane",selection());
}
bool Document::setLightGraph(const QJsonObject &graph) {
    if (!validLightGraph(graph)) return false;
    auto current=data(), plan=room();
    plan.insert("lightGraph",graph);
    current.insert("room",plan);
    edit(current,"Edit light graph",selection());
    return true;
}
void Document::setLighting(int preset) {
    auto next=data(), properties=room();
    properties.insert("lighting",std::clamp(preset,0,2));
    next.insert("room",properties);
    edit(next,"Change lighting",selection());
}
}

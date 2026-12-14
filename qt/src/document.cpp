#include "user_settings.hpp"
#include <QCryptographicHash>
#include <QFileInfo>
#include "document.hpp"
#include "wall_roll.hpp"
#include "object_graph.hpp"
#include "wall_paint.hpp"
#include "datums.hpp"
#include "cadcraft.hpp"
#include "wall_layers.hpp"
#include "area_zones.hpp"
#include "cad.hpp"
#include "sketch.hpp"
#include "drafting.hpp"
#include "glb.hpp"
#include "light_graph.hpp"
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <QImageReader>
#include <QBuffer>
#include <QPainter>
#include <QSet>
#include <QUuid>
#include <QtMath>
#include <algorithm>
#include <array>
#include <limits>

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
    if(item["kind"]=="procedural")return proceduralFootprint(item,clearance);
    const QPointF center(item.value("x").toDouble(), item.value("z").toDouble());
    if (isCad(item) && clearance==0) {
        QPolygonF profile;
        for (const auto &p : profileMm(item.value("cad").toObject())) profile.append(cadToWorld(item,p));
        if (!profile.isEmpty()) return profile;
    }
    const auto w = wallSpan(item).width() / 2.0 + clearance;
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
QPainterPath objectFootprint(const QJsonObject &item) {
    if (isCad(item)) return cadPlanFootprint(item);
    return polygonPath(footprint(item));
}
static double signedArea(const QPolygonF &polygon) {
    double sum = 0.0;
    for (qsizetype i=0; i<polygon.size(); ++i)
        sum += cross(polygon[i], polygon[(i+1) % polygon.size()]);
    return sum * 0.5;
}
double area(const QPolygonF &polygon) { return std::abs(signedArea(polygon)); }

QPolygonF insideOutline(const QJsonObject &room) {
    if(walllayers::enabled(room)) return walllayers::offsetOutline(room,false,true);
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
static QPainterPath partitionWalls(const QJsonObject &room) {
    if(walllayers::enabled(room)) return walllayers::solidFootprint(room,.001,true);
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

QPainterPath finishedFloorFootprint(const QJsonObject &room) {
    return polygonPath(insideOutline(room)).subtracted(partitionWalls(room)).simplified();
}
double finishedArea(const QJsonObject &room) {
    const auto free=finishedFloorFootprint(room);
    // Simplification resolves polygon intersections and uses odd-even fill.
    // Integrate the filled width between vertex levels so holes subtract
    // regardless of contour orientation or Qt's fill-polygon rewinding.
    QVector<QLineF> edges;
    QVector<double> levels;
    for (const auto &contour : free.toSubpathPolygons()) {
        for (qsizetype i=0;i<contour.size();++i) {
            const auto a=contour[i], b=contour[(i+1)%contour.size()];
            if (a.y()==b.y()) continue;
            edges.append({a,b});
            levels << a.y() << b.y();
        }
    }
    std::sort(levels.begin(),levels.end());
    levels.erase(std::unique(levels.begin(),levels.end()),levels.end());
    double result=0;
    QVector<double> crossings;
    for (qsizetype i=1;i<levels.size();++i) {
        const double lower=levels[i-1], upper=levels[i], middle=(lower+upper)*.5;
        crossings.clear();
        for (const auto &edge : edges) {
            if (middle>std::min(edge.y1(),edge.y2()) && middle<std::max(edge.y1(),edge.y2()))
                crossings.append(edge.x1()+(middle-edge.y1())*edge.dx()/edge.dy());
        }
        std::sort(crossings.begin(),crossings.end());
        // Each filled interval has linear width across this band.
        for (qsizetype j=1;j<crossings.size();j+=2)
            result+=(crossings[j]-crossings[j-1])*(upper-lower);
    }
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
    for(auto key:{"windowLook","windowLookCopy"})
        if(room.contains(key) && !validWindowLook(room[key].toObject()))return fail(error,"Invalid room light profile.");
    if(room.contains("renderStyle") && (!room.value("renderStyle").isString() || (room.value("renderStyle")!="standard" && room.value("renderStyle")!="interior")))return fail(error,"Unknown room rendering style.");
    if(!walllayers::validate(room,error))return false;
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
    return areazones::validate(room,error);
}
bool hasFurnitureMaterial(const QJsonObject &item) {
    const auto kind=item.value("kind").toString();
    return kind=="procedural" || kind=="import" || kind=="mattress" || std::any_of(catalog().cbegin(),catalog().cend(),
        [&](const auto &entry){return kind==entry.kind;});
}
static bool validFinish(const QJsonObject &finish) {
    if (finish.contains("tint")) {
        const auto tint=finish.value("tint").toString();
        if (tint.size()!=7 || !tint.startsWith('#') || !QColor(tint).isValid()) return false;
    }
    if (finish.contains("roughness")) {
        const auto field=finish.value("roughness");
        const double value=field.toDouble();
        if (!field.isDouble() || !std::isfinite(value) || value<0 || value>1) return false;
    }
    return true;
}
static bool validCamera(const QJsonObject &camera) {
    auto bounded=[](QJsonValue value,double lo,double hi) {
        return value.isDouble() && std::isfinite(value.toDouble()) &&
               value.toDouble()>=lo && value.toDouble()<=hi;
    };
    for (const auto *key:{"target","eye"}) {
        const auto point=camera.value(key).toArray();
        if (point.size()!=3) return false;
        for (const auto &v:point) if (!bounded(v,-1e6,1e6)) return false;
    }
    return camera["inside"].isBool() && camera["eyeLevel"].isBool()
        && camera["orthographic"].isBool() && !(camera["orthographic"].toBool() && camera["inside"].toBool())
        && bounded(camera["yaw"],-1e6,1e6) && bounded(camera["pitch"],-1.571,1.571)
        && bounded(camera["span"],.0001,1e6) && bounded(camera["zoom"],.0001,1000)
        && bounded(camera["fov"],15,100) && bounded(camera["focus"],.05,1000)
        && (bounded(camera["fStop"],0,0) || bounded(camera["fStop"],.7,32));
}

bool Document::setSavedCamera(const QJsonObject &camera) {
    auto next=data();
    if (camera.isEmpty()) next.remove("photoView");
    else {
        if (!validCamera(camera)) return false;
        next.insert("photoView",camera);
        next.insert("version",5);
    }
    edit(next,camera.isEmpty()?tr("Remove saved view"):tr("Save camera view"),selection());
    return true;
}

static QImage readArtwork(const QByteArray &data,bool embedded=false) {
    if(data.isEmpty() || data.size()>8'000'000)return {};
    QBuffer bytes;bytes.setData(data);bytes.open(QIODevice::ReadOnly);
    const auto format=QImageReader::imageFormat(&bytes);
    if(format!="png" && (embedded || format!="jpeg"))return {};
    QImageReader reader(&bytes,format);reader.setAutoTransform(true);
    const auto size=reader.size();
    if(!size.isValid() || size.isEmpty() || size.width()>8192 || size.height()>8192 ||
       qint64(size.width())*size.height()>(embedded?1536*1536:24'000'000))return {};
    if(!embedded && std::max(size.width(),size.height())>1536)
        reader.setScaledSize(size.scaled(1536,1536,Qt::KeepAspectRatio));
    return reader.read();
}
#include "document_surfaces.inc"

static bool validDocument(const QJsonObject &json, QString *error) {
    const int version=json.value("version").toInt();
    if ((version<1 || version>5) || json.value("units").toString()!="m" ||
        !json.value("name").isString() || !json.value("room").isObject() ||
        !json.value("objects").isArray() || !json.value("assets").isObject())
        return fail(error,"Expected a version 1–5 .kriv document in metres.");
    if (json.contains("photoView") && (version<5 || !validCamera(json.value("photoView").toObject())))
        return fail(error,"Invalid saved camera view.");
    if (!datums::validate(json,error)) return false;
    if(!walllayers::validate(json.value("room").toObject(),error) || !areazones::validate(json.value("room").toObject(),error))return false;
    if(!json.value("room").toObject().value("areaZones").toArray().isEmpty() && version<5)return fail(error,"Area zones require a version 5 .kriv document.");
    if(json.value("room").toObject().contains("renderStyle") && version<5)return fail(error,"Interior lighting requires a version 5 .kriv document.");
    if(walllayers::enabled(json.value("room").toObject()) && version<5)return fail(error,"Wall layers require a version 5 .kriv document.");
    const auto room=json.value("room").toObject();
    if (version>=2 && room.value("points").isArray() && room.value("points").toArray().isEmpty()) {
        for (const auto *feature : {"doors","windows","partitions"})
            if (!room.value(feature).toArray().isEmpty()) return fail(error,"A scene without walls cannot contain openings or partitions.");
    } else if (!validRoom(room,error)) return false;
    QSet<QString> seen;
    const auto objects=json.value("objects").toArray();
    if (objects.size()>300) return fail(error,"The document exceeds 300 objects.");
    for (const auto &entry : objects) {
        const auto item=entry.toObject();
        const auto id=item.value("id").toString();
        if (id.isEmpty() || seen.contains(id) || !item.value("kind").isString())
            return fail(error,"Object identities in the document are invalid.");
        seen.insert(id);
        const auto mount=item["wallAnchor"].toObject();
        if(mount.contains("roll") || item.contains("looseRoll")){
            const bool attached=item.contains("wallAnchor");
            const auto roll=attached?mount["roll"]:item["looseRoll"];
            if(!item["hung"].toBool() || !(rugTextile(item) || item["kind"]=="picture") ||
               !roll.isDouble() || !std::isfinite(roll.toDouble()) || std::abs(roll.toDouble())>360. ||
               (attached && (item.contains("looseRoll") || wallAxis(room,mount["wall"].toInt(-1)).isNull() ||
                              !mount["at"].isDouble() || !mount["reverse"].isBool())))
                return fail(error,"Invalid wall rotation.");
        }
        if(item.contains("artwork")) {
            const auto art=item["artwork"].toObject();
            if(version<5 || item["kind"]!="picture" || !art["crop"].isBool()
                || readArtwork(QByteArray::fromBase64(art["png"].toString().toLatin1(),QByteArray::AbortOnBase64DecodingErrors),true).isNull())
                return fail(error,"Invalid embedded picture.");
        }
        for(const auto &domain:{QString("material"),QString("geometry")}) {
            const auto key=domain+"Graph";
            if(item.contains(key) && (version<5 || !validateObjectGraph(item[key].toObject(),domain,error) || (domain=="material"?!hasFurnitureMaterial(item):item["kind"]!="procedural")))return fail(error,"Invalid or unsupported object graph.");
        }
        if(item["kind"]=="procedural" && item.contains("geometryGraph")){auto checked=item;if(!objectGraphDimensions(checked,item["geometryGraph"].toObject(),error))return false;for(const auto *key:{"w","h","d"})if(std::abs(checked[key].toDouble()-item[key].toDouble())>1e-5)return fail(error,"Node dimensions differ from their generated mesh.");}
        if(item["kind"]=="procedural" && !item.contains("geometryGraph"))return fail(error,"A node object needs a geometry graph.");
        if(item.contains("behavior") && (item["kind"]!="import" || !validBehavior(item["behavior"].toObject()) ||
           item.contains("attachedLight") || !item["on"].isBool()))return fail(error,"Invalid catalogue behavior.");
        if(item.contains("lightProfile") && (!isLuminaire(item) || !validLightProfile(item["lightProfile"].toString())))
            return fail(error,"Invalid fixture light profile.");
        if(item.contains("attachedLight") && (!isLuminaire(item) || item["kind"]!="import" ||
            !item["on"].isBool() || !validEmitter(item["attachedLight"].toObject())))
            return fail(error,"Invalid local light source.");
        if (item.contains("furnitureFinish") &&
            (!hasFurnitureMaterial(item) || !item.value("furnitureFinish").isObject() ||
             !validFinish(item.value("furnitureFinish").toObject())))
            return fail(error,"A furniture material has an invalid tint or roughness.");
        for (const auto *field : {"x","y","z","w","d","h","angle"}) {
            if (!item.value(field).isDouble() || !std::isfinite(item.value(field).toDouble()))
                return fail(error,"An object has invalid dimensions or coordinates.");
        }
        for (const auto *field : {"w","d","h"})
            if (item.value(field).toDouble()<=0 || item.value(field).toDouble()>30)
                return fail(error,"An object has invalid dimensions.");
        if (item.contains("roomPlaced") &&
            (!isCad(item) || !item.value("roomPlaced").isBool() ||
             (item.value("roomPlaced").toBool() &&
              (!item.value("solid").toBool() || outline(room).isEmpty()))))
            return fail(error,"Room placement requires a CAD solid and a room.");
        if (isCad(item)) {
            if (version<2 || !item.value("cad").isObject())
                return fail(error,"CAD geometry requires a version 2 or later .kriv document.");
            const auto cad=item.value("cad").toObject();
            if (version<3 && cad.contains("sketch"))
                return fail(error,"Sketch constraints require a version 3 .kriv document.");
            for (const auto &hole : cad.value("holes").toArray())
                if (version<3 && hole.toObject().contains("suppressed"))
                    return fail(error,"Suppressed features require a version 3 .kriv document.");
            const auto geometry=evaluateCad(item.value("cad").toObject(),error);
            if (!geometry) return false;
            if (item.value("roomPlaced").toBool() && !geometry->solid)
                return fail(error,"A placed CAD body must remain a solid.");
            const auto size=geometry->sizeMm;
            if (std::abs(item.value("w").toDouble()-size.x()/1000)>1e-6 ||
                std::abs(item.value("d").toDouble()-size.z()/1000)>1e-6 ||
                std::abs(item.value("h").toDouble()-std::max(.00002,double(size.y())/1000))>1e-6)
                return fail(error,"The CAD body's dimensions do not match its features.");
        }
    }
    if (!contact::validLinks(objects))return fail(error,"Invalid or cyclic furniture support.");
    if (json.contains("drafting")) {
        if (version<4 || !json.value("drafting").isArray())
            return fail(error,"Exact drafting requires a version 4 document and an entity array.");
        const auto entities=json.value("drafting").toArray();
        const auto reason=cadcraft::validate(entities);
        if (!reason.isEmpty()) return fail(error,reason);
        for (const auto &entry : entities) {
            const auto id=entry.toObject().value("id").toString();
            if (seen.contains(id)) return fail(error,"Drafting and scene objects must have distinct identities.");
        }
    }
    return true;
}

class Edit final : public QUndoCommand {
public:
    Edit(Document &model, QJsonObject next, QString name, QString selection, int nextWall)
        : QUndoCommand(std::move(name)), model(model), previous(model.data()),
          next(std::move(next)), previousSelection(model.selection()), nextSelection(std::move(selection)),
          previousWall(model.selectedPartitionWall()), nextWall(nextWall) {}
    void redo() override { model.apply(next,nextSelection,nextWall); }
    void undo() override { model.apply(previous,previousSelection,previousWall); }
private:
    Document &model;
    QJsonObject previous,next;
    QString previousSelection,nextSelection;
    int previousWall,nextWall;
};

static constexpr auto recoverySourceField="_krivRecoverySource";

static QString recoverySource(const QString &path,const QByteArray &savedBytes) {
    if (path.isEmpty() || path.startsWith(":/")) return {};
    const auto canonical=QFileInfo(path).canonicalFilePath();
    if (canonical.isEmpty()) return {};
    // Path scopes the snapshot to one file. Saved bytes distinguish a different
    // document placed at the same path, and snapshots need not contain the path.
    QCryptographicHash identity(QCryptographicHash::Sha256);
    identity.addData(QFile::encodeName(canonical));
    identity.addData(QByteArray(1,'\0'));
    identity.addData(savedBytes);
    return QString::fromLatin1(identity.result().toHex());
}

Document::Document(QObject *parent) : QObject(parent), undo(this) {}
bool Document::load(const QString &path, QString *error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return fail(error,file.errorString());
    if (file.size()>40'000'000) return fail(error,"The document exceeds 40 MB.");
    QJsonParseError parse;
    const auto bytes=file.readAll();
    auto next=QJsonDocument::fromJson(bytes,&parse).object();
    if (parse.error!=QJsonParseError::NoError) return fail(error,parse.errorString());
    if (!validDocument(next,error)) return false;
    undo.clear();
    m_path=path.startsWith(":/") ? QString{} : path;
    m_recoverySource=recoverySource(m_path,bytes);
    next.remove(recoverySourceField);
    apply(next,{});
    emit replaced();
    return true;
}
bool Document::recover(QJsonObject snapshot,QString *error) {
    const auto source=snapshot.take(recoverySourceField).toString();
    if (!validDocument(snapshot,error)) return false;
    undo.clear();
    m_path.clear();
    m_recoverySource=source;
    apply(snapshot,{});
    undo.resetClean();
    emit replaced();
    return true;
}
QJsonObject Document::recoverySnapshot() const {
    auto snapshot=m_data;
    if (!m_recoverySource.isEmpty()) snapshot.insert(recoverySourceField,m_recoverySource);
    return snapshot;
}
bool Document::matchesRecovery(const QJsonObject &snapshot) const {
    return !m_recoverySource.isEmpty() && snapshot.value(recoverySourceField).toString()==m_recoverySource;
}
bool Document::save(const QString &path, QString *error) {
    if (!validDocument(m_data,error)) return false;
    const auto bytes=QJsonDocument(m_data).toJson(QJsonDocument::Indented);
    if (bytes.size()>40'000'000) return fail(error,"The document exceeds 40 MB.");
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit())
        return fail(error,file.errorString());
    m_path=path;
    m_recoverySource=recoverySource(m_path,bytes);
    undo.setClean();
    emit changed();
    return true;
}
void Document::apply(const QJsonObject &state,const QString &selection,int partitionWall) {
    if(state["assets"]!=m_data.value("assets"))m_planSurfaces.clear();
    m_data=state;
    m_selected=selection;
    m_partitionWall=selection.isEmpty() && isPartitionWall(partitionWall)?partitionWall:-1;
    emit changed();
    emit selectionChanged();
}
void Document::edit(QJsonObject next,const QString &label,QString selection,int partitionWall) {
    if (next!=m_data) undo.push(new Edit(*this,std::move(next),label,std::move(selection),partitionWall));
}
// Explicit bindings own their state. Catalogue lamps only need their existing
// "on" field, so operating one never upgrades or rewrites the project format.
std::optional<bool> Document::lightState(const QString &id) const {
    if (id.isEmpty()) return {};
    for (const auto &raw:m_data.value("motions").toArray()) {
        const auto motion=raw.toObject();
        if (motion.value("id")!=id) continue;
        if (motion.value("type")=="light") return motion.value("active").toBool();
        return {};
    }
    for (const auto &raw:objects()) {
        const auto item=raw.toObject();
        if (item.value("id")==id && isLuminaire(item)) return item.value("on").toBool();
    }
    return {};
}

// Embedded poses are data only. Each change, including interlocks, is one undo step.
bool Document::setLightProfile(const QString &profile) {
    if(!profile.isEmpty() && !validLightProfile(profile))return false;
    auto list=objects();
    for(int i=0;i<list.size();++i){
        auto item=list.at(i).toObject();
        if(item["id"]!=m_selected || !isLuminaire(item))continue;
        if(profile.isEmpty())item.remove("lightProfile");else item["lightProfile"]=profile;
        if(item==list.at(i).toObject())return true;
        list.replace(i,item);
        auto next=data();next["objects"]=list;edit(next,tr("Edit light source"),m_selected);
        return true;
    }
    return false;
}
bool Document::setAttachedLight(QJsonObject emitter) {
    if(!validEmitter(emitter))return false;
    for(auto b:m_data.value("motions").toArray())if(b.toObject()["id"]==m_selected)return false;
    auto list=objects();
    for(int i=0;i<list.size();++i){
        auto item=list.at(i).toObject();
        if(item["id"]!=m_selected || item["kind"]!="import" || item.contains("behavior"))continue;
        if(emitter.isEmpty()){item.remove("attachedLight");item.remove("lightProfile");item["on"]=false;}
        else {
            if(!item.contains("attachedLight"))item["on"]=true;
            item["attachedLight"]=emitter;
        }
        if(item==list.at(i).toObject())return true;
        list.replace(i,item);
        auto next=data();next["objects"]=list;edit(next,tr("Edit light source"),m_selected);
        return true;
    }
    return false;
}
bool Document::toggleMotion(const QString &id) {
    auto bindings=m_data.value("motions").toArray();
    if (id.isEmpty() || bindings.size()>128) return false;
    QHash<QString,int> lookup;
    for (int i=0;i<bindings.size();++i) {
        const auto key=bindings.at(i).toObject().value("id").toString();
        if (key.isEmpty() || lookup.contains(key)) return false;
        lookup.insert(key,i);
    }
    auto next=m_data;
    auto items=objects();
    if (!lookup.contains(id)) {
        for (qsizetype i=0;i<items.size();++i) {
            auto lamp=items.at(i).toObject();
            if (lamp.value("id")!=id || !isLuminaire(lamp)) continue;
            lamp.insert("on",!lamp.value("on").toBool());
            items.replace(i,lamp);
            next.insert("objects",items);
            edit(next,tr("Switch lamp"),m_selected);
            return true;
        }
        return false;
    }
    auto shell=room();
    const auto requested=bindings.at(lookup.value(id)).toObject();
    const bool open=!requested.value("active").toBool();
    QHash<QString,bool> updates{{id,open}};
    const auto required=requested.value("requires").toString();
    if (open && !required.isEmpty()) updates.insert(required,true);
    if (!open) for (const auto &entry:bindings) {
        const auto motion=entry.toObject();
        if (motion.value("requires").toString()==id) updates.insert(motion.value("id").toString(),false);
    }
    for (auto it=updates.cbegin();it!=updates.cend();++it) {
        const auto key=it.key();
        if (!lookup.contains(key)) return false;
        const int index=lookup.value(key);
        auto m=bindings.at(index).toObject();
        if (m.value("active").toBool()==it.value()) continue;
        const auto pose=m.value(it.value()?"opened":"closed").toObject();
        const auto previous=m.value(it.value()?"closed":"opened").toObject();
        if (m.value("type")!="light" && !next.value("assets").toObject().contains(pose.value("asset").toString())) return false;
        if (m.contains("partition")) {
            auto parts=shell.value("partitions").toArray();
            const int i=m.value("partition").toInt(-1);
            if (i<0 || i>=parts.size()) return false;
            auto part=parts.at(i).toObject();
            auto door=part.value("door").toObject();
            if (door.value("motionId")!=key) return false;
            door.insert("angle",m.value("range").toArray().at(it.value()?1:0));
            part.insert("door",door);
            parts.replace(i,part);
            shell.insert("partitions",parts);
        } else {
            int i=0;
            while (i<items.size() && items.at(i).toObject().value("id")!=key) ++i;
            if (i==items.size()) return false;
            auto item=items.at(i).toObject();
            if (m.value("type")=="light") item.insert("on",it.value());
            else {
                for (const auto field:{"asset","x","y","z","w","h","d","angle"}) {
                    if (item.value(field)!=previous.value(field) || !pose.contains(field)) return false;
                    item.insert(field,pose.value(field));
                }
            }
            items.replace(i,item);
        }
        m.insert("active",it.value());
        bindings.replace(index,m);
    }
    next.insert("motions",bindings);
    next.insert("objects",items);
    next.insert("room",shell);
    QString reason;
    if (!validDocument(next,&reason)) return false;
    edit(next,requested.value("label").toString(),m_selected);
    return true;
}

void Document::newModel() {
    const QJsonObject scene{{"points",QJsonArray{}},{"height",2.7},{"thickness",.2},
                            {"doors",QJsonArray{}},{"windows",QJsonArray{}},{"partitions",QJsonArray{}}};
    undo.clear();
    m_path.clear();
    m_recoverySource.clear();
    apply({{"version",2},{"units","m"},{"name","Untitled model"},{"room",scene},
           {"assets",QJsonObject{}},{"objects",QJsonArray{}}},{});
    undo.setClean();
    emit replaced();
}
bool Document::storeCad(QJsonObject item,const QString &operation,QString *error) {
    const auto geometry=evaluateCad(item.value("cad").toObject(),error);
    if (!geometry) return false;
    const auto size=geometry->sizeMm;
    item.insert("w",size.x()/1000);
    item.insert("d",size.z()/1000);
    item.insert("h",std::max(.00002,double(size.y())/1000));
    item.insert("solid",geometry->solid);
    if (!canPlace(item,error)) return false;
    auto list=objects();
    auto id=item.value("id").toString();
    if (id.isEmpty()) {
        if (list.size()>=300) return fail(error,"The document exceeds 300 objects.");
        id=QUuid::createUuid().toString(QUuid::WithoutBraces);
        item.insert("id",id);
        list.append(item);
    } else {
        qsizetype index=0;
        while (index<list.size() && list[index].toObject().value("id")!=id) ++index;
        if (index==list.size()) return fail(error,"Select an existing body.");
        list.replace(index,item);
    }
    auto next=data();
    const auto cad=item.value("cad").toObject();
    bool needsVersion3=cad.contains("sketch");
    for (const auto &hole : cad.value("holes").toArray())
        needsVersion3|=hole.toObject().contains("suppressed");
    next.insert("version",std::max(next.value("version").toInt(),needsVersion3?3:2));
    next.insert("objects",list);
    if (QJsonDocument(next).toJson(QJsonDocument::Compact).size()>39'500'000)
        return fail(error,"The edit would exceed the 40 MB document limit.");
    edit(next,operation,id);
    return true;
}
bool Document::addProfile(const QPolygonF &points,QString *error) {
    const auto parameters=profileFromWorld(points);
    if (parameters.isEmpty()) return fail(error,"Draw a closed profile at least 0.5 mm wide and deep.");
    const auto centre=points.boundingRect().center();
    return storeCad({{"kind","cad"},{"name",QString("Body %1").arg(objects().size()+1)},
                     {"color","#7499a6"},{"cad",parameters},{"x",centre.x()},{"z",centre.y()},
                     {"y",constructionElevation()},{"angle",0}},"Draw profile",error);
}
bool Document::editSketch(const QString &id,const QJsonArray &constraints,QString *error) {
    for (const auto &value : objects()) {
        auto item=value.toObject();
        auto cad=item.value("cad").toObject();
        if (!isCad(item) || item.value("id")!=id || !cad.contains("profile")) continue;
        const auto previous=cad.value("sketch").toObject();
        const auto seed=previous.isEmpty()?profileMm(cad):readSketchPoints(previous.value("points").toArray());
        const auto solved=solveSketch(seed,constraints,error);
        if (!solved) return false;
        const auto bounds=solved->points.boundingRect();
        if (bounds.width()<.5 || bounds.height()<.5 || bounds.width()>30000 || bounds.height()>30000)
            return fail(error,"The solved profile must fit between 0.5 and 30,000 mm on both axes.");
        const auto oldOrigin=seed.boundingRect().topLeft();
        const auto newOrigin=bounds.topLeft();
        const auto centre=cadToWorld(item,bounds.center()-oldOrigin);
        item.insert("x",centre.x());
        item.insert("z",centre.y());
        QJsonArray normalized,holes;
        for (const auto &p : solved->points) {
            const auto local=p-newOrigin;
            normalized.append(QJsonArray{local.x()/bounds.width(),local.y()/bounds.height()});
        }
        for (const auto &value : cad.value("holes").toArray()) {
            auto hole=value.toObject();
            if (!hole.value("centered").toBool()) {
                const auto position=holeCentre(cad,hole)+oldOrigin-newOrigin;
                hole.insert("x",position.x());
                hole.insert("z",position.y());
            }
            holes.append(hole);
        }
        cad.insert("width",bounds.width());
        cad.insert("depth",bounds.height());
        cad.insert("profile",normalized);
        cad.insert("holes",holes);
        cad.insert("sketch",QJsonObject{{"points",writeSketchPoints(solved->points)},{"constraints",constraints}});
        if (cad==item.value("cad").toObject()) return true;
        item.insert("cad",cad);
        return storeCad(item,"Edit sketch constraints",error);
    }
    return fail(error,"Select an editable sketch.");
}
bool Document::editCad(const QString &id,const QJsonObject &parameters,const QString &operation,QString *error) {
    for (const auto &value : objects()) {
        auto item=value.toObject();
        if (isCad(item) && item.value("id")==id) {
            const auto old=item.value("cad").toObject();
            if (old.contains("sketch")) {
                for (const auto *key : {"profile","width","depth","sketch"})
                    if (parameters.value(key)!=old.value(key))
                        return fail(error,"Edit this profile in Sketch constraints.");
            }
            if (parameters.contains("profile") && !old.contains("sketch")) {
                const auto centre=cadToWorld(item,{parameters.value("width").toDouble()*.5,
                                                   parameters.value("depth").toDouble()*.5});
                item.insert("x",centre.x());
                item.insert("z",centre.y());
            }
            item.insert("cad",parameters);
            return storeCad(item,operation,error);
        }
    }
    return fail(error,"Select a CAD body to edit its features.");
}
bool Document::importStep(const QByteArray &bytes,const QString &name,QString *error) {
    if (bytes.isEmpty() || bytes.size()>4'000'000) return fail(error,"Choose a STEP file up to 4 MB.");
    const QJsonObject cad{{"step",QString::fromLatin1(bytes.toBase64())}};
    const auto geometry=evaluateCad(cad,error);
    if (!geometry) return false;
    const auto origin=geometry->originMm*.001f;
    return storeCad({{"kind","cad"},{"name",name},{"color","#a89a80"},{"cad",cad},
                     {"x",origin.x()},{"z",origin.z()},{"y",origin.y()},{"angle",0}},"Import STEP solid",error);
}
bool Document::canAddFirstRoom() const {
    return data().value("version").toInt()>=2 && outline(room()).isEmpty();
}
bool Document::newRoom(const QPolygonF &points,QString *error) {
    return createRoom(points,2.7,.20,true,error);
}
bool Document::newRectangle(double width,double depth,double height,double thickness,QString *error) {
    if (!(width>=1 && width<=50 && depth>=1 && depth<=50 &&
          height>=2 && height<=6 && thickness>=.06 && thickness<=.50))
        return fail(error,"The new room dimensions are out of range.");
    const double x=(width+thickness)/2, z=(depth+thickness)/2;
    return createRoom({{-x,-z},{x,-z},{x,z},{-x,z}},height,thickness,false,error);
}
bool Document::createRoom(const QPolygonF &points,double height,double thickness,bool addToModel,QString *error) {
    QJsonArray encoded;
    for (const auto &position : points) encoded.append(jsonPoint(position));
    const QJsonObject room{{"points",encoded},{"height",height},{"thickness",thickness},
                           {"doors",QJsonArray{}},{"windows",QJsonArray{}},{"partitions",QJsonArray{}},
                           {"wallColor","#d4c9b7"},{"floorColor","#9a7355"}};
    if (!validRoom(room,error)) return false;
    if (addToModel && canAddFirstRoom()) {
        auto next=data();
        auto shell=room;
        const auto light=this->room();
        for (const auto *property : {"lightGraph","lighting","section"})
            if (light.contains(property)) shell.insert(property,light.value(property));
        next.insert("room",shell);
        edit(next,"Draw room",{});
        return true;
    }
    undo.clear();
    m_path.clear();
    m_recoverySource.clear();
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
bool Document::toggleDoor(OpeningRef ref,QString *error) {
    const auto shell=room();
    for (const auto &door:roomOpenings(shell,ref.wall)) {
        if (door.ref!=ref || ref.window) continue;
        const auto motion=door.data.value("motionId").toString();
        if (!motion.isEmpty())
            return toggleMotion(motion) || fail(error,tr("Could not move the linked door."));
        auto leaf=door.data;
        const auto angle=leaf.value("angle").toDouble();
        const bool opening=angle<=0;
        if (plannerPlacement()) {
            const auto sweep=checkDoor(shell,objects(),door);
            if (!sweep.blockedBy.isEmpty() && (opening || sweep.degrees<=angle))
                return fail(error,tr("Door blocked by %1 at %2°.").arg(sweep.blockedBy).arg(sweep.degrees));
        }
        leaf.insert("angle",opening?90:0);
        return setOpening(ref,leaf,error);
    }
    return fail(error,tr("This door is no longer available."));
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
bool Document::addPartition(QPointF a,QPointF b,QString *error) {
    auto next=room();
    const auto shell=outline(next);
    const QLineF span(a,b);
    if (span.length()<.1999) return fail(error,"A partition must be at least 200 mm long.");
    if (!partitionInside(shell,span)) return fail(error,"A partition must stay inside the room outline.");
    auto parts=next.value("partitions").toArray();
    parts.append(QJsonObject{{"a",jsonPoint(a)},{"b",jsonPoint(b)}});
    next.insert("partitions",parts);
    QJsonObject state;
    if (!checkRoomEdit(next,error,&state)) return false;
    edit(state,tr("Draw partition"),{},int(shell.size()+parts.size()-1));
    return true;
}
static bool carryMotions(bool planner,QJsonObject &next,const QJsonObject &before,const QJsonObject &after);
bool Document::checkRoomEdit(const QJsonObject &next,QString *reason,QJsonObject *prepared) const {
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
    // A wall edit is one transaction, including decorations, supported
    // objects and any explicit light/motion records. Resolve each mount
    // against the proposed finished shell BEFORE checking scene collisions,
    // so two items moving together never run into each other's old position.
    auto state=data();
    state["room"]=next;
    // Validate moved motion records against the same schema the edit saves.
    if(walllayers::enabled(next))state["version"]=std::max(5,state.value("version").toInt());
    const auto current=room();
    const auto oldItems=objects();
    contact::Poses carried;
    bool geometryChanged=false;
    for(const auto *key:{"points","partitions","thickness","height","wallLayers","doors","windows"})
        if(next[key]!=current[key])geometryChanged=true;
    if(geometryChanged){
        Document shell;
        shell.m_data["room"]=next;
        for(const auto &raw:oldItems){
            const auto item=raw.toObject();
            if(!item["hung"].toBool() || !item.contains("wallAnchor"))continue;
            const auto anchor=item["wallAnchor"].toObject();
            const int wall=anchor["wall"].toInt(-1);
            const auto before=wallAxis(current,wall),after=wallAxis(next,wall);
            const bool reverse=anchor["reverse"].toBool();
            if(!m_plannerPlacement){
                // In Free, the stationary object must not snap back onto a
                // relocated wall the next time the user switches modes.
                if(before!=after || current["thickness"]!=next["thickness"] ||
                   walllayers::total(current,wall,!reverse)!=walllayers::total(next,wall,!reverse)){
                    auto detached=item;
                    releaseWall(detached);
                    carried.insert(item["id"].toString(),detached);
                }
                continue;
            }
            if(before.isNull() || after.isNull())
                return fail(reason,tr("No clear span here. Choose another wall."));
            auto at=anchor["at"].toDouble();
            // Keep the offset from an unchanged endpoint, or the relative
            // location when moving both ends of a partition.
            if(before.p1()!=after.p1()){
                if(before.p2()==after.p2())at+=after.length()-before.length();
                else at*=after.length()/before.length();
            }
            const QPointF grip(at,item["y"].toDouble()+item["h"].toDouble()*.5);
            const auto mounted=shell.wallPlacement(item,wall,reverse,reason,grip);
            if(mounted.isEmpty())return false;
            carried.insert(placementGroup(mounted));
        }
    }
    if(!carried.isEmpty()){
        auto items=oldItems;
        for(int i=0;i<items.size();++i){
            const auto found=carried.constFind(items.at(i).toObject()["id"].toString());
            if(found!=carried.cend())items[i]=found.value();
        }
        state["objects"]=items;
        if(m_plannerPlacement){
            Document placed;
            placed.m_data=state;
            for(const auto &item:carried)if(!placed.fitsAgainst(item,items,reason))return false;
            if(!state.value("motions").toArray().isEmpty())for(const auto &raw:oldItems){
                const auto item=raw.toObject();
                const auto found=carried.constFind(item["id"].toString());
                if(found!=carried.cend() && !carryMotions(true,state,item,found.value()))
                    return fail(reason,tr("This item has linked parts."));
            }
        }
    }
    if(prepared)*prepared=state;
    if(!m_plannerPlacement)return true;
    const auto updatedFloor=polygonPath(insideOutline(next));
    const auto previousFloor=polygonPath(insideOutline(room()));
    const auto addedWalls=partitionWalls(next).subtracted(partitionWalls(room()));
    for (const auto &value : objects()) {
        const auto item=value.toObject();
        if ((item.value("kind")=="picture" && !contact::onFace(item)) || carried.contains(item["id"].toString())) continue;
        const auto occupied=objectFootprint(item);
        if ((item.value("roomPlaced").toBool() || previousFloor.contains(occupied)) &&
            !updatedFloor.contains(occupied))
            return fail(reason,"This edit would leave "+item.value("name").toString()+" outside the floor.");
        if ((item["solid"].toBool(true) || rugTextile(item)) && item.value("y").toDouble()<next.value("height").toDouble() &&
            occupied.intersected(addedWalls).toFillPolygon().size()>2)
            return fail(reason,"The new wall would cross "+item.value("name").toString()+".");
    }
    return true;
}
bool Document::editRoom(QJsonObject next,const QString &label,QString *reason) {
    QJsonObject state;
    if (!checkRoomEdit(next,reason,&state)) return false;
    edit(state,label,selection(),m_partitionWall);
    return true;
}
QJsonObject Document::selectedObject() const {
    for (const auto &value : objects()) {
        const auto item=value.toObject();
        if (item.value("id").toString()==m_selected) return item;
    }
    return {};
}
bool Document::isPartitionWall(int wall) const {
    if (wall<0) return false;
    const auto shell=room();
    const auto first=shell["points"].toArray().size();
    return wall>=first && wall-first<shell["partitions"].toArray().size();
}
bool Document::selectPartitionWall(int wall) {
    if (!isPartitionWall(wall)) return false;
    if (wall==m_partitionWall) return true;
    m_selected.clear();
    m_partitionWall=wall;
    emit selectionChanged();
    return true;
}
void Document::select(const QString &id) {
    if (m_selected==id && m_partitionWall<0) return;
    m_partitionWall=-1;
    m_selected=id;
    emit selectionChanged();
}
QString Document::objectAt(QPointF world) const {
    const auto values=objects();
    QString textile;
    for (qsizetype i=values.size(); i>0; --i) {
        const auto item=values[i-1].toObject();
        if(!objectFootprint(item).contains(world))continue;
        // Thin floor coverings should never swallow clicks on furniture.
        // The exposed rug itself is still directly draggable in Plan.
        if(item["kind"]!="rug" || item["hung"].toBool())return item["id"].toString();
        if(textile.isEmpty())textile=item["id"].toString();
    }
    return textile;
}
QJsonObject Document::candidate(const QString &kind,QPointF position,bool precision) const {
    for (const auto &entry : catalog()) {
        if (kind!=QLatin1String(entry.kind)) continue;
        return atPosition({{"id",QString{}},{"kind",kind},{"name",entry.label},{"color",entry.color},
                           {"y",kind=="rug"?.004:0.0},{"w",entry.width},{"d",entry.depth},{"h",entry.height},
                           {"angle",0},{"solid",kind!="rug"},{"on",kind=="lamp"}},position,precision);
    }
    return {};
}
QJsonObject Document::atPosition(QJsonObject item,QPointF position,bool precision) const {
    if (item.isEmpty()) return {};
    // Precision is per gesture. CAD retains its own millimetre grid and all
    // placement paths still resolve support and pass the same collision gate.
    if (m_plannerPlacement && (!precision || isCad(item))) position=gridSnap(position,isCad(item)?.001:preferenceNumber("snapping/furnitureStepMm",1,1000)/1000);
    item.insert("x",position.x());
    item.insert("z",position.y());
    return item;
}
QJsonObject Document::moved(QPointF position,bool precision) const {
    auto item=atPosition(selectedObject(),position,precision);
    if(!m_plannerPlacement || (isCad(item) && !item.value("roomPlaced").toBool()))return item;
    if(contact::onFace(item))return {}; // a plan cannot hit a vertical triangle
    if(item.value("hung").toBool() && item.contains("wallAnchor")){
        // A plan drag can slide a hanging object along its wall; it must
        // not leave the item floating in the middle of the room.
        const auto anchor=item.value("wallAnchor").toObject();
        const int wall=anchor["wall"].toInt(-1);
        const auto axis=wallAxis(room(),wall);
        if(axis.isNull())return {};
        const auto at=QPointF::dotProduct(contact::centre(item)-axis.p1(),unit(axis.p2()-axis.p1()));
        return wallPlacement(item,wall,anchor["reverse"].toBool(),nullptr,QPointF(at,item["y"].toDouble()+item["h"].toDouble()*.5));
    }
    item=onHighestSurface(item);
    return contact::floorOnly(item)?besideWall(item,precision):item;
}
QJsonObject Document::cadRoomPlacement(QPointF position) const {
    auto item=selectedObject();
    if (!isCad(item) || !item.value("solid").toBool() || outline(room()).isEmpty()) return {};
    item.insert("roomPlaced",true);
    item.insert("y",0);
    return atPosition(item,gridSnap(position,.001));
}
bool Document::releaseCadRoomPlacement() {
    auto item=selectedObject();
    if (!item.value("roomPlaced").toBool()) return false;
    item.remove("roomPlaced");
    return move(item);
}
// Project the four true rotated corners on the wall. An empty corner
// of the enclosing rectangle must not block an adjacent opening or frame.
static QPainterPath wallSilhouette(const QJsonObject &shell,const QJsonObject &item) {
    const auto mount=item["wallAnchor"].toObject();
    const int wall=mount["wall"].toInt(-1);
    const auto axis=wallAxis(shell,wall);
    const auto normal=inwardNormal(shell,wall)*(mount["reverse"].toBool()?-1:1);
    const auto sign=QPointF::dotProduct(QPointF(normal.y(),-normal.x()),axis.p2()-axis.p1())<0?-1:1;
    const auto a=qDegreesToRadians(wallRoll(item)),c=std::cos(a),s=std::sin(a);
    const auto u=item["w"].toDouble()*.5,v=item["h"].toDouble()*.5;
    const auto at=mount["at"].toDouble(),y=item["y"].toDouble()+v;
    QPolygonF shape;
    for(const auto &p:{QPointF(-u,-v),QPointF(u,-v),QPointF(u,v),QPointF(-u,v)})
        shape.append({at+sign*(c*p.x()-s*p.y()),y+s*p.x()+c*p.y()});
    return polygonPath(shape);
}
static bool clearWallSpan(const QJsonObject &shell,const QJsonObject &item) {
    const auto mount=item["wallAnchor"].toObject();
    const int wall=mount["wall"].toInt(-1);
    const auto axis=wallAxis(shell,wall);
    const auto at=mount["at"].toDouble(),half=wallSpan(item).width()*.5;
    const bool reverse=mount["reverse"].toBool();
    if(axis.isNull() || (reverse && wall<outline(shell).size()) ||
       at<half-.000001 || at>axis.length()-half+.000001)return false;
    const auto normal=inwardNormal(shell,wall)*(reverse?-1:1);
    const auto gap=mount["gap"].toDouble(.004);
    const auto clearance=shell["thickness"].toDouble()*.5+walllayers::total(shell,wall,!reverse)+item["d"].toDouble()*.5+gap;
    const auto centre=axis.pointAt(at/axis.length())+normal*clearance;
    const auto facing=qRadiansToDegrees(std::atan2(normal.x(),normal.y()));
    if(gap<0 || gap>.025 || QLineF(centre,contact::centre(item)).length()>.0001 ||
       std::abs(std::remainder(item["angle"].toDouble()-facing,360.))>.0001)return false;
    const auto openings=roomOpenings(shell,wall);
    if(openings.isEmpty())return true;
    const auto silhouette=wallSilhouette(shell,item);
    for(const auto &o:openings){
        const auto width=o.data["width"].toDouble();
        QPainterPath clearanceZone;
        clearanceZone.addRect(o.data["offset"].toDouble()-width*.5-.04,o.data["sill"].toDouble()-.04,
                              width+.08,o.data["height"].toDouble()+.08);
        if(silhouette.intersected(clearanceZone).toFillPolygon().size()>2)return false;
    }
    return true;
}
bool Document::fitsAgainst(const QJsonObject &item,const QJsonArray &scene,QString *reason) const {
    if (item.isEmpty()) return false;
    const auto shape=objectFootprint(item);
    const auto shell=room();
    const bool hasRoom=!outline(shell).isEmpty();
    const bool placed=item.value("roomPlaced").toBool();
    if (placed && (!hasRoom || !item.value("solid").toBool()))
        return fail(reason,"Room placement requires a CAD solid and a room.");
    if ((!isCad(item) || placed) && hasRoom && !polygonPath(insideOutline(shell)).contains(shape))
        return fail(reason,"Outside the finished floor.");
    const auto span=wallSpan(item);
    const auto base=wallBase(item,span.height());
    const auto top=base+span.height();
    if(wallTurnEnabled(item) && !clearWallSpan(shell,item))
        return fail(reason,tr("No clear span here. Choose another wall."));
    if (!isCad(item) && hasRoom && base<-.000001)return fail(reason,"Below the floor.");
    if (placed && (base<-.000001 || top>shell.value("height").toDouble()+.000001))
        return fail(reason,"The body must fit between the floor and the ceiling.");
    if (hasRoom && !isCad(item) && top>shell.value("height").toDouble()+.000001)
        return fail(reason,"The item would extend through the ceiling.");
    if(item.contains("restsOn")){
        const auto support=contact::find(scene,contact::parent(item));
        if(!contact::fitsAnchor(item,support) || contact::related(support,item,scene))
            return fail(reason,tr("The item no longer fits on its support."));
    }
    // A rug may run under furniture, not through a partition.
    if ((item["solid"].toBool(true) || rugTextile(item)) && base<shell.value("height").toDouble()) {
        const auto walls=partitionWalls(shell);
        // A path whose fill rule was initialized can still carry only a
        // MoveTo at the origin. An empty partition must never block placement.
        if (!walls.isEmpty() && shape.intersects(walls))
            return fail(reason,"The item crosses a partition.");
    }
    if(!item.value("solid").toBool(true))return true;
    for (const auto &value : scene) {
        const auto other=value.toObject();
        if (item.value("id")==other.value("id") || !other.value("solid").toBool(true)) continue;
        const auto otherHeight=wallSpan(other).height();
        const auto otherBase=wallBase(other,otherHeight);
        if (base>=otherBase+otherHeight-.0001 || top<=otherBase+.0001) continue;
        if((wallRoll(item) || wallRoll(other)) && wallTurnEnabled(item) && wallTurnEnabled(other)){
            const auto a=item["wallAnchor"].toObject(),b=other["wallAnchor"].toObject();
            if(a["wall"]==b["wall"] && a["reverse"]==b["reverse"] &&
               wallSilhouette(shell,item).intersected(wallSilhouette(shell,other)).toFillPolygon().size()<=2)continue;
        }
        // A nested shelf or mattress lies inside the carrier's bounding
        // box. Only its own support chain is exempt, never nearby furniture.
        if(contact::related(item,other,scene) || contact::related(other,item,scene))continue;
        if (shape.intersected(objectFootprint(other)).toFillPolygon().size()>2)
            return fail(reason,"Blocked by "+other.value("name").toString()+".");
    }
    return true;
}
bool Document::fits(const QJsonObject &item,QString *reason) const {
    return fitsGroup(item,m_plannerPlacement?placementGroup(item):contact::Poses{},reason);
}
bool Document::fitsGroup(const QJsonObject &item,const QHash<QString,QJsonObject> &group,QString *reason) const {
    auto scene=objects();
    if(group.isEmpty())return fitsAgainst(item,scene,reason);
    for(int i=0;i<scene.size();++i){
        const auto member=group.constFind(scene.at(i).toObject()["id"].toString());
        if(member!=group.cend())scene[i]=member.value();
    }
    for(const auto &member:group)if(!fitsAgainst(member,scene,reason))return false;
    return true;
}
bool Document::canPlace(const QJsonObject &item,QString *reason) const {
    if (item.isEmpty()) return fail(reason,"Choose furniture before placing it.");
    if (m_plannerPlacement) return fits(item,reason);
    if (item.value("roomPlaced").toBool() &&
        (outline(room()).isEmpty() || !item.value("solid").toBool()))
        return fail(reason,"Room placement requires a CAD solid and a room.");
    return true;
}
bool Document::place(const QJsonObject &item) {
    if (objects().size()>=300 || !canPlace(item)) return false;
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
// A stationary carrier is optional. Its hinge/slide keeps world snapshots so
// older readers can still toggle both poses. Interlocked parts follow the root.
bool Document::bindMotionParent(const QString &id,const QString &parentId) {
    auto motions=m_data.value("motions").toArray();
    if (id.isEmpty() || parentId.isEmpty() || id==parentId) return false;
    QSet<QString> ids;
    for (const auto &o:objects()) ids.insert(o.toObject().value("id").toString());
    if (!ids.contains(id) || !ids.contains(parentId)) return false;
    int index=-1;
    for (int i=0;i<motions.size();++i) {
        const auto m=motions.at(i).toObject();
        if (m.value("id")==parentId) return false;
        if (m.value("id")!=id) continue;
        if (index>=0 || m.contains("partition") || !m.value("requires").toString().isEmpty() ||
            (m.value("type")!="hinge" && m.value("type")!="slide")) return false;
        index=i;
    }
    if (index<0) return false;
    auto m=motions.at(index).toObject();
    m.insert("parentId",parentId);
    motions.replace(index,m);
    auto next=m_data;
    next.insert("motions",motions);
    edit(next,"Bind motion to furniture",m_selected);
    return true;
}

static bool carryMotions(bool planner,QJsonObject &next,const QJsonObject &before,const QJsonObject &after) {
    auto motions=next.value("motions").toArray();
    if (motions.isEmpty()) return true;
    const auto id=before.value("id").toString();
    // Preserve legacy world-space motion records. Store the anchor as
    // normalized local coordinates once, then transform it with the item.
    for(int i=0;i<motions.size();++i){
        auto motion=motions.at(i).toObject();
        if(motion["id"]!=id || motion["type"]!="light")continue;
        auto uv=motion["localAnchor"].toArray();
        if(uv.size()!=3){
            const auto p=motion["position"].toArray();if(p.size()!=3)continue;
            const double a=before["angle"].toDouble()*std::acos(-1.)/180.;
            const double x=p.at(0).toDouble()-before["x"].toDouble(),z=p.at(2).toDouble()-before["z"].toDouble();
            uv={.5+(std::cos(a)*x-std::sin(a)*z)/before["w"].toDouble(),
                (p.at(1).toDouble()-before["y"].toDouble())/before["h"].toDouble(),
                .5+(std::sin(a)*x+std::cos(a)*z)/before["d"].toDouble()};
        }
        const auto at=localEmitter(after,uv);
        if(!std::isfinite(at.x()) || !std::isfinite(at.y()) || !std::isfinite(at.z()))return false;
        motion["localAnchor"]=uv;motion["position"]=QJsonArray{at.x(),at.y(),at.z()};
        motions.replace(i,motion);
    }
    next["motions"]=motions;
    bool related=false;
    for (const auto &entry:motions) {
        const auto m=entry.toObject();
        if (!m.contains("partition") && m.value("type")!="light" &&
            (m.value("id")==id || m.value("parentId")==id || m.value("requires")==id)) {
            related=true;
            break;
        }
    }
    if (!related) return true;
    if (motions.size()>128) return false;
    QSet<QString> group{id};
    // Only explicit links connect objects. Never infer a carrier from proximity.
    qsizetype count;
    do {
        count=group.size();
        for (const auto &entry:motions) {
            const auto m=entry.toObject();
            if (m.contains("partition") || m.value("type")=="light") continue;
            const auto key=m.value("id").toString();
            for (const auto field:{"parentId","requires"}) {
                const auto link=m.value(field).toString();
                if (!link.isEmpty() && (group.contains(key) || group.contains(link))) {
                    group.insert(key);
                    group.insert(link);
                }
            }
        }
        if (group.size()>300) return false;
    } while (group.size()!=count);
    auto items=next.value("objects").toArray();
    QHash<QString,int> indices;
    for (int i=0;i<items.size();++i) {
        const auto key=items.at(i).toObject().value("id").toString();
        if (group.contains(key)) indices.insert(key,i);
    }
    if (indices.size()!=group.size()) return false;
    const double yaw=after.value("angle").toDouble()-before.value("angle").toDouble();
    const double c=qCos(qDegreesToRadians(yaw)),s=qSin(qDegreesToRadians(yaw));
    auto transform=[&](QJsonArray &v,bool direction=false) {
        if (v.size()!=3) return false;
        for (const auto &n:v) if (!n.isDouble()) return false;
        double x=v.at(0).toDouble(),y=v.at(1).toDouble(),z=v.at(2).toDouble();
        if (!direction) {
            x-=before.value("x").toDouble();
            z-=before.value("z").toDouble();
            y+=after.value("y").toDouble()-before.value("y").toDouble();
        }
        v=QJsonArray{c*x+s*z+(direction?0:after.value("x").toDouble()),y,
                     c*z-s*x+(direction?0:after.value("z").toDouble())};
        for (const auto &n:v) if (!std::isfinite(n.toDouble())) return false;
        return true;
    };
    auto relocate=[&](QJsonObject &pose) {
        QJsonArray p{pose.value("x"),pose.value("y"),pose.value("z")};
        if (!transform(p) || !pose.value("angle").isDouble()) return false;
        pose.insert("x",p.at(0));
        pose.insert("y",p.at(1));
        pose.insert("z",p.at(2));
        pose.insert("angle",pose.value("angle").toDouble()+yaw);
        return true;
    };
    QSet<QString> moved;
    for (int i=0;i<motions.size();++i) {
        auto m=motions.at(i).toObject();
        const auto key=m.value("id").toString();
        if (!group.contains(key) || m.contains("partition") || m.value("type")=="light") continue;
        if (moved.contains(key) || (m.value("type")!="hinge" && m.value("type")!="slide")) return false;
        moved.insert(key);
        const auto current=key==id?before:items.at(indices.value(key)).toObject();
        const QString side=m.value("active").toBool()?"opened":"closed";
        auto item=key==id?after:current;
        for (const auto field:{"asset","x","y","z","w","h","d","angle"})
            if (current.value(field)!=m.value(side).toObject().value(field)) return false;
        for (const auto field:{"closed","opened"}) {
            auto pose=m.value(field).toObject();
            if (!next.value("assets").toObject().contains(pose.value("asset").toString()) ||
                !relocate(pose)) return false;
            for (const auto dim:{"w","h","d"}) if (!(pose.value(dim).toDouble()>0)) return false;
            if (side==field) {
                for (const auto attr:{"asset","w","h","d"}) if (pose.value(attr)!=item.value(attr)) return false;
                for (const auto attr:{"x","y","z","angle"}) {
                    if (key==id) pose.insert(attr,item.value(attr));
                    else item.insert(attr,pose.value(attr));
                }
            }
            m.insert(field,pose);
        }
        for (const auto field:{"origin","axis"}) {
            if (!m.contains(field) || m.value(field).isNull()) continue;
            auto v=m.value(field).toArray();
            if (!transform(v,QLatin1String(field)=="axis")) return false;
            m.insert(field,v);
        }
        motions.replace(i,m);
        items.replace(indices.value(key),item);
    }
    if (moved.isEmpty()) return false;
    for (const auto &entry:motions) {
        const auto m=entry.toObject();
        if (!moved.contains(m.value("id").toString())) continue;
        const auto link=m.value("requires").toString();
        if ((!link.isEmpty() && !moved.contains(link)) ||
            moved.contains(m.value("parentId").toString())) return false;
    }
    if (group.size()-moved.size()>1) return false;
    for (const auto &key:group) {
        if (key==id || moved.contains(key)) continue;
        auto carrier=items.at(indices.value(key)).toObject();
        if (!relocate(carrier)) return false;
        items.replace(indices.value(key),carrier);
    }
    next.insert("objects",items);
    next.insert("motions",motions);
    QString error;
    if (!validDocument(next,&error)) return false;
    if (planner && group.size()>1) {
        // Check the whole assembly against walls and external obstacles.
        // A rack inside its own cabinet is intentional.
        QJsonArray outside;
        for (const auto &entry:items)
            if (!group.contains(entry.toObject().value("id").toString())) outside.append(entry);
        // A carried item is not an external obstacle, or an orphan in
        // the temporary document used to check mechanical links.
        QJsonArray stationary;
        for(const auto &entry:outside) {
            auto cursor=contact::parent(entry.toObject());
            while(!cursor.isEmpty() && !group.contains(cursor))cursor=contact::parent(contact::find(items,cursor));
            if(cursor.isEmpty())stationary.append(entry);
        }
        auto scene=next;
        scene.insert("objects",stationary);
        Document obstacles;
        if (!obstacles.recover(scene,&error)) return false;
        for (const auto &key:group)
            if (!obstacles.fits(items.at(indices.value(key)).toObject())) return false;
    }
    return true;
}

#include "document_decor.inc"
#include "document_row.inc"
std::optional<Replacement> Document::replacement(const PreparedFurniture &source,const QString &targetId,QString *reason) const {
    auto model=source.item;
    const auto target=contact::find(objects(),targetId);
    if(target.isEmpty() || model.isEmpty() || isCad(target) || isCad(model) ||
       target["kind"]=="procedural" || model.value("kind")=="procedural" ||
       target.contains("artwork") || target.contains("textile") ||
       target["hung"].toBool() || model.value("hung").toBool() ||
       placementHint(model)=="wall" || placementHint(model)=="ceiling" ||
       placementHint(target)=="wall" || placementHint(target)=="ceiling"){
        fail(reason,tr("Choose a freestanding item to replace."));return {};
    }
    for(const auto &raw:data()["motions"].toArray()){
        const auto m=raw.toObject();
        if(m["id"]==targetId || m["parentId"]==targetId || m["requires"]==targetId){
            fail(reason,tr("This item has linked parts."));return {};
        }
    }
    for(auto key:{"id","x","y","z","angle"})model.insert(key,target[key]);
    model.remove("restsOn");
    if(target.contains("restsOn"))model.insert("restsOn",target["restsOn"]);
    if(target.contains("furnitureFinish") && hasFurnitureMaterial(model))model.insert("furnitureFinish",target["furnitureFinish"]);
    if(target.contains("materialGraph") && hasFurnitureMaterial(model))model.insert("materialGraph",target["materialGraph"]);
    std::optional<double> level;
    std::optional<contact::Deck> surface;
    if(m_plannerPlacement){
        if(contact::floorOnly(model) && model.contains("restsOn")){
            fail(reason,tr("This model needs floor space."));return {};
        }
        const auto kind=model.value("kind").toString();
        bool covered=false;
        std::optional<double> previousPlane;
        if(kind=="import")for(const auto &raw:objects()){
            const auto child=raw.toObject();
            if(contact::parent(child)!=targetId)continue;
            covered|=child["textile"]=="tablecloth";
            if(previousPlane && std::abs(*previousPlane-child["y"].toDouble())>.001){
                // A single measured plane cannot safely replace a shelving unit.
                fail(reason,tr("Move the fitted items off this surface first."));return {};
            }
            previousPlane=child["y"].toDouble();
        }
        for(const auto &raw:objects()){
            const auto child=raw.toObject();
            if(contact::parent(child)!=targetId)continue;
            if(contact::onFace(child)){
                fail(reason,tr("Move the side-mounted items first."));return {};
            }
            const bool cloth=child["textile"]=="tablecloth",pad=child["kind"]=="mattress";
            if(kind=="import"){
                // Do not infer a tabletop from the overall GLB bounding box.
                // Keep the actual load at its existing x/z and dimensions,
                // including off-centre loads. Reject holes and narrow tops.
                if(!surface)surface=contact::exposedDeck(model,{},source.bytes,covered);
                auto load=child;
                if(!surface || !contact::fit(load,model,*surface,0.)){
                    fail(reason,tr("The item no longer fits on its support."));return {};
                }
                // An existing hem must still fall *outside* the new sides.
                // A larger top would poke through it, even if the bounds fit.
                if(cloth && ((child["drape"]=="round")!=surface->round ||
                   std::abs(surface->rect.width()-child["w"].toDouble()/.985)>.006 ||
                   std::abs(surface->rect.height()-child["d"].toDouble()/.985)>.006 ||
                   length(contact::rotate(contact::centre(child)-contact::centre(model),-model.value("angle").toDouble())-
                          surface->rect.center())>.004)){
                    fail(reason,tr("Move the fitted items off this surface first."));return {};
                }
                level=(surface->y-model.value("y").toDouble())/model.value("h").toDouble();
            }else if((cloth && kind!="table" && kind!="desk" && kind!="side_table") ||
                     (pad && kind!="bed") ||
                     (!cloth && !pad && child["restsOn"].toObject()["level"].toDouble()<.9999 && target["kind"]!="bed")){
                fail(reason,tr("Move the fitted items off this surface first."));return {};
            }else if(cloth || pad){
                level=kind=="bed"?(contact::deck(model).y-model.value("y").toDouble())/model.value("h").toDouble():1.;
            }
        }
    }
    if(level && (!std::isfinite(*level) || *level<=0 || *level>1.000001)){
        fail(reason,tr("The item no longer fits on its support."));return {};
    }
    if(level)*level=std::min(*level,1.);
    const auto poses=carriedPoses(model,level);
    if(m_plannerPlacement ? !fitsGroup(model,poses,reason) : !canPlace(model,reason))return {};
    return Replacement{model,poses};
}
bool Document::replaceFurniture(const PreparedFurniture &prepared,QString *reason,const QString &targetId) {
    const auto proposal=replacement(prepared,targetId.isEmpty()?selection():targetId,reason);
    if(!proposal)return false;
    const auto &item=proposal->item;
    if(item["kind"]=="import"){
        const auto hash=QString::fromLatin1(QCryptographicHash::hash(prepared.bytes,QCryptographicHash::Sha256).toHex());
        if(hash!=item["asset"].toString() || prepared.bytes.isEmpty())return fail(reason,tr("The model bytes have changed."));
    }else if(!prepared.bytes.isEmpty() || candidate(item["kind"].toString(),{}).isEmpty()){
        return fail(reason,tr("Unknown furniture model."));
    }
    return commitPose(item,&prepared,reason,&proposal->poses);
}
bool Document::move(const QJsonObject &item) {
    return commitPose(item,nullptr,nullptr);
}
bool Document::commitPose(const QJsonObject &item,const PreparedFurniture *replacement,QString *reason,
                          const QHash<QString,QJsonObject> *refit) {
    const auto group=refit?*refit:placementGroup(item);
    if(item.isEmpty() || (m_plannerPlacement ? !fitsGroup(item,group,reason) : !canPlace(item,reason)))return false;
    auto list=objects();
    for (qsizetype index=0;index<list.size();++index) {
        const auto previous=list[index].toObject();
        if (previous.value("id")==item.value("id")) {
            if (previous==item) return true;
            if(item["kind"]=="procedural")for(const auto *field:{"w","h","d","geometryGraph"})if(previous[field]!=item[field])return false;
            const auto old=list;
            list.replace(index,item);
            for(int i=0;i<list.size();++i) {
                const auto member=group.constFind(list.at(i).toObject()["id"].toString());
                if(member!=group.cend())list[i]=member.value();
            }
            auto next=data();
            next.insert("objects",list);
            if (!carryMotions(m_plannerPlacement,next,previous,list.at(index).toObject()))return false;
            if(m_plannerPlacement && group.size()>1 && !next.value("motions").toArray().isEmpty()){
                for(int i=0;i<list.size();++i){
                    if(i==index || !group.contains(list.at(i).toObject()["id"].toString()))continue;
                    if(!carryMotions(true,next,old.at(i).toObject(),list.at(i).toObject()))return false;
                }
            }
            QString label=isCad(item)?"Transform body":"Move furniture";
            if (previous.value("roomPlaced").toBool()!=item.value("roomPlaced").toBool())
                label=item.value("roomPlaced").toBool()?"Place CAD body in room":"Release room placement";
            if(replacement){
                if(!replacement->bytes.isEmpty()){
                    auto assets=next.value("assets").toObject();
                    assets.insert(item["asset"].toString(),QString::fromLatin1(replacement->bytes.toBase64()));
                    next["assets"]=assets;
                }
                if(QJsonDocument(next).toJson().size()>40'000'000)return fail(reason,tr("This model exceeds the project size limit."));
                if(!validDocument(next,reason))return false;
                label=tr("Replace furniture");
            }
            edit(next,label,replacement?item["id"].toString():m_selected);
            return true;
        }
    }
    return false;
}
bool Document::setFurnitureMaterial(const QString &id,QJsonObject finish) {
    if (id.isEmpty() || !validFinish(finish)) return false;
    if (finish.contains("tint")) {
        const auto tint=QColor(finish.value("tint").toString()).name();
        if (tint=="#ffffff") finish.remove("tint");
        else finish.insert("tint",tint);
    }
    auto items=objects();
    for (qsizetype i=0;i<items.size();++i) {
        auto item=items[i].toObject();
        if (item.value("id")!=id || !hasFurnitureMaterial(item)) continue;
        const auto previous=item;
        if (finish.isEmpty()) item.remove("furnitureFinish");
        else item.insert("furnitureFinish",finish);
        if (item==previous) return true;
        items.replace(i,item);
        auto next=data();
        next.insert("objects",items);
        edit(next,finish.isEmpty()?"Reset furniture material":"Edit furniture material",m_selected);
        return true;
    }
    return false;
}
bool Document::addImported(const QByteArray &bytes,int node,double scale,QString *reason) {
    const auto prepared=prepareFurniture(bytes,node,scale,{},reason);
    return prepared && placeFurniture(*prepared,{},reason);
}
std::optional<PreparedFurniture> Document::prepareFurniture(
    const QByteArray &bytes,int node,double scale,const QString &name,QString *reason) const {
    const auto roots=readGlb(bytes,reason);
    if (roots.isEmpty()) return {};
    if (node<0 || node>=roots.size() || roots[node].mesh.isEmpty() || roots[node].architecture) {
        fail(reason,"Choose a GLB mesh for furniture.");
        return {};
    }
    if (!std::isfinite(scale) || scale<.001 || scale>1000) {
        fail(reason,"The furniture scale is outside the supported range.");
        return {};
    }
    const auto &root=roots[node];
    const auto extents=(root.maximum-root.minimum)*scale;
    if (extents.x()>30 || extents.y()>30 || extents.z()>30) {
        fail(reason,"Set the source scale so the furniture is below 30 metres in each dimension.");
        return {};
    }
    const auto asset=QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
    return PreparedFurniture{bytes,{{"kind","import"},{"name",name.isEmpty()?root.name:name},
                                    {"asset",asset},{"node",node},{"w",std::max(.001f,extents.x())},
                                    {"d",std::max(.001f,extents.z())},{"h",std::max(.001f,extents.y())},
                                    {"color","#9d8870"},{"y",0},{"angle",0},{"solid",true},{"on",false}}};
}
bool Document::replaceTextile(const PreparedFurniture &prepared,QString *reason) {
    const auto before=selectedObject();
    const auto a=before["behavior"].toObject(),b=prepared.item["behavior"].toObject();
    if(a["type"]!="textile" || b["type"]!="textile" || a["familyId"]!=b["familyId"] ||
       !validBehavior(b) || !validBehavior(a))return fail(reason,tr("Choose another variant of this textile."));
    const bool hung=before["hung"].toBool();
    if(hung!=(b["placement"]=="wall"))return fail(reason,tr("Hang or lay the textile before switching to this variant."));
    auto after=prepared.item;
    for(const auto *key:{"id","x","y","z","angle","floorPose","wallAnchor","looseRoll","furnitureFinish","materialGraph"})
        if(before.contains(key))after[key]=before[key];
    const auto sourceSize=before["catalogSize"].toArray();
    if(sourceSize.size()==3){
        int i=0;
        for(const auto *key:{"w","h","d"}){
            const bool swapped=hung!=(a["placement"]=="wall");
            const auto original=sourceSize.at(swapped && i>0 ? 3-i : i).toDouble();++i;
            if(original<=0)continue;
            const double measured=after.value(key).toDouble()*before[key].toDouble()/original;
            if(measured<=0 || measured>30)return fail(reason,tr("This variant is too large."));
            after[key]=measured;
        }
    }
    if(!canPlace(after,reason))return false;
    auto next=data();auto list=objects();auto assets=next["assets"].toObject();
    const auto hash=QString::fromLatin1(QCryptographicHash::hash(prepared.bytes,QCryptographicHash::Sha256).toHex());
    if(hash!=after["asset"].toString())return fail(reason,tr("The model bytes have changed."));
    assets.insert(hash,QString::fromLatin1(prepared.bytes.toBase64()));
    for(int i=0;i<list.size();++i)if(list.at(i).toObject()["id"]==m_selected){list.replace(i,after);break;}
    next["objects"]=list;next["assets"]=assets;
    if(QJsonDocument(next).toJson().size()>40'000'000)return fail(reason,tr("This variant is too large."));
    edit(next,tr("Change textile variant"),m_selected);return true;
}
bool Document::resolveFurniturePosition(QJsonObject &furniture,std::optional<QPointF> position,
                                        QString *reason,bool fromPreview) const {
    auto bounds=insideOutline(room()).boundingRect();
    if (bounds.isEmpty()) bounds=QRectF(-3,-3,6,6);
    const auto centre=bounds.center();
    auto placeAt=[&](QPointF p) {
        // A drag preview is already resolved, including the wall normal or the
        // sub-grid pointer position. A second snap on release would move it.
        furniture=atPosition(furniture,p,position.has_value() && fromPreview);
        return canPlace(furniture,reason);
    };
    bool found=placeAt(position.value_or(centre));
    if (position && !found) return false;
    for (int ring=1;!found && ring<=std::ceil(std::max(bounds.width(),bounds.height())*5);++ring) {
        for (int offset=-ring;!found && offset<=ring;++offset) {
            for (const auto &point : {QPointF(ring,offset),QPointF(-ring,offset),QPointF(offset,ring),QPointF(offset,-ring)}) {
                if (const auto to=centre+point*.1; bounds.contains(to) && placeAt(to)) { found=true; break; }
            }
        }
    }
    if (!found) return fail(reason,"No clear position for this model. Try a smaller scale or use Free placement.");
    return true;
}
bool Document::placeBuiltin(const QString &kind,QString *reason) {
    if(objects().size()>=300)return fail(reason,"The document already contains 300 objects.");
    auto item=candidate(kind,{});
    if(item.isEmpty())return fail(reason,tr("Unknown furniture model."));
    return resolveFurniturePosition(item,{},reason,false) && place(item);
}
bool Document::placeFurniture(const PreparedFurniture &prepared,std::optional<QPointF> position,QString *reason,bool fromPreview) {
    if (objects().size()>=300) return fail(reason,"The document already contains 300 objects.");
    auto furniture=prepared.item;
    if(m_plannerPlacement && placementHint(furniture)=="wall" && !flatTextile(furniture) && !furniture.value("hung").toBool())
        return fail(reason,tr("Drag this model onto a visible wall in 3D."));
    const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    furniture.insert("id",id);
    if(!resolveFurniturePosition(furniture,position,reason,fromPreview))return false;
    auto next=data();
    auto assets=next.value("assets").toObject();
    const auto key=furniture.value("asset").toString();
    assets.insert(key,QString::fromLatin1(prepared.bytes.toBase64()));
    next.insert("assets",assets);
    auto items=objects();
    items.append(furniture);
    next.insert("objects",items);
    if (QJsonDocument(next).toJson(QJsonDocument::Indented).size()>40'000'000)
        return fail(reason,"This import would exceed the 40 MB document limit.");
    edit(next,"Place "+furniture.value("name").toString(),id);
    return true;
}
void Document::removePartition(int wall) {
    if (!isPartitionWall(wall)) return;
    // Removing a host is not moving the next wall into its place. Keep
    // furniture in world space and remap indices before any validation.
    auto next=data();
    auto shell=room();
    auto parts=shell["partitions"].toArray();
    const int index=wall-int(shell["points"].toArray().size());
    parts.removeAt(index);
    shell["partitions"]=parts;

    if (shell.contains("wallLayers")) {
        auto layers=shell["wallLayers"].toArray();
        for (int i=int(layers.size())-1;i>=0;--i) {
            auto entry=layers.at(i).toObject();
            const int host=entry["wall"].toInt(-1);
            if (host==wall) layers.removeAt(i);
            else if (host>wall) { entry["wall"]=host-1; layers[i]=entry; }
        }
        if (layers.isEmpty()) shell.remove("wallLayers");
        else shell["wallLayers"]=layers;
    }
    if (shell.contains("wallPaint")) {
        auto paint=shell["wallPaint"].toObject();
        auto walls=paint["walls"].toObject();
        auto faces=paint["faces"].toObject();
        const auto locator=[&](int i){return wallPaintLocator(room(),{wall-index+i,1});};
        const auto removed=walls.take(locator(index)).toString();
        for (int i=index;i<parts.size();++i) {
            const auto key=locator(i+1);
            if (walls.contains(key)) walls.insert(locator(i),walls.take(key));
        }
        if (!removed.isEmpty() && std::none_of(walls.constBegin(),walls.constEnd(),
            [&](const auto &value){return value==removed;})) {
            faces.remove(removed+"/a");
            faces.remove(removed+"/b");
        }
        paint["walls"]=walls;
        paint["faces"]=faces;
        shell["wallPaint"]=paint;
    }
    QString reason;
    if (!validRoom(shell,&reason)) { emit editBlocked(reason); return; }
    next["room"]=shell;

    auto items=objects();
    for (int i=0;i<items.size();++i) {
        auto item=items.at(i).toObject();
        auto anchor=item.value("wallAnchor").toObject();
        const int host=anchor["wall"].toInt(-1);
        if (host<wall) continue;
        if (host==wall) releaseWall(item);
        else { anchor["wall"]=host-1; item["wallAnchor"]=anchor; }
        items[i]=item;
    }
    next["objects"]=items;
    // Door motion records use partition-relative indices. A linked door
    // belongs to its host; independent furniture and its assets survive.
    if (next.contains("motions")) {
        auto bindings=next["motions"].toArray();
        QSet<QString> removed;
        for (int i=int(bindings.size())-1;i>=0;--i) {
            auto motion=bindings.at(i).toObject();
            const int host=motion.value("partition").toInt(-1);
            if (host==index) {
                const auto id=motion["id"].toString();
                if (!id.isEmpty()) removed.insert(id);
                bindings.removeAt(i);
            } else if (host>index) { motion["partition"]=host-1; bindings[i]=motion; }
        }
        if (!removed.isEmpty()) for (int i=0;i<bindings.size();++i) {
            auto motion=bindings.at(i).toObject();
            for (const auto key:{"requires","parentId"})
                if (removed.contains(motion.value(key).toString())) motion.remove(key);
            bindings[i]=motion;
        }
        next["motions"]=bindings;
    }
    edit(next,tr("Delete partition"),{});
}
void Document::removeSelection() {
    if (m_partitionWall>=0) { removePartition(m_partitionWall); return; }
    if (m_selected.isEmpty()) return;
    const auto selected=selectedObject();
    // If lowering is unsafe, keep the original poses and release only the
    // immediate links. Undo still restores the complete original assembly.
    if((selected["textile"]=="tablecloth" || selected["kind"]=="mattress") &&
       changeCover(selected,false))return;
    QJsonArray list;
    for (const auto &raw : objects()) {
        auto other=raw.toObject();
        if(other.value("id").toString()==m_selected)continue;
        if(contact::parent(other)==m_selected)other.remove("restsOn");
        list.append(other);
    }
    auto next=data();
    next.insert("objects",list);
    if(next.contains("motions")){
        auto bindings=next["motions"].toArray();
        for(int i=bindings.size()-1;i>=0;--i){
            const auto b=bindings.at(i).toObject();
            if(b["id"]==m_selected && b["type"]=="light")bindings.removeAt(i);
        }
        next["motions"]=bindings;
    }
    if (!selectedDrafting().isEmpty()) {
        QJsonArray entities;
        for (const auto &entry : drafting())
            if (entry.toObject().value("id").toString()!=m_selected) entities.append(entry);
        next.insert("drafting",entities);
    }
    edit(next,"Delete selection",{});
}
bool Document::setLightGraph(const QJsonObject &graph) {
    if (!validLightGraph(graph)) return false;
    auto current=data(), plan=room();
    plan.insert("lightGraph",graph);
    current.insert("room",plan);
    edit(current,"Edit light graph",selection());
    return true;
}

bool Document::commitWallFinish(WallFace face,const QJsonObject &finish,const QString &command,QString *error) {
    auto shell=room();
    const auto locator=wallPaintLocator(shell,face);
    if (locator.isEmpty()) return fail(error,"Select a wall side.");
    auto paint=shell.value("wallPaint").toObject();
    auto walls=paint.value("walls").toObject();
    if (!walls.contains(locator)) walls.insert(locator,QUuid::createUuid().toString(QUuid::WithoutBraces));
    paint.insert("walls",walls);
    auto faces=paint.value("faces").toObject();
    faces.insert(wallPaintKey(paint,locator,face.side),finish);
    paint.insert("faces",faces);
    shell.insert("wallPaint",paint);
    auto next=data();
    next.insert("room",shell);
    if (QJsonDocument(next).toJson(QJsonDocument::Indented).size()>40'000'000)
        return fail(error,"This paint edit would exceed the 40 MB document limit.");
    edit(next,command,selection());
    return true;
}
bool Document::setWallFill(WallFace face,const QColor &color,QString *error) {
    if (!color.isValid()) return fail(error,"Choose a paint colour.");
    auto finish=wallFinish(room(),face);
    finish.insert("fill",color.name());
    return commitWallFinish(face,finish,"Fill wall side",error);
}
bool Document::addWallStroke(WallFace face,const QJsonObject &stroke,QString *error) {
    const auto points=stroke.value("points").toArray();
    if (points.isEmpty() || points.size()>4096) return fail(error,"The brush stroke has an invalid length.");
    auto finish=wallFinish(room(),face);
    auto layers=finish.value("layers").toArray();
    if (layers.isEmpty()) layers.append(QJsonObject{{"id",QUuid::createUuid().toString(QUuid::WithoutBraces)},
                                                    {"name","Paint"},{"strokes",QJsonArray{}}});
    auto layer=layers.last().toObject();
    auto strokes=layer.value("strokes").toArray();
    if (strokes.size()>=256) return fail(error,"This paint layer already contains 256 strokes.");
    strokes.append(stroke);
    layer.insert("strokes",strokes);
    layers.replace(layers.size()-1,layer);
    finish.insert("layers",layers);
    return commitWallFinish(face,finish,"Paint wall stroke",error);
}
bool Document::setInteriorLighting(bool enabled,QString *error) {
    if(outline(room()).isEmpty())return fail(error,"Create or open a room before changing its lighting style.");
    auto properties=room();if(enabled)properties.insert("renderStyle","interior");else properties.remove("renderStyle");
    auto next=data();next.insert("room",properties);if(enabled)next.insert("version",std::max(5,next.value("version").toInt()));
    edit(next,"Change lighting style",selection());return true;
}
bool Document::setWindowLook(QJsonObject look,bool storeCopy) {
    auto shell=room();if(outline(shell).isEmpty() || !validWindowLook(look))return false;
    auto state=data();state["version"]=5;
    if(storeCopy)shell["windowLookCopy"]=look;
    else {shell["renderStyle"]="interior";shell["windowLook"]=look;}
    state["room"]=shell;
    edit(state,storeCopy?tr("Save lighting copy"):tr("Window light"),selection());return true;
}
bool Document::applyRenderPreset(int lighting, bool interior, const QJsonObject &look, PresetScope scope) {
    auto shell=room();
    if(outline(shell).isEmpty() || lighting<0 || lighting>2 || !validWindowLook(look))return false;
    auto state=data();
    const bool scene=scope==PresetScope::SceneLighting;
    // A neutral scene preset changes only the mood and active look. Preserve
    // the room's inactive window-light settings, including an absent look.
    if(!scene || shell.value("lighting").toInt()!=lighting)shell["lighting"]=lighting;
    if(!scene || interior){
        auto merged=shell.value("windowLook").toObject();
        const auto known=defaultWindowLook();
        for(auto it=known.begin();it!=known.end();++it)merged.remove(it.key());
        for(auto it=look.begin();it!=look.end();++it)if(known.contains(it.key()))merged.insert(it.key(),it.value());
        shell["windowLook"]=merged;
        state["version"]=std::max(5,state.value("version").toInt());
    }
    if(interior)shell["renderStyle"]="interior";
    else if(!scene || shell.value("renderStyle")=="interior")shell.remove("renderStyle");
    state["room"]=shell;
    edit(state,scene?tr("Apply lighting preset"):tr("Apply render preset"),selection(),selectedPartitionWall());
    return true;
}
void Document::setLighting(int preset) {
    auto next=data(), properties=room();
    properties.insert("lighting",std::clamp(preset,0,2));
    next.insert("room",properties);
    edit(next,"Change lighting",selection());
}
}

#include "cad.hpp"
#include "sketch.hpp"
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <Poly.hxx>
#include <STEPControl_Reader.hxx>
#include <STEPControl_Writer.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax2.hxx>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineF>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace kriv {
namespace {
constexpr double tolerance=.02;
constexpr qsizetype maxStepBytes=4'000'000;

QPointF rotate(QPointF p,double degrees) {
    const double angle=qDegreesToRadians(degrees);
    return {p.x()*std::cos(angle)-p.y()*std::sin(angle),p.x()*std::sin(angle)+p.y()*std::cos(angle)};
}
double number(const QJsonObject &object,const char *key,double minimum,double maximum) {
    const auto v=object.value(key);
    const auto n=v.toDouble();
    if (!v.isDouble() || !std::isfinite(n) || n<minimum || n>maximum)
        throw std::runtime_error(QString("Invalid %1. Use %2–%3 mm.").arg(key).arg(minimum).arg(maximum).toStdString());
    return n;
}
double signedArea(const QPolygonF &points) {
    double result=0;
    for (qsizetype i=0;i<points.size();++i) {
        const auto a=points[i],b=points[(i+1)%points.size()];
        result+=a.x()*b.y()-a.y()*b.x();
    }
    return result*.5;
}
double distanceTo(QPointF p,QLineF edge) {
    const QPointF v=edge.p2()-edge.p1();
    const auto t=std::clamp(QPointF::dotProduct(p-edge.p1(),v)/QPointF::dotProduct(v,v),0.0,1.0);
    return QLineF(p,edge.pointAt(t)).length();
}
QList<QLineF> closedEdges(const QPolygonF &points) {
    QList<QLineF> edges;
    for (qsizetype i=0;i<points.size();++i) edges.append({points[i],points[(i+1)%points.size()]});
    return edges;
}
struct Shape {
    TopoDS_Shape value;
    QVector3D size;
    gp_Pnt centre;
    double volume=0;
    bool solid=false;
};
Shape inspect(TopoDS_Shape value,bool solid) {
    if (value.IsNull() || !BRepCheck_Analyzer(value).IsValid())
        throw std::runtime_error("Open CASCADE could not build a valid shape.");
    if (solid) {
        TopExp_Explorer solids(value,TopAbs_SOLID);
        if (!solids.More()) throw std::runtime_error("STEP must contain one closed solid.");
        solids.Next();
        if (solids.More()) throw std::runtime_error("This import expects one solid. Split the assembly first.");
    }
    Bnd_Box box;
    BRepBndLib::AddOptimal(value,box,false,false);
    if (box.IsVoid() || box.IsOpen()) throw std::runtime_error("The shape has no finite bounds.");
    double x,y,z,xx,yy,zz;
    box.Get(x,y,z,xx,yy,zz);
    auto bounds=QVector3D(xx-x,zz-z,yy-y);
    if (std::max({bounds.x(),bounds.y(),bounds.z()})>30000.f ||
        (solid && std::min({bounds.x(),bounds.y(),bounds.z()})<tolerance))
        throw std::runtime_error("Shape extents are outside the supported range.");
    GProp_GProps props;
    if (solid) BRepGProp::VolumeProperties(value,props,true);
    if (solid && (!std::isfinite(props.Mass()) || props.Mass()<=0))
        throw std::runtime_error("The solid needs a positive enclosed volume.");
    return {value,bounds,gp_Pnt((x+xx)*.5,(y+yy)*.5,z),props.Mass(),solid};
}
Shape readStep(const QJsonObject &cad) {
    const auto encoded=cad.value("step").toString().toLatin1();
    if (encoded.isEmpty() || encoded.size()>maxStepBytes*4/3+4)
        throw std::runtime_error("Choose a STEP file up to 4 MB.");
    const auto bytes=QByteArray::fromBase64(encoded,QByteArray::AbortOnBase64DecodingErrors);
    QTemporaryFile exchange;
    if (!bytes.trimmed().startsWith("ISO-10303-21;") || bytes.size()>maxStepBytes ||
        !exchange.open() || exchange.write(bytes)!=bytes.size() || !exchange.flush())
        throw std::runtime_error("Unable to read the embedded STEP file.");
    STEPControl_Reader reader;
    if (reader.ReadFile(qPrintable(exchange.fileName()))!=IFSelect_RetDone || reader.TransferRoots()<1)
        throw std::runtime_error("Open CASCADE could not import this STEP file.");
    return inspect(reader.OneShape(),true);
}
Shape build(const QJsonObject &cad) {
    if (cad.value("step").isString()) return readStep(cad);
    number(cad,"width",.5,30000);
    number(cad,"depth",.5,30000);
    const auto height=number(cad,"height",0,30000);
    const auto profile=cad.value("profile").toArray();
    if (profile.size()<3 || profile.size()>32 || !cad.value("holes").isArray())
        throw std::runtime_error("A profile needs 3–32 corners.");
    for (const auto &entry : profile) {
        const auto pair=entry.toArray();
        if (pair.size()!=2 || !pair[0].isDouble() || !pair[1].isDouble() ||
            pair[0].toDouble()<0 || pair[0].toDouble()>1 || pair[1].toDouble()<0 || pair[1].toDouble()>1)
            throw std::runtime_error("The sketch contains an invalid coordinate.");
    }
    auto positions=profileMm(cad);
    if (cad.contains("sketch")) {
        const auto sketch=cad.value("sketch").toObject();
        const auto seed=readSketchPoints(sketch.value("points").toArray());
        if (!sketch.value("constraints").isArray() || seed.size()!=positions.size())
            throw std::runtime_error("The sketch definition is incomplete.");
        QString error;
        const auto solved=solveSketch(seed,sketch.value("constraints").toArray(),&error);
        if (!solved) throw std::runtime_error(error.toStdString());
        const auto bounds=seed.boundingRect();
        for (qsizetype i=0;i<positions.size();++i)
            if (QLineF(seed[i],solved->points[i]).length()>1e-4 ||
                QLineF(seed[i]-bounds.topLeft(),positions[i]).length()>1e-4)
                throw std::runtime_error("Saved sketch coordinates do not match their constraints or profile.");
        if (std::abs(bounds.width()-cad.value("width").toDouble())>1e-4 ||
            std::abs(bounds.height()-cad.value("depth").toDouble())>1e-4)
            throw std::runtime_error("Saved sketch bounds do not match the solved profile.");
    }
    if (std::abs(signedArea(positions))<.05) throw std::runtime_error("The sketch has no area.");
    if (signedArea(positions)<0) std::reverse(positions.begin(),positions.end());
    const auto edges=closedEdges(positions);
    for (qsizetype i=0;i<edges.size();++i) {
        if (edges[i].length()<tolerance) throw std::runtime_error("Two sketch points are too close.");
        for (qsizetype j=i+2;j<edges.size();++j) {
            if (i==0 && j==edges.size()-1) continue;
            if (edges[i].intersects(edges[j])==QLineF::BoundedIntersection)
                throw std::runtime_error("The profile crosses itself.");
        }
    }
    BRepBuilderAPI_MakePolygon wire;
    for (const auto &p : positions) wire.Add(gp_Pnt(p.x(),p.y(),0));
    wire.Close();
    BRepBuilderAPI_MakeFace face(wire.Wire(),true);
    if (!face.IsDone()) throw std::runtime_error("The sketch does not bound a planar face.");
    const auto holes=cad.value("holes").toArray();
    if (holes.size()>12) throw std::runtime_error("A body supports up to twelve through holes.");
    if (height==0 && !holes.isEmpty()) throw std::runtime_error("Extrude the profile before adding holes.");
    if (height==0) return inspect(face.Face(),false);
    if (height<tolerance) throw std::runtime_error("The extrusion is too thin.");
    TopoDS_Shape result=BRepPrimAPI_MakePrism(face.Face(),gp_Vec(0,0,height)).Shape();
    QList<QPair<QPointF,double>> circles;
    for (const auto &raw : holes) {
        const auto hole=raw.toObject();
        const auto min=cad.contains("sketch")?-60000:0;
        const auto max=cad.contains("sketch")?60000:30000;
        number(hole,"x",min,max);
        number(hole,"z",min,max);
        if (hole.contains("suppressed") && !hole.value("suppressed").isBool())
            throw std::runtime_error("Invalid feature suppression state.");
        if (hole.contains("centered") && !hole.value("centered").isBool())
            throw std::runtime_error("Hole placement is invalid.");
        const auto position=holeCentre(cad,hole);
        const auto radius=number(hole,"diameter",.5,30000)*.5;
        if (hole.value("suppressed").toBool()) continue;
        if (!positions.containsPoint(position,Qt::OddEvenFill) ||
            std::any_of(edges.begin(),edges.end(),[&](QLineF edge){return distanceTo(position,edge)<=radius+tolerance;}))
            throw std::runtime_error("A through hole would cross the profile boundary.");
        for (const auto &[p,r] : circles)
            if (QLineF(p,position).length()<=r+radius+tolerance)
                throw std::runtime_error("The through holes would touch or overlap.");
        circles.append({position,radius});
        const gp_Ax2 axis(gp_Pnt(position.x(),position.y(),-1),gp_Dir(0,0,1));
        const auto tool=BRepPrimAPI_MakeCylinder(axis,radius,height+2).Shape();
        BRepAlgoAPI_Cut cut(result,tool);
        if (!cut.IsDone()) throw std::runtime_error("The through-hole operation failed.");
        result=cut.Shape();
    }
    return inspect(result,true);
}
QVector3D qtAxes(const gp_Vec &v) {return {float(v.X()),float(v.Z()),float(v.Y())};}
CadGeometry tessellate(const Shape &shape) {
    CadGeometry result;
    result.sizeMm=shape.size;
    result.originMm=qtAxes(gp_Vec(gp_Pnt(0,0,0),shape.centre));
    result.volumeMm3=shape.volume;
    result.solid=shape.solid;
    BRepMesh_IncrementalMesh mesh(shape.value,.045,false,.20,false);
    if (!mesh.IsDone()) throw std::runtime_error("The CAD body could not be meshed for display.");
    for (TopExp_Explorer i(shape.value,TopAbs_FACE);i.More();i.Next()) {
        const auto face=TopoDS::Face(i.Current());
        TopLoc_Location pose;
        const auto triangles=BRep_Tool::Triangulation(face,pose);
        if (triangles.IsNull()) continue;
        if (result.mesh.size()+3LL*triangles->NbTriangles()>600000)
            throw std::runtime_error("This shape exceeds the display mesh limit.");
        if (!triangles->HasNormals()) Poly::ComputeNormals(triangles);
        const auto transform=pose.Transformation();
        const bool back=face.Orientation()==TopAbs_REVERSED;
        for (int k=1;k<=triangles->NbTriangles();++k) {
            int a,b,c;
            triangles->Triangle(k).Get(a,b,c);
            if (!back) std::swap(b,c); // The renderer swaps the CAD vertical and depth axes.
            for (int idx : {a,b,c}) {
                const auto p=triangles->Node(idx).Transformed(transform);
                const auto normal=qtAxes(gp_Vec(triangles->Normal(idx)).Transformed(transform)).normalized()*(back?-1.f:1.f);
                const auto position=qtAxes(gp_Vec(shape.centre,p))*.001f;
                result.mesh.append({position.x(),position.y(),position.z(),normal.x(),normal.y(),normal.z(),1,1,1,6});
            }
        }
    }
    if (result.mesh.isEmpty()) throw std::runtime_error("The shape has no displayable faces.");
    return result;
}
QPainterPath projectMesh(const QVector<Vertex> &mesh) {
    // Use the same surface tessellation as Solid. Union the projected faces:
    // back faces still contribute coverage, while an unobstructed bore stays open.
    // Round shared vertices to a micron to weld coincident face boundaries.
    auto projected=[](const Vertex &v) {
        constexpr double scale=1'000'000;
        return QPointF(qRound64(v.x*scale)/scale,qRound64(v.z*scale)/scale);
    };
    constexpr qsizetype facesPerBatch=192;
    QVector<QPainterPath> paths;
    QPainterPath batch;
    batch.setFillRule(Qt::WindingFill);
    for (qsizetype i=0;i+2<mesh.size();i+=3) {
        const auto a=projected(mesh[i]);
        auto b=projected(mesh[i+1]),c=projected(mesh[i+2]);
        const auto signedArea=(b.x()-a.x())*(c.y()-a.y())-(b.y()-a.y())*(c.x()-a.x());
        if (std::abs(signedArea)>1e-14) {
            if (signedArea<0) std::swap(b,c);
            batch.moveTo(a);
            batch.lineTo(b);
            batch.lineTo(c);
            batch.closeSubpath();
        }
        if (((i/3)+1)%facesPerBatch==0 && !batch.isEmpty()) {
            paths.append(batch.simplified());
            batch=QPainterPath();
            batch.setFillRule(Qt::WindingFill);
        }
    }
    if (!batch.isEmpty()) paths.append(batch.simplified());
    while (paths.size()>1) {
        QVector<QPainterPath> merged;
        merged.reserve((paths.size()+1)/2);
        for (qsizetype i=0;i<paths.size();i+=2)
            merged.append(i+1<paths.size()?paths[i].united(paths[i+1]):paths[i]);
        paths=std::move(merged);
    }
    return paths.isEmpty()?QPainterPath{}:paths.first();
}
QString failure(const Standard_Failure &error) {
    const auto message=QString::fromUtf8(error.GetMessageString());
    return message.isEmpty()?"Open CASCADE rejected the geometry.":message;
}
}

bool isCad(const QJsonObject &item) {return item.value("kind")=="cad";}
QPolygonF profileMm(const QJsonObject &cad) {
    QPolygonF result;
    const double w=cad.value("width").toDouble(),d=cad.value("depth").toDouble();
    for (const auto &entry : cad.value("profile").toArray()) {
        const auto pair=entry.toArray();
        if (pair.size()==2) result.append({pair[0].toDouble()*w,pair[1].toDouble()*d});
    }
    return result;
}
QPointF holeCentre(const QJsonObject &cad,const QJsonObject &hole) {
    if (hole.value("centered").toBool())
        return {cad.value("width").toDouble()*.5,cad.value("depth").toDouble()*.5};
    return {hole.value("x").toDouble(),hole.value("z").toDouble()};
}
QPointF cadToWorld(const QJsonObject &item,QPointF localMm) {
    const QPointF half(item.value("w").toDouble()*500,item.value("d").toDouble()*500);
    const QPointF centre(item.value("x").toDouble(),item.value("z").toDouble());
    return centre+rotate((localMm-half)*.001,-item.value("angle").toDouble());
}
QPainterPath cadPlanFootprint(const QJsonObject &item) {
    const auto cad=item.value("cad").toObject();
    if (cad.value("step").isString()) {
        const auto geometry=evaluateCad(cad);
        if (!geometry) return {};
        QTransform placement;
        placement.translate(item.value("x").toDouble(),item.value("z").toDouble());
        placement.rotate(-item.value("angle").toDouble());
        return placement.map(geometry->planProjection);
    }
    QPainterPath footprint;
    const auto profile=profileMm(cad);
    if (profile.size()<3) return footprint;
    footprint.setFillRule(Qt::OddEvenFill);
    QPolygonF world;
    for (const auto &p : profile) world.append(cadToWorld(item,p));
    footprint.addPolygon(world);
    footprint.closeSubpath();
    for (const auto &entry : cad.value("holes").toArray()) {
        const auto hole=entry.toObject();
        if (hole.value("suppressed").toBool()) continue;
        const auto radius=hole.value("diameter").toDouble()*.0005;
        footprint.addEllipse(cadToWorld(item,holeCentre(cad,hole)),radius,radius);
    }
    return footprint;
}
QJsonObject profileFromWorld(const QPolygonF &points) {
    const auto bounds=points.boundingRect();
    if (bounds.width()<.0005 || bounds.height()<.0005) return {};
    QJsonArray profile;
    for (const auto &p : points) {
        const auto local=p-bounds.topLeft();
        profile.append(QJsonArray{std::clamp(local.x()/bounds.width(),0.0,1.0),std::clamp(local.y()/bounds.height(),0.0,1.0)});
    }
    return {{"profile",profile},{"width",bounds.width()*1000},{"depth",bounds.height()*1000},{"height",0},{"holes",QJsonArray{}}};
}
std::shared_ptr<const CadGeometry> evaluateCad(const QJsonObject &cad,QString *error) {
    // The UI thread owns this small cache. A changed transform does not rebuild its B-rep.
    static QHash<QByteArray,std::shared_ptr<const CadGeometry>> cache;
    const auto key=QCryptographicHash::hash(QJsonDocument(cad).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256);
    if (const auto i=cache.constFind(key);i!=cache.constEnd()) return i.value();
    try {
        auto geometry=std::make_shared<CadGeometry>(tessellate(build(cad)));
        if (cad.value("step").isString()) geometry->planProjection=projectMesh(geometry->mesh);
        if (cache.size()>=8) cache.erase(cache.begin());
        cache.insert(key,geometry);
        return geometry;
    } catch (const Standard_Failure &e) { if (error) *error=failure(e); }
      catch (const std::exception &e) { if (error) *error=QString::fromUtf8(e.what()); }
    return {};
}
bool exportCadStep(const QJsonObject &item,const QString &path,QString *error) {
    try {
        const auto shape=build(item.value("cad").toObject());
        if (!shape.solid) throw std::runtime_error("Extrude the sketch before exporting a solid.");
        // Keep the sketch's STEP origin for a part at its default placement.
        const double angle=item.value("angle").toDouble();
        const auto localCentre=shape.centre;
        gp_Trsf placement;
        placement.SetRotation(gp_Ax1(localCentre,gp_Dir(0,0,1)),qDegreesToRadians(-angle));
        placement.SetTranslationPart(placement.TranslationPart()+gp_Vec(
            item.value("x").toDouble()*1000-localCentre.X(),
            item.value("z").toDouble()*1000-localCentre.Y(),
            item.value("y").toDouble()*1000-localCentre.Z()).XYZ());
        const auto positioned=BRepBuilderAPI_Transform(shape.value,placement,true).Shape();
        QTemporaryFile intermediate;
        if (!intermediate.open()) throw std::runtime_error("Unable to create a temporary STEP export.");
        intermediate.close();
        STEPControl_Writer writer;
        if (writer.Transfer(positioned,STEPControl_AsIs)!=IFSelect_RetDone ||
            writer.Write(qPrintable(intermediate.fileName()))!=IFSelect_RetDone || !intermediate.open())
            throw std::runtime_error("Open CASCADE could not export this solid.");
        QSaveFile output(path);
        const auto bytes=intermediate.readAll();
        if (!output.open(QIODevice::WriteOnly) || output.write(bytes)!=bytes.size() || !output.commit())
            throw std::runtime_error(output.errorString().toStdString());
        return true;
    } catch (const Standard_Failure &e) { if (error) *error=failure(e); }
      catch (const std::exception &e) { if (error) *error=QString::fromUtf8(e.what()); }
    return false;
}
}

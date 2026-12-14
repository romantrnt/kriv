#include "wall_roll.hpp"
#include "shortcut_text.hpp"
#include "editor_colors.hpp"
#include "editor_shapes.hpp"
#include "editor_strip.hpp"
#include "radial_hold.hpp"
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QCloseEvent>
#include "ui_icons.hpp"
#include <QToolButton>
#include "user_settings.hpp"
#include "viewport.hpp"
#include <QOpenGLContext>
#include <QPointer>
#include "view_navigation.hpp"
#include <QMenu>
#include <QLocale>
#include <QResizeEvent>
#include "object_graph.hpp"
#include "cycles_scene.hpp"
#include "floor_material.hpp"
#include "cad.hpp"
#include "wall_layers.hpp"
#include "drafting.hpp"
#include "plan.hpp"
#include "light_graph.hpp"
#include "viewport_lights.hpp"
#include "fixture_diffuser.hpp"
#include "KoTriangleColorSelector.h"
#include "kis_popup_palette.h"
#include "radial_motion.hpp"
#include <QAction>
#include <QHelpEvent>
#include <QOpenGLPaintDevice>
#include <QToolTip>
#include <QAbstractButton>
#include <QApplication>
#include <QCursor>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QBuffer>
#include <QCryptographicHash>
#include <QFormLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <QScopedValueRollback>
#include <QTimer>
#include <QDragEnterEvent>
#include <QFile>
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QQuaternion>
#include <QSet>
#include <QVector4D>
#include <array>
#include <QWheelEvent>
#include <QtEndian>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <utility>
#include <limits>

namespace kriv {
using namespace drafting;
namespace {
constexpr int ShadowSide=1536;

QVector3D srgb(QColor color) {
    auto toLinear=[](float value) {
        return value<=.04045f ? value/12.92f : std::pow((value+.055f)/1.055f,2.4f);
    };
    return {toLinear(color.redF()),toLinear(color.greenF()),toLinear(color.blueF())};
}
QVector3D position(QPointF p,float y=0) { return {float(p.x()),y,float(p.y())}; }
Vertex vertex(QVector3D p,QVector3D n,QVector3D color,float kind) {
    return {p.x(),p.y(),p.z(),n.x(),n.y(),n.z(),color.x(),color.y(),color.z(),kind};
}
void triangle(QVector<Vertex> &mesh,QVector3D a,QVector3D b,QVector3D c,QVector3D n,QVector3D color,float kind) {
    mesh << vertex(a,n,color,kind) << vertex(b,n,color,kind) << vertex(c,n,color,kind);
}
void quad(QVector<Vertex> &mesh,QVector3D a,QVector3D b,QVector3D c,QVector3D d,QVector3D color,float kind) {
    const auto normal=QVector3D::crossProduct(b-a,c-a).normalized();
    triangle(mesh,a,b,c,normal,color,kind);
    triangle(mesh,a,c,d,normal,color,kind);
}
void box(QVector<Vertex> &mesh,QVector3D center,QVector3D extent,QColor tint,float kind=0,float angle=0,
         QVector<int> *caps=nullptr) {
    if (extent.x()<=.001f || extent.y()<=.001f || extent.z()<=.001f) return;
    const auto half=extent*.5f;
    const auto rotation=QQuaternion::fromAxisAndAngle({0,1,0},angle);
    QVector3D p[8];
    for (int i=0;i<8;++i) {
        const QVector3D corner((i&1)?half.x():-half.x(),(i&2)?half.y():-half.y(),(i&4)?half.z():-half.z());
        p[i]=center+rotation.rotatedVector(corner);
    }
    const auto color=srgb(tint);
    quad(mesh,p[0],p[2],p[3],p[1],color,kind);
    quad(mesh,p[4],p[5],p[7],p[6],color,kind);
    quad(mesh,p[0],p[1],p[5],p[4],color,kind);
    if (caps) caps->append(int(mesh.size()));
    quad(mesh,p[2],p[6],p[7],p[3],color,kind);
    quad(mesh,p[0],p[4],p[6],p[2],color,kind);
    quad(mesh,p[1],p[3],p[7],p[5],color,kind);
}
bool inTriangle(QPointF point,QPointF a,QPointF b,QPointF c) {
    constexpr auto epsilon=1.0e-8;
    return cross(b-a,point-a)>=-epsilon && cross(c-b,point-b)>=-epsilon && cross(a-c,point-c)>=-epsilon;
}
void floorMesh(QVector<Vertex> &mesh,QPolygonF polygon,QColor color) {
    double winding=0.0;
    for (qsizetype i=0;i<polygon.size();++i) winding+=cross(polygon[i],polygon[(i+1)%polygon.size()]);
    if (winding<0) std::reverse(polygon.begin(),polygon.end());
    while (polygon.size()>=3) {
        bool added=false;
        for (qsizetype i=0;i<polygon.size();++i) {
            const auto prev=(i+polygon.size()-1)%polygon.size(), next=(i+1)%polygon.size();
            const auto a=polygon[prev], b=polygon[i], c=polygon[next];
            if (cross(b-a,c-b)<=1.0e-8) continue;
            bool inside=false;
            for (qsizetype j=0;j<polygon.size();++j) {
                if (j!=prev && j!=i && j!=next && inTriangle(polygon[j],a,b,c)) { inside=true; break; }
            }
            if (inside) continue;
            for (const auto point : {a,c,b}) {
                auto v=vertex(position(point),{0,1,0},srgb(color),1);
                v.u=v.x/floorTileMetres;
                v.v=v.z/floorTileMetres;
                v.appearance=0;
                mesh.append(v);
            }
            polygon.removeAt(i);
            added=true;
            break;
        }
        if (!added) break;
    }
}
template<class Triangle>
void tessellateFootprint(const QPainterPath &path,Triangle emitTriangle) {
    constexpr double epsilon=1e-8;
    QVector<QLineF> edges;
    QVector<double> scanlines;
    for (const auto &contour : path.toSubpathPolygons()) {
        for (qsizetype i=0;i<contour.size();++i) {
            const QLineF edge(contour[i],contour[(i+1)%contour.size()]);
            if (edge.length()<=epsilon) continue;
            edges.append(edge);
            scanlines.append(edge.y1());
        }
    }
    std::sort(scanlines.begin(),scanlines.end());
    const auto end=std::unique(scanlines.begin(),scanlines.end(),[](double a,double b){return std::abs(a-b)<=epsilon;});
    scanlines.erase(end,scanlines.end());
    auto xAt=[](QLineF edge,double z) {return edge.x1()+(z-edge.y1())*edge.dx()/edge.dy();};
    // Odd-even pairing tiles the filled intervals, including holes.
    QVector<QLineF> crossed;
    for (int row=1;row<scanlines.size();++row) {
        const double low=scanlines[row-1],high=scanlines[row],mid=(low+high)*.5;
        crossed.clear();
        for (const auto &edge : edges)
            if (mid>std::min(edge.y1(),edge.y2()) && mid<std::max(edge.y1(),edge.y2())) crossed.append(edge);
        std::sort(crossed.begin(),crossed.end(),[&](QLineF a,QLineF b){return xAt(a,mid)<xAt(b,mid);});
        for (int i=1;i<crossed.size();i+=2) {
            const auto left=crossed[i-1],right=crossed[i];
            const QPointF a(xAt(left,low),low),b(xAt(left,high),high);
            const QPointF c(xAt(right,high),high),d(xAt(right,low),low);
            for (const auto &face : {std::array{a,b,c},std::array{a,c,d}})
                if (std::abs(cross(face[1]-face[0],face[2]-face[0]))>epsilon)
                    emitTriangle(face[0],face[1],face[2]);
        }
    }
}
void floorRimMesh(QVector<Vertex> &mesh,const QPolygonF &outline,double thickness,QColor tint) {
    QPainterPath rim;
    rim.setFillRule(Qt::WindingFill);
    const auto half=thickness*.5;
    for (int i=0;i<outline.size();++i) {
        const auto a=outline[i],b=outline[(i+1)%outline.size()];
        const auto direction=unit(b-a)*half,side=perpendicular(direction);
        rim.addPolygon(QPolygonF{a-direction-side,b+direction-side,b+direction+side,a-direction+side});
        rim.closeSubpath();
    }
    // Keep the footprint of the original edge boxes while removing their overlapping faces.
    rim=rim.simplified();
    constexpr float top=-.0005f,bottom=-.1755f;
    constexpr double epsilon=1e-8;
    const auto colour=srgb(tint);
    for (const auto &contour : rim.toSubpathPolygons()) {
        for (int i=0;i<contour.size();++i) {
            const auto a=contour[i],b=contour[(i+1)%contour.size()];
            const QLineF edge(a,b);
            if (edge.length()<=epsilon) continue;
            const auto outward=perpendicular(unit(b-a));
            const bool inside=rim.contains(edge.center()+outward*1e-5);
            const auto first=inside?b:a,second=inside?a:b;
            quad(mesh,position(first,bottom),position(second,bottom),
                 position(second,top),position(first,top),colour,0);
        }
    }
    tessellateFootprint(rim,[&](QPointF a,QPointF b,QPointF c) {
        triangle(mesh,position(a,top),position(b,top),position(c,top),{0,1,0},colour,0);
        triangle(mesh,position(a,bottom),position(c,bottom),position(b,bottom),{0,-1,0},colour,0);
    });
}
void wallPieceMesh(QVector<Vertex> &mesh,const walllayers::Piece &piece,int appearance) {
    const auto colour=QVector3D(1,1,1);const auto first=mesh.size();
    for(const auto &polygon:piece.footprint.toSubpathPolygons())for(int i=0;i<polygon.size();++i) {
        const auto a=polygon[i],b=polygon[(i+1)%polygon.size()];const QLineF edge(a,b);
        if(edge.length()<1e-8)continue;
        const auto across=perpendicular(unit(b-a));
        const bool inside=piece.footprint.contains(edge.center()+across*1e-5);
        const auto start=inside?b:a,end=inside?a:b;
        quad(mesh,position(start,piece.bottom),position(end,piece.bottom),position(end,piece.top),position(start,piece.top),colour,0);
    }
    tessellateFootprint(piece.footprint,[&](QPointF a,QPointF b,QPointF c){
        triangle(mesh,position(a,piece.top),position(b,piece.top),position(c,piece.top),{0,1,0},colour,0);
        triangle(mesh,position(a,piece.bottom),position(c,piece.bottom),position(b,piece.bottom),{0,-1,0},colour,0);
    });
    for(int i=int(first);i<mesh.size();++i)mesh[i].appearance=appearance;
}
// Keep the existing paint-face identity on the actual exposed assembly face.
// Layer interfaces and opening reveals retain their own physical material.
void mapLayerPaint(QVector<Vertex> &mesh,Batch &batch,int wall,const QJsonObject &room,const std::array<int,2> &paint) {
    const auto axis=wallAxis(room,wall);const auto d=unit(axis.p2()-axis.p1()),across=perpendicular(d);
    const int insideSign=QPointF::dotProduct(across,inwardNormal(room,wall))>0?1:-1;
    batch.paintWall=wall;
    for(int i=batch.first;i<batch.first+batch.count;i+=3) {
        const auto &first=mesh[i];const double facing=first.nx*across.x()+first.nz*across.y();
        if(std::abs(facing)<.999)continue;
        const int side=facing>0?1:-1;
        const double depth=room.value("thickness").toDouble()*.5+walllayers::total(room,wall,side==insideSign);
        if(std::abs(QPointF::dotProduct(QPointF(first.x,first.z)-axis.p1(),across)-side*depth)>2e-5)continue;
        batch.paintSides.insert(i,side);const int appearance=paint[side==1?0:1];if(appearance<0)continue;
        for(int j=i;j<i+3;++j) {
            auto &v=mesh[j];const auto offset=QPointF(v.x,v.z)-axis.p1();
            v.u=float(QPointF::dotProduct(offset,d)/axis.length());v.v=1.f-float(v.y/room.value("height").toDouble());
            v.r=v.g=v.b=1;v.appearance=appearance;
        }
    }
}
struct Opening { double start,end,bottom,top; QJsonObject data; bool window; };
void wallGeometry(QVector<Vertex> &mesh,QVector<Batch> &batches,const QLineF &axis, double thickness,
                  double height,QColor color,QVector<Opening> openings,bool exterior,
                  int wall,const std::array<int,2> &paint,
                  bool body=true,QPointF frameShift={},double frameWidth=0) {
    const auto direction=unit(axis.p2()-axis.p1());
    const auto angle=-qRadiansToDegrees(std::atan2(direction.y(),direction.x()));
    const auto first=mesh.size();
    QVector<int> ceilingCaps;
    QHash<int,int> wallSides;
    const auto across=perpendicular(direction);
    auto panel=[&](double start,double end,double low,double high,QColor tint,double width,float surface=0,
                   bool wallBody=false,QPointF shift={}) {
        if (end-start<.001 || high-low<.001) return;
        const auto middle=axis.p1()+direction*((start+end)*.5)+shift;
        const int firstTriangle=mesh.size();
        box(mesh,position(middle,float((low+high)*.5)),
            {float(end-start),float(high-low),float(width)},tint,surface,float(angle),
            exterior && wallBody && high==height?&ceilingCaps:nullptr);
        if (!wallBody) return;
        for (int i=firstTriangle;i<mesh.size();i+=3) {
            const auto facing=mesh[i].nx*across.x()+mesh[i].nz*across.y();
            if (std::abs(facing)<.999f) continue;
            const int side=facing>0?1:-1;
            wallSides.insert(i,side);
            const auto appearance=paint[side==1?0:1];
            if (appearance<0) continue;
            for (int j=i;j<i+3;++j) {
                auto &v=mesh[j];
                const auto offset=QPointF(v.x,v.z)-axis.p1();
                v.u=float(QPointF::dotProduct(offset,direction)/axis.length());
                v.v=1.f-float(v.y/height);
                v.r=v.g=v.b=1.f;
                v.appearance=appearance;
            }
        }
    };
    if(body) {
    QVector<double> cuts{0.0,axis.length()};
    for (const auto &opening : openings) cuts << opening.start << opening.end;
    std::sort(cuts.begin(),cuts.end());
    for (qsizetype i=1;i<cuts.size();++i) {
        const auto a=cuts[i-1],b=cuts[i],middle=(a+b)*.5;
        QVector<QPair<double,double>> spans{{0.0,height}};
        for (const auto &opening : openings) {
            if (middle<=opening.start || middle>=opening.end) continue;
            QVector<QPair<double,double>> remaining;
            for (const auto &span : spans) {
                if (opening.top<=span.first || opening.bottom>=span.second) { remaining<<span; continue; }
                if (opening.bottom>span.first) remaining<<qMakePair(span.first,opening.bottom);
                if (opening.top<span.second) remaining<<qMakePair(opening.top,span.second);
            }
            spans=std::move(remaining);
        }
        for (const auto &span : spans) {
            // The trim covers the full wall cross-section below 65 mm. Sharing
            // this span avoids coplanar layers on the end faces of cutaway walls.
            constexpr double trimHeight=.065;
            if (span.first<.001) {
                panel(a,b,0.0,trimHeight,QColor("#b6a38b"),thickness+.015);
                panel(a,b,trimHeight,span.second,color,thickness,0,true);
            } else {
                panel(a,b,span.first,span.second,color,thickness,0,true);
            }
        }
    }
    }
    const auto openingPanel=[&](double start,double end,double low,double high,QColor tint,double width,float surface=0) {
        panel(start,end,low,high,tint,width,surface,false,frameShift);
    };
    if(frameWidth>0)thickness=frameWidth;
    for (const auto &o : openings) {
        const QColor frame(o.data.value("frameColor").toString(o.window?"#a48b69":"#a28865"));
        openingPanel(o.start-.025,o.start+.025,o.bottom,o.top,frame,thickness+.045);
        openingPanel(o.end-.025,o.end+.025,o.bottom,o.top,frame,thickness+.045);
        openingPanel(o.start,o.end,o.top-.035,o.top+.025,frame,thickness+.055);
        if (o.window) {
            openingPanel(o.start,o.end,o.bottom-.035,o.bottom+.02,frame,thickness+.08);
            const auto mid=(o.start+o.end)*.5;
            openingPanel(mid-.016,mid+.016,o.bottom,o.top,frame,thickness+.03);
            if (o.data.value("crossbar").toBool(true)) {
                const auto across=o.bottom+(o.top-o.bottom)*.62;
                openingPanel(o.start,o.end,across-.016,across+.016,frame,thickness+.03);
            }
            openingPanel(o.start+.025,o.end-.025,o.bottom+.025,o.top-.028,QColor("#b9cfdd"),.025,3);
        }
    }
    batches.append({int(first),int(mesh.size()-first),axis,exterior});
    batches.last().ceilingCaps=std::move(ceilingCaps);
    batches.last().paintWall=wall;
    batches.last().paintSides=std::move(wallSides);
}
QHash<int,QVector<Vertex>> disjointWallCaps(const QVector<Vertex> &mesh,const QVector<Batch> &batches,
                                          const QVector<bool> &cutaways) {
    struct Footprint { QPainterPath path; QRectF bounds; };
    QVector<Footprint> covered;
    QHash<int,QVector<Vertex>> replacements;
    // The render helper hides cutaway batches. Give the walls it keeps first claim
    // on shared coverage, then remove overlaps from the cutaway walls as well.
    for (const bool cutaway : {false,true}) {
        for (qsizetype i=0;i<batches.size();++i) {
            if (cutaways[i]!=cutaway) continue;
            for (const auto start : batches[i].ceilingCaps) {
                QPainterPath cap;
                QPolygonF corners;
                for (const int corner : {0,1,2,5}) {
                    const auto &v=mesh[start+corner];
                    corners.append({v.x,v.z});
                }
                cap.addPolygon(corners);
                cap.closeSubpath();
                const auto bounds=cap.boundingRect();
                QPainterPath overlap;
                overlap.setFillRule(Qt::WindingFill);
                for (const auto &prior : covered) {
                    if (bounds.intersects(prior.bounds)) overlap.addPath(prior.path);
                }
                covered.append({cap,bounds});
                if (overlap.isEmpty() || !cap.intersects(overlap)) continue;
                // Cap vertices share one colour and material. Keep these and the
                // original height while replacing only the horizontal triangles.
                auto replacement=replacements.insert(start,{});
                const auto &original=mesh[start];
                tessellateFootprint(cap.subtracted(overlap).simplified(),[&](QPointF a,QPointF b,QPointF c) {
                    for (const auto p : {a,b,c}) {
                        auto v=original;
                        v.x=float(p.x());
                        v.z=float(p.y());
                        replacement.value().append(v);
                    }
                });
            }
        }
    }
    return replacements;
}
QVector<Opening> openingsFor(const QJsonObject &room,int wall) {
    QVector<Opening> result;
    for (const auto &opening : roomOpenings(room,wall)) {
        const auto &o=opening.data;
        const auto middle=o.value("offset").toDouble(), half=o.value("width").toDouble()*.5;
        const auto sill=o.value("sill").toDouble();
        result.append({middle-half,middle+half,sill,sill+o.value("height").toDouble(),o,opening.ref.window});
    }
    return result;
}
QHash<QString,QVector<Vertex>> loadCatalog() {
    QFile file(":/assets/catalog.mesh");
    QHash<QString,QVector<Vertex>> result;
    if (!file.open(QIODevice::ReadOnly)) return result;
    const auto all=file.readAll();
    if (all.size()<8 || all.first(4)!="KRV1") return result;
    qsizetype cursor=8;
    const auto count=qFromLittleEndian<quint32>(all.constData()+4);
    if (count>64) return result;
    for (quint32 i=0;i<count;++i) {
        if (cursor+5>all.size()) return {};
        const auto length=quint8(all[cursor]);
        const auto size=qFromLittleEndian<quint32>(all.constData()+cursor+1);
        cursor+=5;
        // KRV1 stores ten floats per vertex. UVs and material slots are runtime-only.
        constexpr qsizetype recordSize=10*sizeof(float);
        const qsizetype bytes=qsizetype(size)*recordSize;
        if (cursor+length+bytes>all.size()) return {};
        QString kind=QString::fromLatin1(all.constData()+cursor,length);
        cursor+=length;
        QVector<Vertex> mesh;
        mesh.reserve(size);
        for (quint32 j=0;j<size;++j,cursor+=recordSize) {
            float v[10];
            std::memcpy(v,all.constData()+cursor,recordSize);
            mesh.append({v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8],v[9]});
        }
        result.insert(kind,std::move(mesh));
    }
    return result;
}
const QHash<QString,QVector<Vertex>> &readCatalog() {
    // A viewport and the browser share one immutable set of packaged meshes.
    static const auto meshes=loadCatalog();
    return meshes;
}
#include "picture_surface.inc"
QVector<Vertex> normalizedMesh(const GlbRoot &part,int surfaceOffset){
    QVector<Vertex> normalized;
    auto size=part.maximum-part.minimum;
    for (int axis=0;axis<3;++axis) size[axis]=std::max(size[axis],.001f);
    const auto centre=(part.maximum+part.minimum)*.5f;
    normalized.reserve(part.mesh.size());
    for (const auto &v : part.mesh) {
        const auto n=QVector3D(v.nx*size.x(),v.ny*size.y(),v.nz*size.z()).normalized();
        normalized.append({(v.x-centre.x())/size.x(),(v.y-part.minimum.y())/size.y(),
                           (v.z-centre.z())/size.z(),n.x(),n.y(),n.z(),v.r,v.g,v.b,v.material,v.u,v.v,
                           v.appearance<0?-1:surfaceOffset+v.appearance});
    }
    return normalized;
}
#include "fitted_textile.inc"
void furniture(QVector<Vertex> &mesh,const QHash<QString,QVector<Vertex>> &catalog,const QJsonObject &item,
               const QVector<Vertex> *imported=nullptr) {
    const auto kind=item.value("kind").toString();
    const QVector3D anchor(item.value("x").toDouble(),item.value("y").toDouble(),item.value("z").toDouble());
    const QVector3D size(item.value("w").toDouble(),item.value("h").toDouble(),item.value("d").toDouble());
    const auto angle=float(item.value("angle").toDouble());
    const auto rotation=QQuaternion::fromAxisAndAngle({0,1,0},angle);
    const auto color=QColor(item.value("color").toString("#9d8870"));
    if(kind=="mattress" || (item["textile"]=="tablecloth" && item.contains("drape"))){
        fittedTextile(mesh,item,anchor,size,rotation,color);return;
    }
    auto asset=catalog.constFind(kind);
    if (!imported && asset==catalog.cend()) {
        if (kind=="bed") {
            box(mesh,anchor+QVector3D(0,.16f,0),size*QVector3D(1,.42f,1),QColor("#73594c"),5,angle);
            box(mesh,anchor+QVector3D(0,.34f,0),size*QVector3D(.93f,.32f,.95f),color.lighter(130),5,angle);
            box(mesh,anchor+rotation.rotatedVector({0,.38f,-size.z()*.46f}),
                {size.x(),.49f,.11f},color,5,angle);
        } else {
            box(mesh,anchor+QVector3D(0,size.y()*.5f,0),size,color,5,angle);
        }
        return;
    }
    const bool textile=kind=="rug" || flatTextile(item);
    const bool wallMesh=flatTextile(item) && item["behavior"].toObject()["placement"]=="wall";
    const bool hung=item["hung"].toBool();
    const auto overrideColor=kind=="rug" || item.value("override").toBool();
    const auto lampOn=item.value("on").toBool();
    const auto tint=srgb(color);
    for (const auto &v : (imported?*imported:*asset)) {
        const bool upright=textile && hung && !wallMesh;
        const bool rollingDown=textile && !hung && wallMesh;
        const auto local=upright?QVector3D(v.x,.5f-v.z,v.y-.5f):
            rollingDown?QVector3D(v.x,v.z+.5f,.5f-v.y):QVector3D(v.x,v.y,v.z);
        const auto n=upright?QVector3D(v.nx,-v.nz,v.ny):
            rollingDown?QVector3D(v.nx,v.nz,-v.ny):QVector3D(v.nx,v.ny,v.nz);
        const auto p=anchor+rotation.rotatedVector(local*size);
        const auto normal=rotation.rotatedVector({n.x()/size.x(),n.y()/size.y(),n.z()/size.z()}).normalized();
        auto rgb=overrideColor?tint:QVector3D(v.r,v.g,v.b);
        const bool fabric=!imported && (kind=="sofa" || kind=="chair" || kind=="bed") && std::max({rgb.x(),rgb.y(),rgb.z()})>.1f;
        const auto surface=kind=="rug"?4.0f:(lampOn && v.material==2.0f?2.0f:fabric?7.0f:5.0f);
        auto placed=vertex(p,normal,rgb,surface);
        if(kind=="rug" && !imported){placed.u=v.x;placed.v=v.z;}
        if(!imported && (fabric || surface==2.0f)) {
            if(surface==2.0f){placed.u=std::atan2(v.z,v.x)/float(2*std::acos(-1.))+.5f;placed.v=v.y;}
            else if(std::abs(v.ny)>.6f){placed.u=v.x;placed.v=v.z;}
            else if(std::abs(v.nz)>std::abs(v.nx)){placed.u=v.x;placed.v=v.y;}
            else {placed.u=v.z;placed.v=v.y;}
        }
        if (imported && !overrideColor) {
            placed.u=v.u;
            placed.v=v.v;
            placed.appearance=v.appearance;
        }
        mesh.append(placed);
    }
}
// Restrict the satin grain to the stock timber tops. Imported UVs,
// paint overrides, custom materials and the exported mesh are untouched.
QVector4D timberFrame(const QJsonObject &item,bool carried=false) {
    const auto kind=item["kind"].toString();
    if((kind!="desk" && kind!="table" && kind!="side_table" && kind!="cabinet") ||
       item["override"].toBool() || item.contains("materialGraph"))return {};
    if(carried)return {0,0,1,0};
    const auto a=qDegreesToRadians(item["angle"].toDouble());
    return {float(item["x"].toDouble()),float(item["z"].toDouble()),float(std::cos(a)),float(std::sin(a))};
}
constexpr auto meshVert=R"glsl(#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 color;
layout(location=3) in float surface;
layout(location=4) in vec2 texCoord;
uniform mat4 viewProjection;
uniform mat4 lightSpace;
uniform vec3 modelOffset;
uniform mat4 turnModel;
uniform vec2 screenShift;
uniform vec4 timberFrame;
uniform mat4 diffuserFrame;
uniform int diffuserCount;
centroid out vec3 vUnit;
out vec3 vPos;
out vec3 vNormal;
out vec3 vColor;
out vec2 vTexCoord;
out vec4 vLight;
flat out float vSurface;
void main() {
 vPos=(turnModel*vec4(position,1.0)).xyz+modelOffset; vNormal=mat3(turnModel)*normal; vColor=color; vTexCoord=texCoord; vSurface=surface;
 // Start from the resting pose, before turnModel and drag translation.
 if(diffuserCount>0)vUnit=(diffuserFrame*vec4(position,1.)).xyz;
 if(dot(timberFrame.zw,timberFrame.zw)>.5) {
    vec2 p=position.xz-timberFrame.xy;
    vTexCoord=mat2(timberFrame.z,timberFrame.w,-timberFrame.w,timberFrame.z)*p;
 }
 vLight=lightSpace*vec4(vPos,1.0);
 gl_Position=viewProjection*vec4(vPos,1.0);
 gl_Position.xy+=screenShift*gl_Position.w;
}
)glsl";
constexpr auto meshFrag=R"glsl(#version 330 core
in vec3 vPos;
in vec3 vNormal;
in vec3 vColor;
in vec2 vTexCoord;
in vec4 vLight;
flat in float vSurface;
out vec4 result;
uniform sampler2D shadowDepth;
uniform sampler2D baseColorTexture;
uniform bool textured;
uniform vec4 timberFrame;
uniform vec3 materialColor;
uniform float materialRoughness;
uniform float materialMetallic;
uniform vec3 lightDirection;
uniform vec3 cameraPosition;
uniform bool rendered;
uniform bool wireframe;
uniform bool selectionLine;
uniform bool cadStudioLighting;
uniform int lighting;
uniform float environmentKey;
uniform float environmentAmbient;
uniform float shadowRadius;
uniform bool interiorLighting;
uniform bool handling;
uniform int windowCount;
uniform vec4 windowLights[8];
// Inward unit normal in XZ and half extents in metres.
uniform vec4 windowFace[8];
uniform int windowCrossbars;
uniform int blockerCount;
uniform vec3 parallelView;
uniform int edgeCount;
uniform vec4 roomEdges[32];
uniform float halfShell;
uniform float windowExposure;
uniform float photoScale;
uniform float lampGain;
uniform float keyGain;
uniform vec3 keyTint;
uniform vec4 section;
uniform int lamps;
uniform vec4 lampPositions[8];
uniform vec4 lampCones[8]; // xyz world-space outgoing axis, w outer half-angle cosine, -1 for omni
uniform vec3 lampTints[8];
centroid in vec3 vUnit;
uniform int diffuserCount;
uniform vec3 diffuserMin[8],diffuserMax[8],diffuserSource[8],diffuserTint[8];
uniform int contactCount;
uniform vec4 contactFootprint[32];
uniform vec4 contactFrame[32]; // orientation xy, receiver height in metres, softness in metres
uniform int mountContactCount;
uniform int mountReceiver;
uniform vec4 mountOrigin[12]; // receiver xyz, wall stand-off
uniform vec4 mountProfile[12]; // outward normal xz, half-width and half-height
uniform int mountOwners[12];

// Use the plan segments already bound for room contact and the partition
// spans appended after them. Do not mirror an opening across a solid wall.
float openingVisibility(vec2 path) {
 vec2 perp=vec2(-path.y,path.x);
 float visible=1.;
 for(int j=0;j<blockerCount;++j) {
    vec2 edge=roomEdges[j].zw, delta=roomEdges[j].xy-vPos.xz;
    float det=dot(perp,edge);
    if(abs(det)<.00001)continue;
    float along=dot(vec2(-delta.y,delta.x),edge)/det;
    if(along<=.001 || along>=.999)continue;
    float across=-dot(perp,delta)/det;
    // Ease over the reveal instead of popping when an edge crosses the ray.
    float outside=max(-across,across-1.)*length(edge);
    visible=min(visible,smoothstep(-.01,.025,outside));
 }
 return visible;
}

// Integrate the bright opening over a soft rectangular lobe, rather
// than placing a point highlight at its centre. The coordinates stay
// multiplied by the incidence cosine so tangential rays never divide
// by zero. This is an area-light approximation, not a reflected scene.
// A projected, long-tailed lobe has a soft shoulder at either reveal.
// Integrate between the two edges, not a single threshold on the ray.
vec2 footprint(vec2 distanceToCentre,vec2 radius,vec2 blur) {
 vec2 lo=radius-distanceToCentre, hi=radius+distanceToCentre;
 vec2 k=blur*blur;
 return .5*(lo*inversesqrt(lo*lo+k)+hi*inversesqrt(hi*hi+k));
}
float paneLight(int i,vec2 ray,vec2 centre,float incidence,float depth,float roughness) {
 vec2 at=ray*depth-centre*incidence;
 vec2 limits=(windowFace[i].zw-vec2(.025,.028))*incidence;
 // Keep narrow glints stable during camera motion. Grow the footprint
 // with physical distance and squared roughness; filter the sash too.
 vec2 blur=max(fwidth(at)*.5,vec2(max(.001,(.0016+.49*roughness*roughness)*depth)));
 vec2 area=footprint(at,limits,blur);
 vec2 bar=abs(at-vec2(0.,.24*windowFace[i].w*incidence));
 vec2 cut=footprint(bar,vec2(.016*incidence),blur);
 if((windowCrossbars & (1<<i))==0)cut.y=0.;
 area=max(vec2(0.),area-cut);
 return area.x*area.y;
}

// A tangential cut of curved growth rings in metres, not screen-space
// noise. The pore and ring bands fade independently below a pixel.
float veneer(vec2 uv) {
 float g=uv.y+.013*sin(2.3*uv.x+.6*sin(9.*uv.y))+.0024*sin(8.2*uv.x+11.*uv.y);
 float radius=length(vec2(g-.124,.058+.017*sin(1.7*uv.x+2.)));
 float rings=radius*296.+2.3*sin(g*79.+uv.x*3.4)+.75*sin(uv.x*13.+g*43.);
 float pores=rings*2.7+2.4*sin(uv.x*29.+g*47.);
 float mid=sin(rings)*(1.-smoothstep(1.,3.,fwidth(rings)));
 float fine=sin(pores)*(1.-smoothstep(.9,3.,fwidth(pores)));
 float warm=sin(.314*rings+g*21.)*(1.-smoothstep(2.,6.,fwidth(rings)));
 return .081*warm+.082*mid+.038*fine;
}

float sunlight(vec3 normal) {
 vec3 q=vLight.xyz/vLight.w*.5+.5;
 if (q.z>=1.0 || min(q.x,q.y)<=0.0 || max(q.x,q.y)>=1.0) return 1.0;
 float bias=max(.00075,.0030*(1.0-dot(normal,lightDirection)));
 vec2 texel=1.0/vec2(textureSize(shadowDepth,0));
 float value=0.0;
 if(interiorLighting) {
   // Four symmetric taps during a gesture. The resting view uses the full kernel.
   if(handling) {
     for(int i=-1;i<=1;i+=2) for(int j=-1;j<=1;j+=2)
       value+=q.z-bias<=texture(shadowDepth,q.xy+vec2(i,j)*texel*shadowRadius).r?1.0:0.0;
     return value*.25;
   }
   for(int i=-2;i<=2;++i) for(int j=-2;j<=2;++j)
     value+=q.z-bias<=texture(shadowDepth,q.xy+vec2(i,j)*texel*shadowRadius).r?1.0:0.0;
   return value/25.0;
 }
 for(int i=-1;i<=1;++i) for(int j=-1;j<=1;++j)
   value+=q.z-bias<=texture(shadowDepth,q.xy+vec2(i,j)*texel*1.5).r?1.0:0.0;
 return value/9.0;
}
void main() {
 if (dot(vPos,section.xyz)>section.w) discard;
 if (selectionLine) { result=vec4(.99,.60,.28,1); return; }
 if (wireframe) {
   vec3 line=vSurface>=4.0 || vSurface==2.0?vec3(.69,.67,.61):vec3(.56,.65,.68);
   result=vec4(line,1.0);
   return;
 }
 vec3 n=normalize(vNormal);
 vec3 solidWall=vec3(.35,.40,.44);
 vec3 solidFloor=vec3(.20,.23,.27);
 vec3 objectColor=vColor*materialColor;
 vec3 solidFurniture=mix(vec3(.64,.62,.59),objectColor,.20);
 vec3 solid=vSurface==1.0?solidFloor:(vSurface>=4.0 || vSurface==2.0?solidFurniture:solidWall);
 if (vSurface==6.0) solid=mix(vec3(.44,.49,.53),vColor,.28);
 vec3 base=rendered?objectColor:solid;
 if (rendered && textured) base*=texture(baseColorTexture,vTexCoord).rgb;
 float grain=0.;
 if(windowExposure>0. && vSurface==5. && !textured && dot(timberFrame.zw,timberFrame.zw)>.5) {
   grain=veneer(vTexCoord)*smoothstep(.66,.99,n.y);
   base*=1.+grain;
 }
 if (rendered && vSurface==4.0) {
   vec2 phase=(abs(n.y)>.6?vPos.xz:vec2(dot(vPos.xz,vec2(n.z,-n.x)),vPos.y))*vec2(102.0,108.0);
   float wave=sin(phase.x)*sin(phase.y);
   float fade=1.0-smoothstep(.65,1.6,max(fwidth(phase.x),fwidth(phase.y)));
   base*=.89+wave*.021*fade;
 }
 if(windowExposure>0. && vSurface==4. && !textured) {
   // Woven selvage stays in object space, including when hanging on the wall.
   vec2 edge=.5-abs(vTexCoord);
   float d=min(edge.x,edge.y);
   float aa=max(fwidth(d),.001);
   float stripe=1.-smoothstep(.004,.004+aa,abs(d-.027));
   stripe+=1.-smoothstep(.002,.002+aa,abs(d-.043));
   base=mix(base,base*1.55+vec3(.08,.06,.035),min(stripe,1.)*.58);
 }
 float lambert=max(dot(n,lightDirection),0.0);
 float key=rendered?keyGain*environmentKey:.74;
 float ambient=rendered?environmentAmbient:.67;
 vec3 fill=vec3(.68,.79,1.0)*(.14*max(dot(n,vec3(.56,.44,.69)),0.0));
 vec3 warm=rendered?keyTint:vec3(1.0,.97,.93);
 float visibility=sunlight(n);
 vec3 illuminated=base*(1.0-materialMetallic*.82)*(vec3(ambient)+warm*lambert*key*(.16+.84*visibility)+fill);
 if(windowExposure>0.){
   // Cool diffuse sky, amber floor bounce, grazing sheen on fabric.
   vec3 eye=normalize(cameraPosition-vPos);
   float wrap=clamp(n.y*.5+.5,0.,1.);
   vec3 bounce=mix(vec3(1.16,.80,.55),vec3(.73,.85,1.07),wrap);
   if(lighting==1)bounce=mix(vec3(.98,.91,.84),vec3(.91,.96,1.04),wrap)*1.19;
   if(lighting==2)bounce=mix(vec3(.55,.31,.32),vec3(.28,.47,.93),wrap)*.68;
   float fresnel=pow(1.-clamp(dot(n,eye),0.,1.),3.);
   illuminated=base*(1.-materialMetallic*.82)*(bounce*ambient*.79+
       warm*lambert*key*(.065+.52*visibility)+fill*.52);
   // Broad reflection on polished surfaces. Matte finishes spread the
   // window and lamp reflection rather than reflecting a pinprick.
   float gloss=1.-materialRoughness;
   vec3 reflected=reflect(-eye,n);
   float overhead=smoothstep(.18,.92,reflected.y);
   illuminated+=mix(vec3(.04),base,materialMetallic)*ambient*overhead*gloss*
      (lighting==1?1.65:lighting==2?.36:1.10);
   if(vSurface==7.) {
     illuminated+=mix(base,vec3(1.),.21)*fresnel*(ambient*.43+visibility*lambert*key*.21);
     illuminated*=.95+.05*wrap;
   }
 }
 vec3 halfway=normalize(lightDirection+normalize(cameraPosition-vPos));
 vec3 f0=mix(vec3(.045),base,materialMetallic);
 illuminated+=warm*f0*pow(max(dot(n,halfway),0.0),mix(120.0,8.0,materialRoughness))*key*(1.0+materialMetallic*3.0);
 illuminated+=base*materialMetallic*vec3(.14,.17,.21);
 if (rendered) {
   for(int i=0;i<lamps;++i) {
     vec3 difference=lampPositions[i].xyz-vPos;
     float distance2=dot(difference,difference);
     vec3 toLight=difference*inversesqrt(max(distance2,1e-9));
     float amount=max(dot(n,toLight),0.0)*lampPositions[i].w;
     float edge=lampCones[i].w;
     if(edge>0.0){
       // Same falloff convention as the pinned Cycles spot light (Apache-2.0).
       amount*=smoothstep(edge,edge+(1.0-edge)*0.30,dot(-toLight,lampCones[i].xyz));
       if(amount<=0.0)continue;
     }
     vec3 bulb=lampTints[i];
     if(windowExposure>0.) {
       float nearField=1./(1.+distance2*3.);
       float gain=amount*lampGain*(.41+.25*nearField)/(.76+distance2);
       if(lighting==2){bulb*=vec3(1.32,.83,.60);gain*=1.30/(1.+.32*distance2);}
       if(lighting==1)gain*=.65;
       illuminated+=base*bulb*gain;
       vec3 h=normalize(normalize(difference)+normalize(cameraPosition-vPos));
       illuminated+=bulb*f0*gain*pow(max(dot(n,h),0.),mix(85.,13.,materialRoughness));
     }else illuminated+=base*bulb*amount*lampGain/(.80+distance2);
   }
   for(int i=0;i<windowCount;++i){
     vec3 delta=windowLights[i].xyz-vPos;
     float lit=max(dot(n,normalize(delta)),0.0);
     vec2 inward=windowFace[i].xy;
     vec2 along=vec2(-inward.y,inward.x);
     float depth=-dot(delta.xz,inward)+.12;
     float roomSide=smoothstep(-.025,.18,depth);
     vec3 sky=vec3(.68,.85,1.14);
     if(lighting==2)sky=vec3(.24,.50,1.50);
     float areaPower=windowLights[i].w*lit*roomSide/(1.65+dot(delta,delta));
     illuminated+=base*sky*areaPower*(lighting==1?.68:.90);
     vec3 incident=normalize(vPos-cameraPosition);
     // Keep the diffuse-only finish on the original, inexpensive broad
     // lobe. Fade the structured return out before reaching matte.
     float structured=(windowExposure>0. && blockerCount>=0 && (vSurface==1. || vSurface==5.))
         ? 1.-smoothstep(.43,.74,materialRoughness) : 0.;
     if(structured>0.) {
        vec3 gaze=dot(parallelView,parallelView)>.5?parallelView:incident;
        vec3 reflection=reflect(gaze,n);
        float incidence=max(0.,-dot(inward,reflection.xz));
        vec2 ray=vec2(dot(reflection.xz,along),reflection.y);
        vec2 centre=vec2(dot(delta.xz,along),delta.y);
        float polish=clamp(materialRoughness-.16*grain,.04,1.);
        float aperture=paneLight(i,ray,centre,incidence,depth,polish);
        float intensity=windowLights[i].w/max(.01,min(8.,4.*windowFace[i].z*windowFace[i].w));
        float gloss=1.-polish;
        float grazing=pow(1.-clamp(dot(-gaze,n),0.,1.),5.);
        vec3 reflectance=mix(f0,vec3(1.),gloss*grazing);
        if(aperture>.0005 && incidence>0. && roomSide>0.) {
           float u=clamp(ray.x*depth/max(.001,incidence)-centre.x,-windowFace[i].z,windowFace[i].z);
           vec2 path=delta.xz-.12*inward+along*u;
           vec3 pane=lighting==2?sky:mix(vec3(.98,.88,.71),vec3(.41,.66,.96),
               clamp(reflection.y*.76+.72,0.,1.));
           // The window rig is calibrated to diffuse fill. Convert to a
           // restrained sky return instead of reusing the full fill gain
           // on a polished finish. Let broad highlights show the substrate.
           float luminance=dot(pane,vec3(.2126,.7152,.0722));
           pane=mix(vec3(luminance),pane,lighting==2?.85:.34);
           float coat=.31831*structured*gloss*(1.+.54*grain)/(1.+2.*polish*polish);
           illuminated+=pane*reflectance*aperture*intensity*coat*roomSide*openingVisibility(path)*
               smoothstep(0.,.12,incidence)*smoothstep(0.,.15,lit);
        }
     }
     if(structured<1.) {
        vec3 reflection=reflect(incident,n);
        float highlight=max(dot(reflection,normalize(delta)),0.);
        illuminated+=(1.-structured)*f0*sky*areaPower*(1.-materialRoughness*.92)*
            pow(highlight,mix(55.,3.,materialRoughness));
     }
     // Project the opening along the actual sun. The depth map still tests
     // the sash, furniture and any intervening partitions.
     float facing=-dot(inward,lightDirection.xz);
     if(facing>.02 && depth>.0 && lighting==0) {
        float t=depth/facing;
        vec3 hit=t*lightDirection-delta;
        vec2 border=abs(vec2(dot(hit.xz,along),hit.y))-windowFace[i].zw;
        float penumbra=clamp(.009+.006*shadowRadius*t,.016,.28);
        float aperture=1.-smoothstep(-penumbra,penumbra,max(border.x,border.y));
        float beam=aperture*lambert*visibility*key*min(1.6,windowLights[i].w*.42);
        illuminated+=base*warm*vec3(1.48,1.14,.84)*beam;
     }
   }
   // Match the exact material run and the authored region. An opaque
   // housing can share a material with the shade without glowing itself.
   for(int i=0;i<diffuserCount;++i) {
       vec3 lo=vUnit-diffuserMin[i],hi=diffuserMax[i]-vUnit;
       if(all(greaterThanEqual(min(lo,hi),vec3(-.0001)))) {
           float detail=.76+.24*dot(base,vec3(.2126,.7152,.0722));
           // A longer optical path at grazing angles attenuates the tint.
           // Vary it across the diffuser instead of clipping it to a flat disc.
           vec3 ray=vUnit-diffuserSource[i];
           float falloff=.40/(.18+dot(ray,ray));
           float facing=abs(dot(n,normalize(cameraPosition-vPos)));
           float transmission=.10+1.20*facing*facing;
           illuminated+=diffuserTint[i]*detail*falloff*transmission*sqrt(lampGain);
       }
   }
   if(vSurface==2.0) illuminated+=base*.72*lampGain;
   if(vSurface==3.0) illuminated=lighting==2?vec3(.085,.13,.23):mix(base,vec3(.81,.89,.96),.72);
 }
 if (vSurface==6.0 && cadStudioLighting) {
   // A broad overhead source and a lower lateral fill reveal the two
   // sides of a bore. Room materials and scene lighting keep their rig.
   vec3 overhead=normalize(vec3(-.33,.83,-.46));
   vec3 lateral=normalize(vec3(.79,.24,.56));
   float wash=max(dot(n,overhead),0.0);
   float side=max(dot(n,lateral),0.0);
   illuminated=base*(.19+.67*wash*(.20+.80*sunlight(n))+.40*side);
 }
 if(windowExposure>0.) {
    if(vSurface==3. && lighting!=2) {
        float height=clamp(normalize(vPos-cameraPosition).y*.76+.72,0.,1.);
        illuminated=mix(vec3(.98,.88,.71),vec3(.41,.66,.96),height);
    }
    if((vSurface==1. && vPos.y<.04) || (vSurface==0. && abs(n.y)<.1)){
       float nearest=4.;
       for(int i=0;i<edgeCount;++i){
          vec2 d=vPos.xz-roomEdges[i].xy;
          vec2 ab=roomEdges[i].zw;
          float q=clamp(dot(d,ab)/max(dot(ab,ab),.00001),0.,1.);
          vec2 diff=d-q*ab;
          if(vSurface==0. && abs(dot(normalize(ab),n.xz))<.18)continue;
          nearest=min(nearest,dot(diff,diff));
       }
       float gap=max(0.,sqrt(nearest)-halfShell);
       if(vSurface==0.)gap=min(gap,max(0.,vPos.y));
       illuminated*=1.-.30*exp(-gap*8.)-.21*exp(-gap*45.);
    }
    // Ambient contact at actual floor/deck height. The preview follows the
    // same placed/moving support group as local lights, not the saved pose.
    // This is a bounded geometric approximation, not ray-traced AO.
    if(n.y>.90 && vSurface!=0.0 && vSurface!=3.0 && vSurface!=6.0) {
       float occlusion=0.;
       for(int i=0;i<contactCount;++i){
          vec4 frame=contactFrame[i];
          float gap=abs(vPos.y-frame.z);
          if(gap>.045)continue;
          vec2 d=vPos.xz-contactFootprint[i].xy;
          vec2 a=frame.xy;
          vec2 q=abs(vec2(dot(d,a),dot(d,vec2(-a.y,a.x))))-contactFootprint[i].zw;
          if(max(q.x,q.y)>=frame.w)continue;
          float sd=length(max(q,vec2(0.)))+min(max(q.x,q.y),0.);
          float receiver=1.-smoothstep(.012,.045,gap);
          float shade=.20*(1.-smoothstep(-.45*frame.w,frame.w,sd))
                     +.15*(1.-smoothstep(-.04,min(.035,frame.w*.52),sd));
          occlusion=max(occlusion,shade*receiver);
       }
       illuminated*=1.-occlusion;
    }
    if(mountReceiver!=0 && abs(n.y)<.12 && vSurface!=3.0) {
       float mountOcclusion=0.;
       for(int i=0;i<mountContactCount;++i){
          if(mountReceiver!=mountOwners[i])continue;
          vec4 profile=mountProfile[i],origin=mountOrigin[i];
          vec2 axis=profile.xy;
          vec3 delta=vPos-origin.xyz;
          if(dot(n.xz,axis)<.996 || abs(dot(delta.xz,axis))>.005)continue;
          vec2 q=abs(vec2(dot(delta.xz,vec2(axis.y,-axis.x)),delta.y))-profile.zw;
          const float blur=.045;
          if(max(q.x,q.y)>blur)continue;
          float sd=length(max(q,vec2(0.)))+min(max(q.x,q.y),0.);
          float gapFade=1.-smoothstep(.004,.035,origin.w);
          mountOcclusion=max(mountOcclusion,.27*gapFade*(1.-smoothstep(-.008,blur,sd)));
       }
       illuminated*=1.-mountOcclusion;
    }
    illuminated*=windowExposure*photoScale;
    // Compress luminance before individual channels to preserve lamp colour.
    float peak=max(illuminated.r,max(illuminated.g,illuminated.b));
    float extra=max(0.,peak-.53);
    if(peak>.53)illuminated*=((.53+.47*extra/(.47+extra))/peak);
    float y=dot(illuminated,vec3(.2126,.7152,.0722));
    illuminated=mix(vec3(y),illuminated,1.045);
 }
 if(windowExposure<=0.)illuminated*=photoScale;
 result=vec4(pow(clamp(illuminated,0.0,1.0),vec3(1.0/2.2)),1.0);
}
)glsl";
constexpr auto depthVert=R"glsl(#version 330 core
layout(location=0) in vec3 position;
layout(location=3) in float surface;
uniform mat4 lightSpace;
uniform vec3 modelOffset;
uniform mat4 turnModel;
flat out float vSurface;
out vec3 worldPosition;
void main(){worldPosition=(turnModel*vec4(position,1.0)).xyz+modelOffset;vSurface=surface;gl_Position=lightSpace*vec4(worldPosition,1.0);}
)glsl";
constexpr auto depthFrag=R"glsl(#version 330 core
flat in float vSurface;
in vec3 worldPosition;
uniform vec4 section;
void main(){if(vSurface==3.0 || dot(worldPosition,section.xyz)>section.w)discard;}
)glsl";
}

// The library shows the object that will actually land in the room. Use
// the same normalized geometry, scale, authored colours and view direction
// as the live preview. A tiny orthographic depth buffer avoids creating 16
// OpenGL widgets and doesn't touch the working document, camera or undo stack.
QVector<Vertex> Viewport::builtinGeometry(const QString &kind) {
    const auto &entries=catalog();
    const auto item=std::find_if(entries.cbegin(),entries.cend(),[&](const CatalogItem &a){return kind==a.kind;});
    if(item==entries.cend())return {};
    const float w=item->width,h=item->height,d=item->depth;
    // The bed is generated in code, and the rug takes its tint from the
    // catalogue definition. Both must follow the live placement path.
    QVector<Vertex> mesh;
    mesh.reserve(readCatalog().value(kind).size());
    furniture(mesh,readCatalog(),QJsonObject{{"kind",kind},{"w",w},{"h",h},{"d",d},
                                             {"color",QString::fromLatin1(item->color)}});
    return mesh;
}

QImage Viewport::builtinPortrait(const QString &kind) {
    const auto &entries=catalog();
    const auto item=std::find_if(entries.cbegin(),entries.cend(),[&](const CatalogItem &a){return kind==a.kind;});
    if(item==entries.cend())return {};
    const float w=item->width,h=item->height,d=item->depth;
    const auto mesh=builtinGeometry(kind);
    if(mesh.isEmpty())return {};
    const QVector3D right(std::cos(.56),0,-std::sin(.56));
    const QVector3D eye(std::sin(.56)*std::cos(.41),std::sin(.41),std::cos(.56)*std::cos(.41));
    const auto up=QVector3D::crossProduct(eye,right);
    const auto key=QVector3D(-.44f,.81f,.5f).normalized();
    constexpr int W=248,H=164;
    const float fit=std::min((W-8)/(w*right.x()-d*right.z()),(H-8)/(h*up.y()-w*up.x()-d*up.z()));
    QImage image(W,H,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QVector<float> z(W*H,-std::numeric_limits<float>::infinity());
    struct Corner {float x,y,depth,lum;};
    auto vertex=[&](const Vertex &v) {
        const QVector3D p(v.x,v.y-.5f*h,v.z);
        const QVector3D n(v.nx,v.ny,v.nz);
        const float light=.48f+.86f*std::max(0.f,QVector3D::dotProduct(n,key))+.14f*v.y/h;
        return Corner{W*.5f+fit*QVector3D::dotProduct(p,right),H*.5f-fit*QVector3D::dotProduct(p,up),
                      QVector3D::dotProduct(p,eye),light};
    };
    for(qsizetype i=0;i+2<mesh.size();i+=3) {
        const auto &surface=mesh[i];
        const auto a=vertex(surface),b=vertex(mesh[i+1]),c=vertex(mesh[i+2]);
        const float det=(b.x-a.x)*(c.y-a.y)-(c.x-a.x)*(b.y-a.y);
        if(std::abs(det)<1e-5f)continue;
        const int left=std::max(0,int(std::floor(std::min({a.x,b.x,c.x}))));
        const int rightEdge=std::min(W-1,int(std::ceil(std::max({a.x,b.x,c.x}))));
        const int top=std::max(0,int(std::floor(std::min({a.y,b.y,c.y}))));
        const int bottom=std::min(H-1,int(std::ceil(std::max({a.y,b.y,c.y}))));
        for(int y=top;y<=bottom;++y) {
            auto *row=reinterpret_cast<QRgb *>(image.scanLine(y));
            for(int x=left;x<=rightEdge;++x) {
                const float dx=x+.5f-a.x,dy=y+.5f-a.y;
                const float u=(dx*(c.y-a.y)-dy*(c.x-a.x))/det;
                const float v=(dy*(b.x-a.x)-dx*(b.y-a.y))/det;
                if(u<0 || v<0 || u+v>1.f)continue;
                const float t=1.f-u-v,depth=t*a.depth+u*b.depth+v*c.depth;
                auto &stored=z[y*W+x];
                if(depth<=stored)continue;
                stored=depth;
                const float light=t*a.lum+u*b.lum+v*c.lum;
                auto channel=[light](float linear) {
                    const float value=std::clamp(linear*light,0.f,1.f);
                    return qRound(255.f*(value<=.0031308f?12.92f*value:1.055f*std::pow(value,1.f/2.4f)-.055f));
                };
                row[x]=qRgb(channel(surface.r),channel(surface.g),channel(surface.b));
            }
        }
    }
    return image;
}

// A dock can acquire a different top-level window. Qt may then destroy its
// QOpenGLContext without destroying the widget (including a hidden preview).
// Keep every GPU name and function table in the lifetime of one context.
struct Viewport::Graphics final : QOpenGLFunctions_3_3_Core {
    QPointer<QOpenGLContext> owner;
    QMetaObject::Connection teardown;
    QOpenGLBuffer buffer,carriedBuffer,gridBuffer;
    QOpenGLVertexArrayObject array,carriedArray,gridArray;
    QOpenGLShaderProgram mesh,depth,grid;
    QHash<qint64,GLuint> textures;
    QHash<QString,FixtureDiffusers> diffusers;
    FixtureDiffusers carriedDiffusers;
    GLuint shadowFramebuffer=0,shadowTexture=0;
};
Viewport::Viewport(Document &document,QWidget *parent)
    : QOpenGLWidget(parent),m_document(document),m_catalog(readCatalog()) {
    setObjectName("viewport");
    setFocusPolicy(Qt::StrongFocus);
    setAcceptDrops(true);
    setMouseTracking(true);
    m_lightTimer=new QTimer(this);
    m_lightTimer->setSingleShot(true);
    connect(m_lightTimer,&QTimer::timeout,this,&Viewport::dismissLightFeedback);
    m_navigation=new ViewNavigation(this);
    connect(qApp,&QGuiApplication::applicationStateChanged,this,[this](Qt::ApplicationState state){
        if(state!=Qt::ApplicationActive)finishFlyCamera();
    });
    connect(&document,&Document::changed,this,[this] {
        dismissLightFeedback();
        // A pending move holds a snapshot. Never replay it over Undo or a new edit.
        if(!m_grabbed.isEmpty())clearGesture();
        m_replacingId.clear();m_replacementPoses.clear();
        // A brush target is an index, not an identity. Never redirect a
        // pending stroke or an open canvas to a renumbered neighbour.
        if (m_wallFace.wall>=0 &&
            m_layoutKey.value("partitions").toArray().size()!=m_document.room()["partitions"].toArray().size()) {
            cancelDot();
            clearGesture();
            m_wallFace={};
            if (auto *canvas=findChild<QWidget *>("wall-canvas")) canvas->close();
            if (m_wallPalette) m_wallPalette->hide();
            refreshPaintHint();
        }
        rebuild();
        syncRoomView(false);
        update();
    });
    connect(&document,&Document::selectionChanged,this,[this] {
        dismissLightFeedback();
        if(!m_grabbed.isEmpty() && m_grabbed!=m_document.selection())clearGesture();
        update();
    });
    connect(&document,&Document::replaced,this,[this] {
        finishFlyCamera();
        clearGesture();
        syncRoomView(true);
        dismissLightFeedback();cancelDot();m_wallFace={};
        if (m_wallPalette) m_wallPalette->hide();
        m_insideCamera=false;m_eyeLevel=false;
        m_photoCamera={};
        m_yaw=.64;
        m_pitch=outline(m_document.room()).isEmpty()?.96:.54;
        fit();
    });
}
Viewport::~Viewport() {
    if(QWidget::mouseGrabber()==this)releaseMouse();
    releaseGraphics();
}
void Viewport::releaseGraphics() {
    m_ready=false;
    m_uploaded=false;
    m_carriedDirty=true;
    if(!m_gl)return;
    auto old=std::move(m_gl);
    disconnect(old->teardown);
    // During reparenting another widget's context may be current. A GL
    // name can be in use there for a completely different texture.
    if(!old->owner || old->owner!=context())return;
    makeCurrent();
    if(QOpenGLContext::currentContext()!=old->owner)return;
    for(const auto id:old->textures)old->glDeleteTextures(1,&id);
    if(old->shadowTexture)old->glDeleteTextures(1,&old->shadowTexture);
    if(old->shadowFramebuffer)old->glDeleteFramebuffers(1,&old->shadowFramebuffer);
    old.reset(); // Qt VAOs, buffers and programs are released while current
    doneCurrent();
}
#include "wall_view.inc"
void Viewport::setShading(ViewMode mode) { m_shading=mode; update(); }
void Viewport::resizeEvent(QResizeEvent *event) {
    QOpenGLWidget::resizeEvent(event);if(auto *c=findChild<QWidget *>("wall-canvas"))c->setGeometry(rect());m_navigation->move(std::max(0,width()-120),43);m_navigation->raise();
    if(auto *c=findChild<QWidget *>("wall-canvas"))c->raise();
}
QMatrix4x4 Viewport::cameraView() const {
    QMatrix4x4 view;const auto direction=(m_eye-m_target).normalized();
    const QVector3D up=std::abs(direction.y())>.999f?QVector3D(0,0,direction.y()>0?-1:1):QVector3D(0,1,0);
    view.lookAt(m_eye,m_target,up);return view;
}
#include "fly_camera.inc"
bool Viewport::event(QEvent *e) {
    if(m_catalogueOnly && e->type()==QEvent::WindowChangeInternal && context()) {
        // Qt takes the sample count out of the surface format to create its
        // MSAA FBO. On a dock move, defer reinitialization until the new
        // window shows the preview so the original request isn't lost.
        const bool defer=!isHidden() && !isVisible();
        if(defer)hide();
        const bool handled=QOpenGLWidget::event(e);
        if(!context())setFormat(QSurfaceFormat::defaultFormat());
        if(defer)show();
        return handled;
    }
    if(e->type()==QEvent::ToolTip && m_flash.isValid()){
        auto *help=static_cast<QHelpEvent *>(e);
        const auto badge=lightBadge();
        if(badge.contains(help->pos())){
            QToolTip::showText(help->globalPos(),accessibleDescription(),this,badge.toAlignedRect());
            return true;
        }
    }
    if(flyCameraActive()){
        switch(e->type()) {
        case QEvent::FocusOut: case QEvent::Hide: case QEvent::WindowDeactivate:
            finishFlyCamera();break;
        case QEvent::Resize: refreshFlyHint();break;
        case QEvent::ShortcutOverride: {
            const auto *key=static_cast<QKeyEvent *>(e);
            if(flyOwnsKey(key->key()) && !(key->modifiers()&(Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier))){
                e->accept();return true;
            }
            break;
        }
        default:break;
        }
    }
    return QOpenGLWidget::event(e);
}
void Viewport::axisView(int axis,int sign) {
    finishFlyCamera();
    if(axis<0||axis>2)return;
    QVector3D direction;direction[axis]=sign;
    if(m_orthographic && QVector3D::dotProduct(viewDirection(),direction)>.999f)direction=-direction;
    m_insideCamera=m_eyeLevel=false;m_orthographic=true;
    m_yaw=std::atan2(direction.x(),direction.z());m_pitch=std::asin(direction.y());update();setFocus();
}
void Viewport::isometricView() {finishFlyCamera();m_insideCamera=m_eyeLevel=m_orthographic=false;m_yaw=.64;m_pitch=.54;update();setFocus();}
void Viewport::orbitBy(QPointF delta) {
    const auto sensitivity=preferenceNumber("navigation/orbitSensitivity",.1,4);
    if(m_insideCamera) {
        const auto direction=m_target-m_insidePosition;const auto distance=std::max(.1f,direction.length());
        const double yaw=std::atan2(direction.x(),direction.z())-delta.x()*.009*sensitivity*(userPreference("navigation/invertX").toBool()?-1:1);
        const double pitch=std::clamp(std::asin(direction.y()/distance)+delta.y()*.007*sensitivity*(userPreference("navigation/invertY").toBool()?-1:1),-1.3,1.3);
        m_target=m_insidePosition+QVector3D(std::sin(yaw)*std::cos(pitch),std::sin(pitch),std::cos(yaw)*std::cos(pitch))*distance;
    } else {
        m_orthographic=false;
        m_yaw-=delta.x()*.009*sensitivity*(userPreference("navigation/invertX").toBool()?-1:1);
        m_pitch=std::clamp(m_pitch+delta.y()*.007*sensitivity*(userPreference("navigation/invertY").toBool()?-1:1),-1.55,1.55);
    }
    update();
}
double Viewport::sceneSpan() const {
    const auto shell=outline(m_document.room());
    if (!shell.isEmpty()) {
        const auto bounds=shell.boundingRect();
        return std::max({bounds.width(),bounds.height(),2.0});
    }
    if (m_batches.isEmpty()) return .25;
    auto low=m_batches.first().minimum,high=m_batches.first().maximum;
    for (const auto &batch : m_batches) for (int axis=0;axis<3;++axis) {
        low[axis]=std::min(low[axis],batch.minimum[axis]);
        high[axis]=std::max(high[axis],batch.maximum[axis]);
    }
    const auto size=high-low;
    return std::max({double(size.x()),double(size.y()),double(size.z()),.008});
}
void Viewport::fit() {
    if(m_insideCamera)m_pitch=.54;
    m_insideCamera=false;m_orthographic=false;
    if(m_eyeLevel)m_pitch=.54;
    m_eyeLevel=false;
    m_frameSpan=0;
    const auto shell=outline(m_document.room());
    m_target=position(shell.boundingRect().center(),m_document.room().value("height").toDouble()*.31);
    if (shell.isEmpty()) {
        m_target={};
        if (!m_batches.isEmpty()) {
            auto low=m_batches.first().minimum, high=m_batches.first().maximum;
            for (const auto &batch : m_batches) for (int axis=0;axis<3;++axis) {
                low[axis]=std::min(low[axis],batch.minimum[axis]);
                high[axis]=std::max(high[axis],batch.maximum[axis]);
            }
            m_target=(low+high)*.5f;
        }
    }
    m_zoom=1.0;
    update();
}
void Viewport::frameCatalogueItem() {
    // This viewport is backed by a throwaway, one-item document. Share the
    // model, material and texture path with the scene, without a second editor.
    m_catalogueOnly=true;
    setFocusPolicy(Qt::NoFocus);
    setAcceptDrops(false);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    m_navigation->hide();
    m_showGrid=false;
    m_shading=ViewMode::MaterialPreview;
    m_insideCamera=false;
    m_orthographic=true;
    m_yaw=.56;
    m_pitch=.41;
    m_zoom=1;
    update();
}

void Viewport::frameSelection() {
    const auto id=m_document.selection();
    if (id.isEmpty()) return;
    for (const auto &batch : m_batches) {
        if (batch.object!=id) continue;
        if(m_insideCamera){m_target=(batch.maximum+batch.minimum)*.5f;update();return;}
        const auto size=batch.maximum-batch.minimum;
        // Fit the enclosing sphere in the smaller camera angle, with a small border.
        // A maximum side length alone crops a cube at an oblique camera angle.
        const double aspect=double(width())/std::max(1,height());
        const double vertical=qDegreesToRadians(m_photoCamera.fieldOfView*.5);
        const double halfAngle=std::min(vertical,std::atan(std::tan(vertical)*aspect));
        const double sphereRadius=std::max(double(size.length())*.5,.004);
        m_frameSpan=sphereRadius/std::sin(halfAngle)*1.08/1.72;
        m_target=(batch.maximum+batch.minimum)*.5f;
        m_zoom=1;
        update();
        return;
    }
}
bool Viewport::placeCamera(QPointF eye,QPointF target,double height) {
    const auto room=m_document.room();
    if(!std::isfinite(height)||height<.2||height>10||QLineF(eye,target).length()<.1 ||
       !walllayers::offsetOutline(room,false,true).containsPoint(eye,Qt::OddEvenFill) ||
       walllayers::solidFootprint(room,height).contains(eye))return false;
    clearGesture();m_orthographic=false;m_insideCamera=true;m_eyeLevel=true;m_insidePosition=position(eye,height);
    m_eye=m_insidePosition;m_target=position(target,height);update();return true;
}
void Viewport::eyeLevel(double height) {
    if(!std::isfinite(height) || height<.2 || height>10)return;
    if(m_insideCamera){m_insidePosition.setY(float(height));m_target.setY(float(height));update();return;}
    const auto shell=outline(m_document.room());if(shell.isEmpty())return;
    m_orthographic=false;m_eyeLevel=true;m_frameSpan=0;m_target=position(shell.boundingRect().center(),height);m_pitch=0;m_zoom=.20;update();
}
std::function<void()> Viewport::workingCamera() {
    return [this,inside=m_insideCamera,level=m_eyeLevel,ortho=m_orthographic,
        pos=m_insidePosition,eye=m_eye,target=m_target,yaw=m_yaw,pitch=m_pitch,
        span=m_frameSpan,zoom=m_zoom,photo=m_photoCamera]{
        m_insideCamera=inside;m_eyeLevel=level;m_orthographic=ortho;
        m_insidePosition=pos;m_eye=eye;m_target=target;
        m_yaw=yaw;m_pitch=pitch;m_frameSpan=span;m_zoom=zoom;m_photoCamera=photo;update();
    };
}
QImage Viewport::quickPhoto(QSize target,int lighting,int style,double exposureTrim) {
    if(!m_ready || target.isEmpty() || m_moving || m_turning || !m_carriedMesh.isEmpty())return {};
    // Reuse the actual GL scene, aspect-correct projection and wall visibility.
    // Only the preview pass omits grid and selection ink. No scene edits,
    // temporary files, CPU ray jobs or screenshots of the desktop.
    QScopedValueRollback mode(m_shading,ViewMode::Rendered);
    QScopedValueRollback preset(m_photoLight,lighting<0?m_document.room()["lighting"].toInt():lighting);
    QScopedValueRollback look(m_photoStyle,style);
    QScopedValueRollback trim(m_photoTrim,exposureTrim);
    QScopedValueRollback aspect(m_photoAspect,double(target.width())/target.height());
    QScopedValueRollback projection(m_projection);
    auto frame=grabFramebuffer();
    if(frame.isNull())return {};
    frame.setDevicePixelRatio(1.);
    // The GL widget keeps its existing buffer dimensions. Unsqueeze the
    // frame to the requested ratio without claiming any extra resolution.
    return frame.scaled(target.scaled(frame.size().boundedTo(QSize(2560,1600)),Qt::KeepAspectRatio).expandedTo(QSize(1,1)),
                        Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
}

bool Viewport::saveCameraView() {
    auto triple=[](QVector3D v){return QJsonArray{v.x(),v.y(),v.z()};};
    return m_document.setSavedCamera({
        {"target",triple(m_target)},{"eye",triple(m_insideCamera?m_insidePosition:m_eye)},
        {"inside",m_insideCamera},{"eyeLevel",m_eyeLevel},{"orthographic",m_orthographic},
        {"yaw",m_yaw},{"pitch",m_pitch},{"zoom",m_zoom},
        {"span",m_frameSpan>0?m_frameSpan:sceneSpan()},
        {"fov",m_photoCamera.fieldOfView},{"focus",m_photoCamera.focusDistance},{"fStop",m_photoCamera.fStop}});
}
bool Viewport::recallCameraView() {
    const auto saved=m_document.data().value("photoView").toObject();
    if (saved.isEmpty()) return false;
    auto vector=[](QJsonValue v) {
        const auto a=v.toArray();
        return QVector3D(float(a.at(0).toDouble()),float(a.at(1).toDouble()),float(a.at(2).toDouble()));
    };
    const auto target=vector(saved["target"]),eye=vector(saved["eye"]);
    const bool inside=saved["inside"].toBool();
    if (inside) {
        const auto room=m_document.room();
        const QPointF at(eye.x(),eye.z());
        if ((eye-target).length()<.001f || eye.y()<.2f || eye.y()>room["height"].toDouble() ||
            !walllayers::offsetOutline(room,false,true).containsPoint(at,Qt::OddEvenFill) ||
            walllayers::solidFootprint(room,eye.y()).contains(at)) return false;
    }
    if (!setPhotoCamera({saved["fov"].toDouble(),saved["focus"].toDouble(),saved["fStop"].toDouble()})) return false;
    clearGesture();
    m_insideCamera=inside;
    m_orthographic=saved["orthographic"].toBool();
    m_insidePosition=eye;
    m_eyeLevel=saved["eyeLevel"].toBool();
    m_target=target;
    m_yaw=saved["yaw"].toDouble();
    m_pitch=saved["pitch"].toDouble();
    m_zoom=saved["zoom"].toDouble();
    m_frameSpan=saved["span"].toDouble();
    update();
    return true;
}
bool Viewport::setPhotoCamera(const PhotoCamera &camera) {
    if(!std::isfinite(camera.fieldOfView) || camera.fieldOfView<15 || camera.fieldOfView>100 || !std::isfinite(camera.focusDistance) || camera.focusDistance<.05 || camera.focusDistance>1000 || !std::isfinite(camera.fStop) || (camera.fStop!=0 && (camera.fStop<.7 || camera.fStop>32)))return false;
    m_photoCamera=camera;update();return true;
}
double Viewport::focusDistance() const {
    auto target=m_target;const auto id=m_document.selection();
    if(!id.isEmpty())for(const auto &batch:m_batches)if(batch.object==id){target=(batch.minimum+batch.maximum)*.5f;break;}
    return std::max(.05,double(QVector3D::dotProduct(target-m_eye,(m_target-m_eye).normalized())));
}
void Viewport::initializeGL() {
    m_ready=false;
    m_uploaded=false;
    m_carriedDirty=true;
    if(m_gl){
        releaseGraphics();
        makeCurrent();
    }
    if(!context() || QOpenGLContext::currentContext()!=context())return;
    m_gl=std::make_unique<Graphics>();
    m_gl->owner=context();
    m_gl->teardown=connect(context(),&QOpenGLContext::aboutToBeDestroyed,
                           this,&Viewport::releaseGraphics,Qt::DirectConnection);
    if (!m_gl->initializeOpenGLFunctions()) { emit notice("OpenGL 3.3 is required for the 3D viewport."); return; }
    m_gpu=QString::fromLatin1(reinterpret_cast<const char *>(m_gl->glGetString(GL_RENDERER)));
    if (!m_gl->mesh.addShaderFromSourceCode(QOpenGLShader::Vertex,meshVert) ||
        !m_gl->mesh.addShaderFromSourceCode(QOpenGLShader::Fragment,meshFrag) || !m_gl->mesh.link() ||
        !m_gl->depth.addShaderFromSourceCode(QOpenGLShader::Vertex,depthVert) ||
        !m_gl->depth.addShaderFromSourceCode(QOpenGLShader::Fragment,depthFrag) || !m_gl->depth.link()) {
        emit notice("Could not initialize the 3D shaders.");
        return;
    }
    auto initializeMesh=[this](QOpenGLVertexArrayObject &array,QOpenGLBuffer &buffer){
        if(!array.create() || !buffer.create())return false;
        array.bind();
        if(!buffer.bind()){array.release();return false;}
        buffer.setUsagePattern(QOpenGLBuffer::DynamicDraw);
        const int stride=sizeof(Vertex);
        for (int i=0;i<4;++i) {
            m_gl->glEnableVertexAttribArray(i);
            m_gl->glVertexAttribPointer(i,i==3?1:3,GL_FLOAT,GL_FALSE,stride,
                reinterpret_cast<void *>(quintptr(i*3*sizeof(float))));
        }
        m_gl->glEnableVertexAttribArray(4);
        m_gl->glVertexAttribPointer(4,2,GL_FLOAT,GL_FALSE,stride,reinterpret_cast<void *>(offsetof(Vertex,u)));
        array.release();
        buffer.release();
        return true;
    };
    if(!initializeMesh(m_gl->array,m_gl->buffer) ||
       !initializeMesh(m_gl->carriedArray,m_gl->carriedBuffer)){
        emit notice(tr("Could not create the 3D mesh buffers."));return;
    }
    m_gl->grid.addShaderFromSourceCode(QOpenGLShader::Vertex,R"(#version 330 core
layout(location=0) in vec3 position;layout(location=1) in vec4 colour;uniform mat4 vp;out vec4 tint;void main(){tint=colour;gl_Position=vp*vec4(position,1);})");
    m_gl->grid.addShaderFromSourceCode(QOpenGLShader::Fragment,R"(#version 330 core
in vec4 tint;out vec4 frag;void main(){frag=tint;})");
    if(!m_gl->grid.link()){emit notice(tr("Could not initialize the working grid."));return;}
    if(!m_gl->gridArray.create() || !m_gl->gridBuffer.create()){
        emit notice(tr("Could not initialize the working grid."));return;
    }
    m_gl->gridArray.bind();
    if(!m_gl->gridBuffer.bind()){m_gl->gridArray.release();return;}
    m_gl->glEnableVertexAttribArray(0);m_gl->glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,7*sizeof(float),nullptr);
    m_gl->glEnableVertexAttribArray(1);m_gl->glVertexAttribPointer(1,4,GL_FLOAT,GL_FALSE,7*sizeof(float),reinterpret_cast<void *>(3*sizeof(float)));
    m_gl->gridArray.release();m_gl->gridBuffer.release();
    initializeShadow();
    m_ready=m_gl->shadowFramebuffer && m_gl->shadowTexture &&
        m_gl->glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
    m_gl->glBindFramebuffer(GL_FRAMEBUFFER,defaultFramebufferObject());
    if (!m_ready) { emit notice("Could not allocate the 3D shadow buffer."); return; }
    rebuild();
}
void Viewport::initializeShadow() {
    m_gl->glGenFramebuffers(1,&m_gl->shadowFramebuffer);
    m_gl->glGenTextures(1,&m_gl->shadowTexture);
    m_gl->glBindTexture(GL_TEXTURE_2D,m_gl->shadowTexture);
    m_gl->glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,m_catalogueOnly?384:ShadowSide,m_catalogueOnly?384:ShadowSide,0,GL_DEPTH_COMPONENT,GL_FLOAT,nullptr);
    m_gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    m_gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    m_gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    m_gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    m_gl->glBindFramebuffer(GL_FRAMEBUFFER,m_gl->shadowFramebuffer);
    m_gl->glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,m_gl->shadowTexture,0);
    m_gl->glDrawBuffer(GL_NONE); m_gl->glReadBuffer(GL_NONE);
}
void Viewport::rebuild() {
    m_vertices.clear();
    m_batches.clear();
    m_surfaces.clear();
    if(m_gl)m_gl->diffusers.clear();
    auto oldArt=std::move(m_artwork);m_artwork.clear();
    QHash<QString,int> appearanceOffsets;
    const auto room=m_document.room();
    const auto assets=m_document.data().value("assets").toObject();
    if (assets!=m_assets) {
        m_imported.clear();
        m_assets=assets;
    }
    const auto polygon=outline(room);
    const QColor floor(room.value("floorColor").toString("#927757"));
    const QColor walls(room.value("wallColor").toString("#c4b9a4"));
    const auto thickness=room.value("thickness").toDouble(), height=room.value("height").toDouble();
    if (!polygon.isEmpty()) {
        m_surfaces.append(floorMaterial());
        floorMesh(m_vertices,polygon,floor.lighter(117));
        floorRimMesh(m_vertices,polygon,thickness,floor.darker(130));
    }
    if (!m_vertices.isEmpty()) m_batches.append({0,int(m_vertices.size())});
    auto visibleObjects=m_document.objects();
    QSet<int> boundDoors;
    const auto partitions=room.value("partitions").toArray();
    for (const auto &entry:m_document.data().value("motions").toArray()) {
        const auto m=entry.toObject();
        const auto index=m.value("partition").toInt(-1);
        if (index<0 || index>=partitions.size() || boundDoors.contains(index)) continue;
        const auto door=partitions.at(index).toObject().value("door").toObject();
        if (door.isEmpty() || !door.contains("motionId") || door.value("motionId")!=m.value("id")) continue;
        const auto pose=m.value(m.value("active").toBool()?"opened":"closed").toObject();
        if (!assets.contains(pose.value("asset").toString())) continue;
        QJsonObject item{{"kind","import"},{"id",m.value("id")},{"node",0}};
        for (const auto field:{"asset","x","y","z","w","h","d","angle"}) item.insert(field,pose.value(field));
        visibleObjects.append(item);
        boundDoors.insert(index);
    }
    for (const auto &raw : visibleObjects) {
        const auto item=raw.toObject();
        const int start=m_vertices.size();
        if (isCad(item)) {
            const auto geometry=evaluateCad(item.value("cad").toObject());
            if (!geometry) continue;
            QMatrix4x4 pose;
            pose.translate(item.value("x").toDouble(),item.value("y").toDouble(),item.value("z").toDouble());
            pose.rotate(item.value("angle").toDouble(),0,1,0);
            const QColor color(item.value("color").toString("#7499a6"));
            for (const auto &v : geometry->mesh) {
                const auto p=pose.map(QVector3D(v.x,v.y,v.z));
                const auto n=pose.mapVector(QVector3D(v.nx,v.ny,v.nz));
                m_vertices.append({p.x(),p.y(),p.z(),n.x(),n.y(),n.z(),color.redF(),color.greenF(),color.blueF(),6});
            }
            m_batches.append({start,int(m_vertices.size())-start,{},false,item.value("id").toString()});
            continue;
        }
        QVector<Vertex> normalized;
        if(item["kind"]=="procedural") {
            QMatrix4x4 pose;pose.translate(item["x"].toDouble(),item["y"].toDouble(),item["z"].toDouble());pose.rotate(item["angle"].toDouble(),0,1,0);
            for(auto v:evaluateGeometryGraph(item["geometryGraph"].toObject())){const auto p=pose.map(QVector3D(v.x,v.y,v.z)),n=pose.mapVector(QVector3D(v.nx,v.ny,v.nz));v.x=p.x();v.y=p.y();v.z=p.z();v.nx=n.x();v.ny=n.y();v.nz=n.z();m_vertices.append(v);}
        }
        if (item.value("kind")=="import") {
            const auto key=item.value("asset").toString();
            if (!m_imported.contains(key))
                m_imported.insert(key,readGlb(QByteArray::fromBase64(assets.value(key).toString().toLatin1())));
            const auto &roots=m_imported[key];
            const auto index=item.value("node").toInt(-1);
            if (index>=0 && index<roots.size() && !roots[index].mesh.isEmpty()) {
                const auto &part=roots[index];
                if (!appearanceOffsets.contains(key)) {
                    appearanceOffsets.insert(key,m_surfaces.size());
                    m_surfaces.append(part.materials);
                }
                const auto surfaceOffset=appearanceOffsets.value(key);
                normalized=normalizedMesh(part,surfaceOffset);
            }
        }
        if(item["kind"]!="procedural")furniture(m_vertices,m_catalog,item,normalized.isEmpty()?nullptr:&normalized);
        const auto finish=item.value("furnitureFinish").toObject();
        if (!finish.isEmpty()) {
            const auto tint=srgb(QColor(finish.value("tint").toString("#ffffff")));
            const auto roughness=finish.value("roughness");
            QHash<int,int> effectiveSlots;
            for (qsizetype i=start;i<m_vertices.size();++i) {
                auto &vertex=m_vertices[i];
                if (vertex.material==2) continue; // The lamp's emitter is controlled by its light settings.
                const int source=vertex.appearance;
                auto effective=effectiveSlots.find(source);
                if (effective==effectiveSlots.end()) {
                    SurfaceMaterial look;
                    if (source>=0) look=m_surfaces[source];
                    else look.name=item.value("name").toString()+" material";
                    look.baseColor*=tint;
                    if (roughness.isDouble()) look.roughness=roughness.toDouble();
                    effective=effectiveSlots.insert(source,m_surfaces.size());
                    m_surfaces.append(std::move(look));
                }
                vertex.appearance=effective.value();
            }
        }
        if(item.contains("materialGraph")) {
            const int slot=m_surfaces.size();m_surfaces.append(evaluateMaterialGraph(item["materialGraph"].toObject()));
            for(qsizetype i=start;i<m_vertices.size();++i)if(m_vertices[i].material!=2){auto &v=m_vertices[i];v.r=v.g=v.b=1;v.appearance=slot;}
        }
        // Apply frame finishes first so the print retains its own texture.
        if(item["kind"]=="picture" && item.contains("artwork"))
            appendPicture(m_vertices,m_surfaces,item,oldArt,m_artwork);
        // Rotate the complete mounted mesh, including its artwork. Picking,
        // bounds, shadow passes and exports all consume these same vertices.
        if(const auto roll=wallRoll(item);roll!=0.) {
            const auto facing=QQuaternion::fromAxisAndAngle({0,1,0},float(item["angle"].toDouble()));
            const auto turn=QQuaternion::fromAxisAndAngle(facing.rotatedVector({0,0,1}),float(roll));
            const QVector3D pivot(item["x"].toDouble(),item["y"].toDouble()+item["h"].toDouble()*.5,item["z"].toDouble());
            for(qsizetype i=start;i<m_vertices.size();++i){
                auto &v=m_vertices[i];
                const auto p=pivot+turn.rotatedVector(QVector3D(v.x,v.y,v.z)-pivot);
                const auto n=turn.rotatedVector({v.nx,v.ny,v.nz});
                v.x=p.x();v.y=p.y();v.z=p.z();v.nx=n.x();v.ny=n.y();v.nz=n.z();
            }
        }
        m_batches.append({start,int(m_vertices.size())-start,{},false,item.value("id").toString()});
        m_batches.last().timber=timberFrame(item);
        if(m_gl && catalogLight(item)){
            auto shade=fixtureDiffusers(item);
            if(!shade.patches.isEmpty())m_gl->diffusers.insert(m_batches.last().object,std::move(shade));
        }
    }
    auto previousPaint=std::move(m_wallMaterials);
    m_wallMaterials.clear();
    const int wallCount=polygon.size()+room.value("partitions").toArray().size();
    QVector<std::array<int,2>> paintForWalls;
    for(int i=0;i<wallCount;++i) {
        const auto axis=wallAxis(room,i);const auto across=perpendicular(unit(axis.p2()-axis.p1()));
        const int insideSign=QPointF::dotProduct(across,inwardNormal(room,i))>0?1:-1;
        std::array<int,2> paint{-1,-1};
        for(const int side:{1,-1}) {
            const auto finish=wallFinish(room,{i,side});if(finish.isEmpty())continue;
            auto base=walls;const auto stack=walllayers::stack(room,i,side==insideSign);
            if(!stack.isEmpty())base=QColor(stack.last().toObject().value("material").toObject().value("color").toString());
            const auto key=QJsonDocument(QJsonObject{{"finish",finish},{"base",base.name()},{"length",axis.length()},{"height",height}}).toJson(QJsonDocument::Compact);
            if(!m_wallMaterials.contains(key)) {
                auto material=previousPaint.contains(key)?previousPaint.take(key):wallPaintMaterial(finish,base,axis.length(),height);
                m_wallMaterials.insert(key,std::move(material));
            }
            paint[side==1?0:1]=m_surfaces.size();m_surfaces.append(m_wallMaterials.value(key));
        }
        paintForWalls.append(paint);
    }
    const bool layered=walllayers::enabled(room);
    if(layered) {
        QHash<QString,int> layerMaterials;
        for(const auto &piece:walllayers::geometry(room)) {
            const auto key=piece.core?QString("core"):QString("layer:")+piece.id;
            if(!layerMaterials.contains(key)) {
                SurfaceMaterial material;material.name=piece.material.value("name").toString();
                material.baseColor=srgb(QColor(piece.material.value("color").toString()));
                material.roughness=piece.material.value("roughness").toDouble();
                layerMaterials.insert(key,m_surfaces.size());m_surfaces.append(material);
            }
            const int start=m_vertices.size();wallPieceMesh(m_vertices,piece,layerMaterials.value(key));
            Batch batch{start,int(m_vertices.size())-start,wallAxis(room,piece.wall),piece.wall<polygon.size()};
            mapLayerPaint(m_vertices,batch,piece.wall,room,paintForWalls[piece.wall]);m_batches.append(std::move(batch));
        }
    }
    for(int i=0;i<wallCount;++i) {
        const double positive=walllayers::total(room,i,true),negative=walllayers::total(room,i,false);
        wallGeometry(m_vertices,m_batches,wallAxis(room,i),thickness,height,walls,openingsFor(room,i),i<polygon.size(),i,paintForWalls[i],
                     !layered,inwardNormal(room,i)*((positive-negative)*.5),thickness+positive+negative);
    }
    for (const auto &opening : roomOpenings(room)) {
        if (opening.ref.window || boundDoors.contains(opening.ref.wall-int(polygon.size()))) continue;
        QPointF hinge;
        const auto tip=doorTip(room,opening,opening.data.value("angle").toDouble(),&hinge);
        const QLineF axis(hinge,tip);
        const auto height=float(opening.data.value("height").toDouble());
        const int start=m_vertices.size();
        const auto angle=float(-qRadiansToDegrees(std::atan2(axis.dy(),axis.dx())));
        box(m_vertices,position(axis.center(),height*.5f),{float(axis.length()),height,.035f},
            QColor(opening.data.value("color").toString("#9a7455")),0,angle);
        const bool outside=opening.ref.wall<polygon.size();
        m_batches.append({start,int(m_vertices.size())-start,wallAxis(room,opening.ref.wall),outside});
        m_batches.last().door=opening.ref;
    }
    for (auto &batch : m_batches) {
        if (!batch.count) continue;
        const auto &first=m_vertices[batch.first];
        batch.minimum=batch.maximum={first.x,first.y,first.z};
        for (int i=batch.first;i<batch.first+batch.count;i+=3) {
            const auto surface=m_vertices[i].appearance;
            if (batch.runs.isEmpty() || batch.runs.last().surface!=surface) batch.runs.append({i,3,surface});
            else batch.runs.last().count+=3;
        }
        for (int i=batch.first+1;i<batch.first+batch.count;++i) {
            const auto &v=m_vertices[i];
            const QVector3D point(v.x,v.y,v.z);
            for (int axis=0;axis<3;++axis) {
                batch.minimum[axis]=std::min(batch.minimum[axis],point[axis]);
                batch.maximum[axis]=std::max(batch.maximum[axis],point[axis]);
            }
        }
    }
    m_uploaded=false;
}
bool Viewport::exportBlender(const QString &path,QString *error) {
    return exportScene(path,error);
}
bool Viewport::exportCycles(const QString &path,const QSize &size,QString *error,int style,bool ceiling,int lighting) {
    return exportScene(path,error,size,style,ceiling,lighting);
}
bool Viewport::exportScene(const QString &path,QString *error,const QSize &cyclesSize,int style,bool ceiling,int lighting) {
    auto room=m_document.room();
    if(lighting>=0)room["lighting"]=std::clamp(lighting,0,2);
    if(style==1)room.remove("renderStyle");
    if(style==2){room["renderStyle"]="interior";if(!room.contains("windowLook"))room["windowLook"]=defaultWindowLook();}
    const auto span=m_frameSpan>0?m_frameSpan:sceneSpan();
    const auto offset=QVector3D(std::sin(m_yaw)*std::cos(m_pitch),std::sin(m_pitch),std::cos(m_yaw)*std::cos(m_pitch));
    m_eye=m_insideCamera?m_insidePosition:m_target+offset*float(span*1.72*m_zoom);
    QMatrix4x4 camera;
    camera=cameraView();
    QVector<ScenePart> parts;
    QHash<QString,QString> labels;
    const auto items=m_document.objects();
    for (const auto &value : items) {
        const auto item=value.toObject();
        labels.insert(item.value("id").toString(),item.value("name").toString());
    }
    QVector<bool> cutaways;
    cutaways.reserve(m_batches.size());
    for (const auto &batch : m_batches) cutaways.append(hidden(batch));
    const auto caps=disjointWallCaps(m_vertices,m_batches,cutaways);
    QVector<Vertex> exportVertices;
    if (!caps.isEmpty()) exportVertices.reserve(m_vertices.size());
    for (int i=0;i<m_batches.size();++i) {
        const auto &batch=m_batches[i];
        const bool architecture=batch.object.isEmpty();
        auto name=architecture ? QString("Architecture %1").arg(i+1) : labels.value(batch.object);
        if (cutaways[i]) name.prepend("Cutaway_");
        if (caps.isEmpty()) {
            parts.append({batch.first,batch.count,name,architecture});
            continue;
        }
        const int start=exportVertices.size();
        const int end=batch.first+batch.count;
        int from=batch.first;
        for (const int cap : batch.ceilingCaps) {
            const auto replacement=caps.constFind(cap);
            if (replacement==caps.cend()) continue;
            std::copy(m_vertices.cbegin()+from,m_vertices.cbegin()+cap,std::back_inserter(exportVertices));
            exportVertices.append(replacement.value());
            from=cap+6;
        }
        std::copy(m_vertices.cbegin()+from,m_vertices.cbegin()+end,std::back_inserter(exportVertices));
        parts.append({start,int(exportVertices.size()-start),name,architecture});
    }
    // A ceiling for an indoor photo belongs to this ray scene only. In
    // particular it must never be pickable or included in the GLB.
    if(cyclesSize.isValid() && ceiling) {
        const auto polygon=outline(room);
        const float height=float(room["height"].toDouble());
        if(!m_insideCamera || m_eye.y()>=height-.035f || m_eye.y()<0.f ||
           !polygon.containsPoint({m_eye.x(),m_eye.z()},Qt::OddEvenFill)) {
            if(error)*error=tr("Place the camera inside the room below the ceiling first.");
            return false;
        }
        if(caps.isEmpty())exportVertices=m_vertices;
        const int start=int(exportVertices.size());
        QPainterPath area;area.addPolygon(polygon);area.closeSubpath();
        tessellateFootprint(area,[&](QPointF a,QPointF b,QPointF c){
            for(const auto &p:{a,b,c})
                exportVertices.append(vertex(position(p,height),{0,-1,0},{.82f,.80f,.76f},0.f));
        });
        if(exportVertices.size()==start){
            if(error)*error=tr("The room outline cannot form a ceiling.");
            return false;
        }
        parts.append({start,int(exportVertices.size()-start),"Photo ceiling",true});
    }
    const auto &vertices=exportVertices.isEmpty()?m_vertices:exportVertices;
    const auto emitters=lightInstances(items,m_document.data()["motions"].toArray());
    if (cyclesSize.isValid()) {
        auto photo=m_photoCamera;photo.orthographic=m_orthographic;photo.orthoHeight=2*span*1.72*m_zoom*std::tan(qDegreesToRadians(photo.fieldOfView*.5));
        return saveCycles(path,vertices,parts,m_surfaces,room,emitters,camera.inverted(),cyclesSize,error,photo,ceiling);
    }
    return saveGlb(path,vertices,parts,m_surfaces,room,emitters,camera.inverted(),error);
}
bool Viewport::hidden(const Batch &batch) const {
    if(m_insideCamera)return false;
    if (!batch.exterior) return false;
    const auto polygon=outline(m_document.room());
    const auto middle=batch.wall.center();
    auto side=perpendicular(unit(batch.wall.p2()-batch.wall.p1()));
    if (polygon.containsPoint(middle+side*.03,Qt::OddEvenFill)) side=-side;
    // Perspective rays originate at the eye. Framing a sofa can put the eye
    // between the centre and a side wall, still looking at its interior face.
    // In an orthographic view all rays have the same direction, even when panned.
    if (m_orthographic) {
        const auto towardEye=viewDirection();
        return QPointF::dotProduct({towardEye.x(),towardEye.z()},side)>.0001;
    }
    return QPointF::dotProduct(QPointF(m_eye.x(),m_eye.z())-middle,side)>.0001;
}
void Viewport::pruneTextures() {
    QSet<qint64> retained;
    for (const auto &material : m_surfaces)
        if (!material.texture.pixels.isNull()) retained.insert(material.texture.pixels.cacheKey());
    for (const auto &material : m_carriedSurfaces)
        if (!material.texture.pixels.isNull()) retained.insert(material.texture.pixels.cacheKey());
    for (auto current=m_gl->textures.begin();current!=m_gl->textures.end();) {
        if (retained.contains(current.key())) ++current;
        else {
            const auto handle=current.value();
            m_gl->glDeleteTextures(1,&handle);
            current=m_gl->textures.erase(current);
        }
    }
}
GLuint Viewport::textureFor(const SurfaceTexture &texture) {
    const auto &pixels=texture.pixels;
    if (pixels.isNull()) return 0;
    const auto key=pixels.cacheKey();
    if (const auto found=m_gl->textures.constFind(key);found!=m_gl->textures.cend()) return found.value();
    GLuint handle=0;
    m_gl->glGenTextures(1,&handle);
    m_gl->glBindTexture(GL_TEXTURE_2D,handle);
    // GLB UVs and the first row of a QImage both use the top origin.
    m_gl->glTexImage2D(GL_TEXTURE_2D,0,GL_SRGB8_ALPHA8,pixels.width(),pixels.height(),0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.constBits());
    m_gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,texture.wrapS);
    m_gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,texture.wrapT);
    m_gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,texture.minFilter);
    m_gl->glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,texture.magFilter);
    if (texture.minFilter>=9984) m_gl->glGenerateMipmap(GL_TEXTURE_2D);
    m_gl->textures.insert(key,handle);
    return handle;
}
static bool showsFixtureLights(ViewMode shading,bool planner,bool catalogueOnly) {
    // The Free material rig is neutral; Planner also previews local light.
    return shading==ViewMode::Rendered || (shading==ViewMode::MaterialPreview && planner && !catalogueOnly);
}

void Viewport::drawScene(bool shadow,const QString &marked,const QHash<QString,int> *receivers,int markedWall) {
    auto &program=shadow?m_gl->depth:m_gl->mesh;
    const auto receiverUniform=receivers?program.uniformLocation("mountReceiver"):-1;
    const auto timberUniform=shadow?-1:program.uniformLocation("timberFrame");
    const bool liveLamps=!shadow && showsFixtureLights(m_shading,m_document.plannerPlacement(),m_catalogueOnly);
    const auto diffuserUniform=shadow?-1:program.uniformLocation("diffuserCount");
    if(!shadow)program.setUniformValue(diffuserUniform,0);
    int lastCount=0;
    auto materials=[&](const QVector<MaterialRun> &runs,const QVector<SurfaceMaterial> &surfaces,
                       const FixtureDiffusers *shade){
        const bool shaded=m_shading==ViewMode::MaterialPreview || m_shading==ViewMode::Rendered;
        m_gl->glActiveTexture(GL_TEXTURE1);
        int occurrences[8]{};
        for (const auto &run : runs) {
            const auto *look=run.surface>=0 && run.surface<surfaces.size()?&surfaces[run.surface]:nullptr;
            if(shade || lastCount){
                int count=0;
                if(shade && look){
                    QVector3D low[8],high[8],source[8],tint[8];
                    for(int i=0;i<shade->patches.size() && i<8;++i){
                        const auto &patch=shade->patches.at(i);
                        if(patch.material!=look->name)continue;
                        if(patch.occurrence>=0 && occurrences[i]++!=patch.occurrence)continue;
                        low[count]=patch.low;high[count]=patch.high;
                        source[count]=patch.source;tint[count++]=patch.radiance;
                    }
                    if(count){
                        program.setUniformValue("diffuserFrame",shade->unitBox);
                        program.setUniformValueArray("diffuserMin",low,count);
                        program.setUniformValueArray("diffuserMax",high,count);
                        program.setUniformValueArray("diffuserSource",source,count);
                        program.setUniformValueArray("diffuserTint",tint,count);
                    }
                }
                if(count!=lastCount)program.setUniformValue(diffuserUniform,count);
                lastCount=count;
            }
            const auto texture=look && shaded?textureFor(look->texture):0;
            m_gl->glBindTexture(GL_TEXTURE_2D,texture);
            program.setUniformValue("textured",texture!=0);
            program.setUniformValue("materialColor",look?look->baseColor:QVector3D(1,1,1));
            program.setUniformValue("materialRoughness",look?look->roughness:.8f);
            program.setUniformValue("materialMetallic",shaded && look?look->metallic:0.f);
            m_gl->glDrawArrays(GL_TRIANGLES,run.first,run.count);
        }
    };
    const bool replacing=!m_replacingId.isEmpty() && !m_preview.isEmpty() && !m_carriedMesh.isEmpty();
    const bool preview=(m_moving || replacing) && !m_preview.isEmpty();
    const bool copy=m_duplicate && preview;
    const auto group=replacing?m_replacementPoses:
        preview && !copy?m_document.placementGroup(m_preview):QHash<QString,QJsonObject>{};
    // The selection pass shifts the selected mesh by two screen pixels.
    // Exclude pixels occupied by its load too, or that shift turns a 4 mm
    // cloth into a solid orange patch at grazing angles.
    QSet<QString> covered;
    if(!marked.isEmpty())for(const auto &raw:m_document.objects()){
        const auto load=raw.toObject();
        if(load["restsOn"].toObject()["id"]==marked)covered.insert(load["id"].toString());
    }
    QHash<QString,QJsonObject> old;
    if(preview)for(const auto &raw:m_document.objects()){
        const auto object=raw.toObject();
        old.insert(object["id"].toString(),object);
    }
    for (int pass=0;pass<=(copy?1:0);++pass) for (const auto &batch : m_batches) {
        if (pass==1 && batch.object!=m_grabbed)continue;
        if(replacing && batch.object==m_replacingId)continue;
        if (!shadow && editorHidden(batch)) continue;
        QMatrix4x4 turn;
        QVector3D offset;
        if(preview && pass==0 && !batch.object.isEmpty() && (batch.object==m_grabbed || group.contains(batch.object))){
            const auto from=old.value(batch.object);
            const auto to=batch.object==m_grabbed?m_preview:group.value(batch.object);
            auto centre=[](const QJsonObject &o){
                return QVector3D(float(o["x"].toDouble()),float(o["y"].toDouble()+o["h"].toDouble()*.5),float(o["z"].toDouble()));
            };
            const auto pivot=centre(from);
            offset=centre(to)-pivot;
            turn.translate(pivot);
            turn.rotate(float(to["angle"].toDouble()),0,1,0);
            turn.rotate(float(wallRoll(to)),0,0,1);
            if(replacing && from["textile"]=="tablecloth")
                turn.scale(float(to["w"].toDouble()/from["w"].toDouble()),1.f,float(to["d"].toDouble()/from["d"].toDouble()));
            if((from["kind"]=="rug" || flatTextile(from)) && from["hung"].toBool()!=to["hung"].toBool())
                turn.rotate(to["hung"].toBool()?90.f:-90.f,1,0,0);
            turn.rotate(-float(wallRoll(from)),0,0,1);
            turn.rotate(-float(from["angle"].toDouble()),0,1,0);
            turn.translate(-pivot);
        }
        program.setUniformValue("turnModel",turn);
        program.setUniformValue("modelOffset",offset);
        if (markedWall>=0) m_gl->glStencilFunc(GL_ALWAYS,batch.paintWall==markedWall?1:0,0xff);
        else if (!marked.isEmpty()) m_gl->glStencilFunc(GL_ALWAYS,batch.object==marked || covered.contains(batch.object)?1:0,0xff);
        if(receiverUniform>=0)
            program.setUniformValue(receiverUniform,batch.paintWall>=0?-1-batch.paintWall:receivers->value(batch.object,0));
        if(timberUniform>=0)program.setUniformValue(timberUniform,batch.timber);
        const FixtureDiffusers *shade=nullptr;
        if(liveLamps && !m_gl->diffusers.isEmpty() && !batch.object.isEmpty()){
            const auto it=m_gl->diffusers.constFind(batch.object);
            if(it!=m_gl->diffusers.cend())shade=&it.value();
        }
        if(shadow)m_gl->glDrawArrays(GL_TRIANGLES,batch.first,batch.count);
        else materials(batch.runs,m_surfaces,shade);
        // Reuse the source material runs and shadow pass without adding
        // any of the prospective copies to the picking/export mesh.
        if(!m_rowCopies.isEmpty() && batch.object==m_rowSeed.value("id").toString()){
            if(!shadow && (!marked.isEmpty() || markedWall>=0))m_gl->glStencilFunc(GL_ALWAYS,0,0xff);
            if(receiverUniform>=0)program.setUniformValue(receiverUniform,0);
            for(const auto &copy:m_rowCopies){
                const auto dx=copy["x"].toDouble()-m_rowSeed.value("x").toDouble();
                const auto dz=copy["z"].toDouble()-m_rowSeed.value("z").toDouble();
                program.setUniformValue("modelOffset",QVector3D(float(dx),0,float(dz)));
                if(shadow)m_gl->glDrawArrays(GL_TRIANGLES,batch.first,batch.count);
                else materials(batch.runs,m_surfaces,shade);
            }
        }
    }
    if(!m_carriedMesh.isEmpty() && !m_preview.isEmpty()){
        m_gl->carriedArray.bind();
        QMatrix4x4 turn;turn.rotate(float(m_preview.value("angle").toDouble()),0,1,0);
        if(const auto roll=wallRoll(m_preview);roll!=0.){
            const auto half=float(m_preview["h"].toDouble()*.5);
            turn.translate(0,half,0);turn.rotate(float(roll),0,0,1);turn.translate(0,-half,0);
        }
        if((m_preview.value("kind")=="rug" || flatTextile(m_preview)) && m_preview.value("hung").toBool()!=m_carriedHung){
            turn.translate(0,float(m_preview.value("h").toDouble()*.5),0);
            turn.rotate(m_carriedHung?-90.f:90.f,1,0,0);
            turn.translate(0,-float(m_preview.value("d").toDouble()*.5),0);
        }
        program.setUniformValue("turnModel",turn);
        program.setUniformValue("modelOffset",QVector3D(float(m_preview.value("x").toDouble()),
            float(m_preview.value("y").toDouble()),float(m_preview.value("z").toDouble())));
        if(shadow)m_gl->glDrawArrays(GL_TRIANGLES,0,int(m_carriedMesh.size()));
        else {
            if(receiverUniform>=0)program.setUniformValue(receiverUniform,receivers->value(m_replacingId,0));
            if(timberUniform>=0)program.setUniformValue(timberUniform,timberFrame(m_preview,true));
            materials(m_carriedRuns,m_carriedSurfaces,liveLamps?&m_gl->carriedDiffusers:nullptr);
        }
        m_gl->array.bind();
    }
}
void Viewport::drawSelectionOutline(const QString &marked,int markedWall) {
    m_gl->glStencilMask(0);
    m_gl->glStencilFunc(GL_NOTEQUAL,1,0xff);
    m_gl->glDepthFunc(GL_LEQUAL);
    m_gl->glDepthMask(GL_FALSE);
    m_gl->mesh.setUniformValue("selectionLine",true);
    m_gl->mesh.setUniformValue("modelOffset",QVector3D{});
    m_gl->mesh.setUniformValue("turnModel",QMatrix4x4());
    const float x=4.f/std::max(width(),1),y=4.f/std::max(height(),1);
    for (const auto &batch : m_batches) {
        if ((markedWall>=0?batch.paintWall!=markedWall:batch.object!=marked) || editorHidden(batch)) continue;
        for (const auto &shift : {QVector2D(x,0),QVector2D(-x,0),QVector2D(0,y),QVector2D(0,-y),
                                QVector2D(x*.7,y*.7),QVector2D(-x*.7,y*.7),QVector2D(x*.7,-y*.7),QVector2D(-x*.7,-y*.7)}) {
            m_gl->mesh.setUniformValue("screenShift",shift);
            m_gl->glDrawArrays(GL_TRIANGLES,batch.first,batch.count);
        }
    }
    m_gl->glDepthMask(GL_TRUE);
    m_gl->glDepthFunc(GL_LESS);
    m_gl->glStencilMask(0xff);
    m_gl->glDisable(GL_STENCIL_TEST);
}
void Viewport::paintGL() {
    if(!m_gl || !m_gl->owner || m_gl->owner!=context() ||
       QOpenGLContext::currentContext()!=context())return;
    if (!m_ready) {
        QPainter p(this);
        p.fillRect(rect(),QColor("#282a2d"));
        p.setPen(Qt::white);
        p.drawText(rect(),Qt::AlignCenter,"3D needs an OpenGL 3.3 context. Plan remains available.");
        return;
    }
    QElapsedTimer timer; timer.start();
    auto room=m_document.room();
    if(m_photoLight>=0){
        room["lighting"]=m_photoLight;
        if(m_photoStyle==1)room.remove("renderStyle");
        if(m_photoStyle==2){
            room["renderStyle"]="interior";
            if(!room.contains("windowLook"))room["windowLook"]=defaultWindowLook();
        }
    }
    const auto shell=outline(room);
    const auto bounds=shell.boundingRect();
    const auto span=sceneSpan();
    if (m_catalogueOnly && !m_batches.isEmpty()) {
        const auto &batch=m_batches.first();
        m_target=(batch.minimum+batch.maximum)*.5f;
        const auto size=batch.maximum-batch.minimum;
        const double across=size.x()*std::cos(m_yaw)+size.z()*std::sin(m_yaw);
        const double depth=size.x()*std::sin(m_yaw)+size.z()*std::cos(m_yaw);
        const double upright=size.y()*std::cos(m_pitch)+depth*std::sin(m_pitch);
        const double visible=std::max(upright,across*height()/std::max(1,width()));
        m_frameSpan=std::max(.01,visible*.566/(1.72*std::tan(qDegreesToRadians(m_photoCamera.fieldOfView*.5))));
    }
    const auto framing=m_frameSpan>0?m_frameSpan:span;
    const auto radius=float(framing*1.72*m_zoom);
    const QVector3D offset(std::sin(m_yaw)*std::cos(m_pitch),std::sin(m_pitch),std::cos(m_yaw)*std::cos(m_pitch));
    m_eye=m_insideCamera?m_insidePosition:m_target+offset*radius;
    updateSightLines();
    QMatrix4x4 view,perspective,lightView,lightProject;
    view=cameraView();
    const float frameAspect=m_photoAspect>0?float(m_photoAspect):float(width())/std::max(1,height());
    perspective.perspective(float(m_photoCamera.fieldOfView),frameAspect,float(std::min(.035,framing*.025)),400.0f);
    if(m_orthographic){const float half=radius*std::tan(qDegreesToRadians(m_photoCamera.fieldOfView*.5));const float aspect=frameAspect;perspective.setToIdentity();perspective.ortho(-half*aspect,half*aspect,-half,half,.035f,400.f);}
    m_projection=perspective*view;
    const QVector3D lightDirection=sunVector(!m_catalogueOnly && m_shading==ViewMode::Rendered && room["renderStyle"]=="interior"?room["windowLook"].toObject():QJsonObject{});
    const auto lightTarget=shell.isEmpty()?m_target:position(bounds.center(),.7f);
    lightView.lookAt(lightTarget+lightDirection*float(span*2.3),lightTarget,{0,1,0});
    lightProject.ortho(float(-span),float(span),float(-span),float(span),float(span*.035),float(span*4.0));
    const auto lightSpace=lightProject*lightView;
    m_gl->glEnable(GL_DEPTH_TEST);
    m_gl->glEnable(GL_MULTISAMPLE);
    m_gl->glDisable(GL_CULL_FACE);
    m_gl->glDisable(GL_BLEND);
    if(!m_gl->array.isCreated() || !m_gl->carriedArray.isCreated() || !m_gl->gridArray.isCreated())return;
    m_gl->array.bind();
    if(!m_uploaded || m_carriedDirty)pruneTextures();
    if(m_carriedDirty){
        m_gl->carriedBuffer.bind();
        m_gl->carriedBuffer.allocate(m_carriedMesh.constData(),int(m_carriedMesh.size()*sizeof(Vertex)));
        m_gl->carriedBuffer.release();m_carriedDirty=false;
    }
    if (!m_uploaded) {
        m_gl->buffer.bind();
        m_gl->buffer.allocate(m_vertices.constData(),int(m_vertices.size()*sizeof(Vertex)));
        m_gl->buffer.release();
        m_uploaded=true;
    }
    const auto sectionPlane=editorClip();
    m_gl->glBindFramebuffer(GL_FRAMEBUFFER,m_gl->shadowFramebuffer);
    m_gl->glViewport(0,0,m_catalogueOnly?384:ShadowSide,m_catalogueOnly?384:ShadowSide);
    m_gl->glClear(GL_DEPTH_BUFFER_BIT);
    m_gl->depth.bind(); m_gl->depth.setUniformValue("lightSpace",lightSpace);
    m_gl->depth.setUniformValue("section",sectionPlane);
    m_gl->glEnable(GL_POLYGON_OFFSET_FILL);
    m_gl->glPolygonOffset(2.2f,4.0f);
    drawScene(true);
    m_gl->glDisable(GL_POLYGON_OFFSET_FILL);
    m_gl->depth.release();
    m_gl->glBindFramebuffer(GL_FRAMEBUFFER,defaultFramebufferObject());
    m_gl->glViewport(0,0,qRound(width()*devicePixelRatioF()),qRound(height()*devicePixelRatioF()));
    const auto sceneLighting=m_shading==ViewMode::Rendered;
    const auto materials=sceneLighting || m_shading==ViewMode::MaterialPreview;
    const auto liveLamps=showsFixtureLights(m_shading,m_document.plannerPlacement(),m_catalogueOnly);
    const auto wireframe=m_shading==ViewMode::Wireframe;
    const auto lighting=sceneLighting?room.value("lighting").toInt():0;
    auto background=materials?QColor("#353633"):QColor("#323940");
    const bool interior=sceneLighting && room.value("renderStyle").toString()=="interior";
    const auto environment=sceneLightPreset(lighting,interior);
    if(sceneLighting && lighting==2)background=QColor("#242938");
    if(interior) {
        const auto display=[](float v){return v<=.0031308f?12.92f*v:1.055f*std::pow(v,1.f/2.4f)-.055f;};
        background=QColor::fromRgbF(display(environment.backdrop.x()),display(environment.backdrop.y()),display(environment.backdrop.z()));
    }
    if(interior && room.contains("windowLook"))background=lighting==2?QColor("#24242d"):lighting==1?QColor("#807f7b"):QColor("#383837");
    // The neutral editing surface isn't part of the light rig. Leave
    // twilight, overcast and photo/render output entirely scene-driven.
    if(m_photoLight<0 && editor::graphite(palette()) && (!sceneLighting || lighting==0))
        background=QColor(editor::canvas);
    m_gl->glClearColor(background.redF(),background.greenF(),background.blueF(),1.0f);
    m_gl->glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);
    m_gl->mesh.bind();
    m_gl->mesh.setUniformValue("selectionLine",false);
    m_gl->mesh.setUniformValue("screenShift",QVector2D{});
    m_gl->mesh.setUniformValue("viewProjection",m_projection);
    m_gl->mesh.setUniformValue("section",sectionPlane);
    m_gl->mesh.setUniformValue("lightSpace",lightSpace);
    m_gl->mesh.setUniformValue("cameraPosition",m_eye);
    m_gl->mesh.setUniformValue("lightDirection",lightDirection);
    m_gl->mesh.setUniformValue("rendered",materials);
    m_gl->mesh.setUniformValue("cadStudioLighting",!sceneLighting);
    m_gl->mesh.setUniformValue("wireframe",wireframe);
    m_gl->mesh.setUniformValue("lighting",lighting);
    m_gl->mesh.setUniformValue("environmentKey",float(sceneLighting?environment.key:1.08));
    m_gl->mesh.setUniformValue("environmentAmbient",float(sceneLighting?environment.ambient:.46));
    m_gl->mesh.setUniformValue("interiorLighting",interior);
    m_gl->mesh.setUniformValue("handling",interior && m_document.plannerPlacement() &&
        (m_moving || m_turning || !m_carriedMesh.isEmpty() || m_orbit || m_panning));
    const auto look=interior?room.value("windowLook").toObject():QJsonObject{};
    QVector<WindowOpening> apertures;
    const auto emitters=look.isEmpty()?QVector<QVector4D>{}:windowEmitters(room,&apertures);
    QVector4D faces[8],edges[32];
    int crossbars=0;
    for(int i=0;i<apertures.size();++i){
        const auto &op=apertures[i];
        if(op.crossbar)crossbars|=1<<i;
        faces[i]={op.inward.x(),op.inward.z(),float(op.width*.5),float(op.height*.5)};
    }
    m_gl->mesh.setUniformValue("windowCrossbars",crossbars);
    m_gl->mesh.setUniformValue("parallelView",m_orthographic?(m_target-m_eye).normalized():QVector3D{});
    if(!apertures.isEmpty())m_gl->mesh.setUniformValueArray("windowFace",faces,int(apertures.size()));
    int edgeCount=0;
    if(!look.isEmpty())for(int i=0;i<shell.size() && edgeCount<32;++i){
        const auto a=shell[i],ab=shell[(i+1)%shell.size()]-a;
        if(ab.manhattanLength()>.0001)edges[edgeCount++]={float(a.x()),float(a.y()),float(ab.x()),float(ab.y())};
    }
    m_gl->mesh.setUniformValue("edgeCount",edgeCount);
    // The floor/contact loop still sees only the shell. Reuse the remaining
    // uniform budget to block window glints through partitions, including
    // the opening and swung door leaf. Complex plans retain the broad lobe.
    int blockers=edgeCount;
    bool full=shell.size()>32;
    auto addBlocker=[&](QPointF a,QPointF b){
        if(blockers>=32){full=true;return;}
        edges[blockers++]={float(a.x()),float(a.y()),float(b.x()-a.x()),float(b.y()-a.y())};
    };
    const auto partitions=room["partitions"].toArray();
    if(!apertures.isEmpty())for(int i=0;!full && i<partitions.size();++i){
        const int wall=int(shell.size())+i;
        const auto axis=wallAxis(room,wall);
        const auto door=partitions[i].toObject()["door"].toObject();
        if(door.isEmpty() || axis.length()<.001){addBlocker(axis.p1(),axis.p2());continue;}
        const auto mid=door["offset"].toDouble(),radius=door["width"].toDouble()*.5;
        addBlocker(axis.p1(),axis.pointAt((mid-radius)/axis.length()));
        addBlocker(axis.pointAt((mid+radius)/axis.length()),axis.p2());
        QPointF hinge;
        const auto tip=doorTip(room,{{wall,0,false},door},door["angle"].toDouble(),&hinge);
        addBlocker(hinge,tip);
    }
    m_gl->mesh.setUniformValue("blockerCount",full?-1:blockers);
    if(blockers)m_gl->mesh.setUniformValueArray("roomEdges",edges,blockers);
    m_gl->mesh.setUniformValue("halfShell",float(room["thickness"].toDouble()*.5));
    m_gl->mesh.setUniformValue("windowCount",int(emitters.size()));
    if(!emitters.isEmpty())m_gl->mesh.setUniformValueArray("windowLights",emitters.constData(),int(emitters.size()));
    // Keep the project EV within its validated range when gathering
    // emitters. The shot trim belongs to the camera, not the window rig.
    m_gl->mesh.setUniformValue("photoScale",float(std::exp2(m_photoLight>=0 && interior?m_photoTrim:0.)));
    m_gl->mesh.setUniformValue("windowExposure",look.isEmpty()?0.f:float(std::exp2(look["exposure"].toDouble())));
    m_gl->mesh.setUniformValue("lampGain",float(look["lamps"].toDouble(1)));
    if(!look.isEmpty()){
        m_gl->mesh.setUniformValue("environmentAmbient",float(environment.ambient*.62*look["sky"].toDouble(1)));
        m_gl->mesh.setUniformValue("environmentKey",float(environment.key*.72*look["sun"].toDouble(1)));
    }
    m_gl->mesh.setUniformValue("shadowRadius",float(!look.isEmpty()?std::clamp(look["softness"].toDouble(10.3)*.205,.4,6.):(sceneLighting?environment.sunAngle*10:1.5)));
    const auto light=sceneLighting?evaluateLightGraph(room):LightSettings{1,4700,{1,.97f,.91f}};
    m_gl->mesh.setUniformValue("keyGain",float(light.gain));
    m_gl->mesh.setUniformValue("keyTint",light.colour);
    QVector4D lamps[8],cones[8];QVector3D tints[8];
    for(auto &t:tints)t={1.f,.64f,.29f};
    int index=0;
    auto litObjects=m_document.objects();
    if(liveLamps)for(const auto &copy:m_rowCopies)litObjects.append(copy);
    if(liveLamps && !m_preview.isEmpty()){
        if(m_replacingId.isEmpty() && (!m_carriedMesh.isEmpty() || m_duplicate))litObjects.append(m_preview);
        else if(m_moving || !m_replacingId.isEmpty()){
            auto group=m_replacingId.isEmpty()?m_document.placementGroup(m_preview):m_replacementPoses;
            group.insert(m_replacingId.isEmpty()?m_grabbed:m_replacingId,m_preview);
            for(int i=0;i<litObjects.size();++i){
                const auto id=litObjects.at(i).toObject()["id"].toString();
                if(group.contains(id))litObjects.replace(i,group.value(id));
            }
        }
    }
    QVector4D contacts[32],contactFrames[32],mountOrigins[12],mountProfiles[12];
    int mountOwners[12]{};
    // Zero is unbound. Negative IDs address finished wall faces; positive
    // IDs are assigned only to objects that actually carry a light.
    QHash<QString,int> mountReceivers;
    int contactCount=0,mountCount=0;
    if(!look.isEmpty()){
        // Give the active preview first claim on bounded contact slots, then
        // the remainder of the scene, using the actual composited poses.
        const auto activeId=m_replacingId.isEmpty()?m_grabbed:m_replacingId;
        QHash<QString,QJsonObject> liveById;
        const auto loadOwners=[&]{
            if(!liveById.isEmpty())return;
            for(const auto &raw:litObjects){
                const auto object=raw.toObject();
                const auto id=object["id"].toString();
                // A duplicate appended later may still carry the source ID.
                // A caster mounted on the original belongs to the first pose.
                if(!liveById.contains(id))liveById.insert(id,object);
            }
        };
        const auto rotateXZ=[](QPointF p,double degrees){
            const auto a=qDegreesToRadians(degrees),c=std::cos(a),s=std::sin(a);
            return QPointF(p.x()*c+p.y()*s,p.y()*c-p.x()*s);
        };
        const auto addMount=[&](const QJsonObject &lamp){
            if(mountCount>=12 || !lamp["hung"].toBool() || !isLuminaire(lamp))return;
            QPointF at,normal;
            double y=lamp["y"].toDouble()+lamp["h"].toDouble()*.5,gap=.004;
            int owner=0;
            const auto anchor=lamp["wallAnchor"].toObject();
            if(!anchor.isEmpty()){
                const auto wall=anchor["wall"].toInt(-1);
                if(wall<0)return;
                const auto axis=wallAxis(room,wall);
                if(axis.isNull())return;
                const bool reverse=anchor["reverse"].toBool();
                normal=inwardNormal(room,wall)*(reverse?-1:1);
                at=axis.p1()+unit(axis.p2()-axis.p1())*anchor["at"].toDouble()+
                    normal*(room["thickness"].toDouble()*.5+walllayers::total(room,wall,!reverse));
                gap=anchor["gap"].toDouble(.004);owner=-1-wall;
            }else{
                const auto support=lamp["restsOn"].toObject();
                const auto face=support["face"].toObject();
                const auto hostId=support["id"].toString();
                if(face.isEmpty() || hostId.isEmpty())return;
                loadOwners();
                const auto host=liveById.value(hostId);
                if(host.isEmpty())return;
                owner=mountReceivers.value(hostId,0);
                if(!owner){owner=int(mountReceivers.size())+1;mountReceivers.insert(hostId,owner);}
                const auto a=host["angle"].toDouble();
                at=QPointF(host["x"].toDouble(),host["z"].toDouble())+rotateXZ(point(face["at"]),a);
                normal=rotateXZ(point(face["normal"]),a);
                y=host["y"].toDouble()+support["level"].toDouble()*host["h"].toDouble();
                gap=face["gap"].toDouble(.004);
            }
            if(length(normal)<.999 || !std::isfinite(gap) || gap<0. || gap>.025)return;
            const auto halfW=std::clamp(lamp["w"].toDouble()*.33,.022,.13);
            const auto halfH=std::clamp(lamp["h"].toDouble()*.29,.022,.11);
            mountOrigins[mountCount]={float(at.x()),float(y),float(at.y()),float(gap)};
            mountProfiles[mountCount]={float(normal.x()),float(normal.y()),float(halfW),float(halfH)};
            mountOwners[mountCount++]=owner;
        };
        const auto addContact=[&](const QJsonObject &object){
            addMount(object);
            if(contactCount>=32 || object.isEmpty() || !object["solid"].toBool(true) ||
               isCad(object) || object["hung"].toBool() || object["h"].toDouble()<.065)return;
            const auto y=object["y"].toDouble();
            const auto support=object["restsOn"].toObject();
            const bool elevated=y>.04;
            if(y<-.01 || (elevated && (support.value("id").toString().isEmpty() || support.contains("face"))))return;
            const auto w=object["w"].toDouble(),d=object["d"].toDouble();
            if(w<.045 || d<.045)return;
            const auto angle=qDegreesToRadians(object["angle"].toDouble());
            const auto spread=elevated?std::clamp(.20*std::min(w,d),.024,.080):.17;
            contacts[contactCount]={float(object["x"].toDouble()),float(object["z"].toDouble()),float(.43*w),float(.43*d)};
            contactFrames[contactCount++]={float(std::cos(angle)),float(-std::sin(angle)),float(elevated?y:0.),float(spread)};
        };
        const bool hasPreview=!m_preview.isEmpty() && (m_moving || !m_carriedMesh.isEmpty() || m_duplicate || !m_replacingId.isEmpty());
        if(hasPreview)addContact(m_preview);
        // For a duplicated slot, keep the original caster in the scene; the
        // final litObjects entry is the preview already considered above.
        const bool appended=hasPreview && m_replacingId.isEmpty() && (!m_carriedMesh.isEmpty() || m_duplicate);
        for(qsizetype i=0;i<litObjects.size() && (contactCount<32 || mountCount<12);++i){
            const auto object=litObjects.at(i).toObject();
            if(hasPreview && (appended?i==litObjects.size()-1:object["id"].toString()==activeId))continue;
            addContact(object);
        }
    }
    m_gl->mesh.setUniformValue("contactCount",contactCount);
    m_gl->mesh.setUniformValue("mountContactCount",mountCount);
    m_gl->mesh.setUniformValue("mountReceiver",0);
    if(mountCount){
        m_gl->mesh.setUniformValueArray("mountOrigin",mountOrigins,mountCount);
        m_gl->mesh.setUniformValueArray("mountProfile",mountProfiles,mountCount);
        m_gl->mesh.setUniformValueArray("mountOwners",mountOwners,mountCount);
    }
    if(contactCount){
        m_gl->mesh.setUniformValueArray("contactFootprint",contacts,contactCount);
        m_gl->mesh.setUniformValueArray("contactFrame",contactFrames,contactCount);
    }
    if(liveLamps){
        const auto all=lightInstances(litObjects,m_document.data()["motions"].toArray());
        const auto active=all.size()<=8 || m_photoLight>=0?QJsonObject{}:
            !m_preview.isEmpty()?m_preview:m_document.selectedObject();
        const auto lights=viewportLights(all,m_projection,m_eye,active);
        for(const auto &raw:lights){
            const auto item=raw.toObject();
            if (index>=8) break;
            if (isLuminaire(item) && item.value("on").toBool()) {
                if(item.contains("attachedLight") || item.contains("sourceTint") || item["lightProfile"]=="ember")tints[index]=emitterTint(item);
                const auto beam=emitterBeam(item);
                cones[index]=QVector4D(beam.axis,beam.radians>0?std::cos(beam.radians*.5f):-1.f);
                lamps[index++]=QVector4D(emitterPosition(item),float(emitterPower(item)*1.1));
            }
        }
    }
    m_gl->mesh.setUniformValue("lamps",index);
    if (index) {
        m_gl->mesh.setUniformValueArray("lampPositions",lamps,index);
        m_gl->mesh.setUniformValueArray("lampTints",tints,index);
        m_gl->mesh.setUniformValueArray("lampCones",cones,index);
    }
    m_gl->glActiveTexture(GL_TEXTURE0);
    m_gl->glBindTexture(GL_TEXTURE_2D,m_gl->shadowTexture);
    m_gl->mesh.setUniformValue("shadowDepth",0);
    m_gl->mesh.setUniformValue("baseColorTexture",1);
    const bool showSelection=m_photoLight<0 && !m_moving && !m_catalogueOnly && m_carriedMesh.isEmpty();
    const auto marked=showSelection?m_document.selection():QString{};
    const int markedWall=showSelection?m_document.selectedPartitionWall():-1;
    const bool highlight=!marked.isEmpty() || markedWall>=0;
    if (highlight) {
        m_gl->glEnable(GL_STENCIL_TEST);
        m_gl->glStencilMask(0xff);
        m_gl->glStencilOp(GL_KEEP,GL_KEEP,GL_REPLACE);
    }
    if (wireframe) m_gl->glPolygonMode(GL_FRONT_AND_BACK,GL_LINE);
    drawScene(false,marked,mountCount?&mountReceivers:nullptr,markedWall);
    if (highlight) drawSelectionOutline(marked,markedWall);
    if (wireframe) m_gl->glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
    m_gl->mesh.release();
    m_gl->array.release();
    if(m_showGrid && m_photoLight<0)drawGrid();
    m_gl->glDisable(GL_DEPTH_TEST);
    // A child update() scheduled from paintGL uses the previous projection
    // until the next backing-store pass. Finish all camera-dependent ink now.
    if(m_photoLight<0 && !m_catalogueOnly){
        // QWidget::grab can redirect a widget painter. Use the current GL
        // target directly so grabs and live frames contain identical ink.
        QOpenGLPaintDevice target(size()*devicePixelRatioF());
        target.setDevicePixelRatio(devicePixelRatioF());
        QPainter overlay(&target);
        overlay.setFont(font());
        overlay.setRenderHint(QPainter::Antialiasing);
        overlay.save();
        paintSelection(overlay);
        overlay.restore();
        if(!m_navigation->isHidden())m_navigation->paintCompass(overlay);
    }
    m_cpuPaintMs=double(timer.nsecsElapsed())/1.0e6;
}
void Viewport::drawGrid() {
    QVector<float> lines;const auto bounds=outline(m_document.room()).boundingRect();
    const float extent=std::min(100.,std::max(5.,sceneSpan()*1.4));
    const bool finished=m_shading==ViewMode::MaterialPreview || m_shading==ViewMode::Rendered;
    const float step=extent>20?1.f:(finished && !bounds.isEmpty()?.5f:.1f);
    const float cx=std::floor(bounds.center().x()),cz=std::floor(bounds.center().y());
    const auto level=m_document.constructionElevation();
    // Keep the floor opaque in shaded rooms. A deliberately raised work plane
    // is still visible, as are the fine grid and axes used in Solid/Wireframe.
    const bool underFloor=finished && !bounds.isEmpty() && std::abs(level)<.0001;
    const float y=underFloor?-.005f:float(level+.003);
    auto segment=[&](float x,float z,float xx,float zz,QVector4D c){for(auto p:{QVector3D(x,y,z),QVector3D(xx,y,zz)})lines<<p.x()<<p.y()<<p.z()<<c.x()<<c.y()<<c.z()<<c.w();};
    const int n=int(std::ceil(extent/step));
    if(std::abs(viewDirection().y())>.02f)for(int i=-n;i<=n;++i) {
        const float v=i*step;const bool major=std::abs(v-std::round(v))<.001f;
        const float opacity=underFloor?(major?.21f:.075f):(major?.37f:.14f);
        const QVector4D colour(.63f,.66f,.69f,opacity);
        segment(cx+v,cz-extent,cx+v,cz+extent,colour);segment(cx-extent,cz+v,cx+extent,cz+v,colour);
    }
    const float alpha=underFloor?.5f:.8f;
    segment(cx-extent,0,cx+extent,0,{.78f,.28f,.31f,alpha});
    segment(0,cz-extent,0,cz+extent,{.3f,.48f,.77f,alpha});
    m_gl->grid.bind();m_gl->grid.setUniformValue("vp",m_projection);
    m_gl->gridArray.bind();m_gl->gridBuffer.bind();m_gl->gridBuffer.allocate(lines.constData(),lines.size()*sizeof(float));
    m_gl->glEnable(GL_BLEND);m_gl->glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);m_gl->glDepthMask(GL_FALSE);
    m_gl->glDrawArrays(GL_LINES,0,lines.size()/7);m_gl->glDepthMask(GL_TRUE);m_gl->glDisable(GL_BLEND);
    m_gl->gridArray.release();m_gl->gridBuffer.release();m_gl->grid.release();
}
QPointF Viewport::project(QVector3D v) const {
    const auto clip=m_projection*QVector4D(v,1.0f);
    if (clip.w()<=.0001f) return QPointF(-100000,-100000);
    return {(clip.x()/clip.w()*.5+.5)*width(),(.5-clip.y()/clip.w()*.5)*height()};
}
#include "move_handles.inc"
#include "turn_tool.inc"
QRectF Viewport::lightBadge() const {
    if(!m_flash.isValid() || m_flash.elapsed()>=1200 || !m_document.plannerPlacement() || m_moving)return {};
    const auto clip=m_projection*m_flashAt;
    if(clip.w()<=.0001f || std::abs(clip.z())>clip.w())return {};
    const QPointF at((clip.x()/clip.w()*.5+.5)*width(),(.5-clip.y()/clip.w()*.5)*height());
    if(!QRectF(rect()).contains(at))return {};
    QRectF badge(0,0,26,26);
    badge.moveCenter({std::clamp(at.x(),14.,std::max(14.,width()-14.)),at.y()<44?at.y()+29:at.y()-29});
    return badge;
}
void Viewport::paintSelection(QPainter &painter) {
    if(!m_rowCopies.isEmpty())paintRowGuide(painter);
    if(handlesAvailable())MoveHandles(*this,handlePivot()).paint(painter,m_handle);
    paintDial(painter);if(m_turning)return;
    if(m_wallMode==Section && m_showCutHandles)paintSection(painter);
    if(const auto badge=lightBadge();!badge.isEmpty()){
        painter.save();painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(badge.center());
        const auto ink=m_flashOn?QColor("#574325"):QColor("#e0e0de");
        painter.setBrush(m_flashOn?QColor(255,229,169,246):QColor(62,63,64,230));
        painter.setPen(QPen(QColor(25,25,25,90),1));
        painter.drawEllipse(QPointF(),12.5,12.5);
        painter.setPen(QPen(ink,1.55,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        QPainterPath bulb;
        bulb.moveTo(-2.5,4);bulb.cubicTo(-2.5,1,-5,1,-5,-2);
        bulb.cubicTo(-5,-8.6,5,-8.6,5,-2);
        bulb.cubicTo(5,1,2.5,1,2.5,4);bulb.closeSubpath();
        painter.drawPath(bulb);painter.drawLine(QPointF(-1.5,6.6),QPointF(1.5,6.6));
        if(!m_flashOn)painter.drawLine(QPointF(-6.7,-6.7),QPointF(6.7,6.7));
        painter.restore();
    }
    if(m_mountGuide)paintMountGuide(painter,!m_preview.isEmpty() && m_document.canPlace(m_preview));
    if (m_preview.isEmpty() && m_strokePreview.isEmpty()) return;
    painter.setRenderHint(QPainter::Antialiasing,true);
    if (!m_strokePreview.isEmpty()) {
        painter.setPen(QPen(m_paintColor,2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        painter.drawPath(m_strokePreview);
    }
    auto stroke=[&](const QJsonObject &item,QColor tint,bool dashed) {
        if (item.isEmpty()) return;
        QPolygonF path;
        for (const auto &corner : footprint(item,.012))
            path.append(project(position(corner,float(item.value("y").toDouble()+.018))));
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(tint,1.6,dashed?Qt::DashLine:Qt::SolidLine));
        painter.drawPolygon(path);
    };
    const bool canDrop=(!m_replacingId.isEmpty() && !m_preview.isEmpty()) || m_document.canPlace(m_preview);
    const auto support=m_preview.value("restsOn").toObject()["id"].toString();
    if(!m_mountGuide && !support.isEmpty())for(const auto &raw:m_document.objects())if(raw.toObject()["id"]==support){
        auto deck=raw.toObject();
        deck["y"]=m_preview.value("y").toDouble()-.016;
        stroke(deck,canDrop?QColor(241,208,136,210):QColor("#ee866f"),false);
        break;
    }
    if(!m_preview.isEmpty()) {
        const float x=m_preview["x"].toDouble(),y=m_preview["y"].toDouble(),z=m_preview["z"].toDouble();
        const float h=m_preview["h"].toDouble();
        const auto tint=canDrop?QColor("#a8ceaa"):QColor("#ee866f");
        QPolygonF upper,lower;
        QPointF anchor;
        double base=y;
        if(const auto roll=wallRoll(m_preview);roll!=0.) {
            // footprint() is the conservative plan envelope. Its extrusion is
            // not the tilted item: project the same local box as drawScene.
            const float w=m_preview["w"].toDouble()*.5,d=m_preview["d"].toDouble()*.5;
            QMatrix4x4 frame;
            frame.translate(x,y+h*.5f,z);
            frame.rotate(float(m_preview["angle"].toDouble()),0,1,0);
            frame.rotate(float(roll),0,0,1);
            for(const auto &corner:{QVector3D(-w,0,-d),QVector3D(w,0,-d),QVector3D(w,0,d),QVector3D(-w,0,d)}){
                upper<<project(frame.map(corner+QVector3D(0,h*.5f,0)));
                lower<<project(frame.map(corner-QVector3D(0,h*.5f,0)));
            }
            anchor=project({x,y+h*.5f,z});
            base=wallBase(m_preview,wallSpan(m_preview).height());
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(tint,1.6,Qt::DashLine));
            painter.drawPolygon(lower);
        }else{
            stroke(m_preview,tint,true);
            for(const auto &corner:footprint(m_preview)){
                upper<<project(position(corner,y+h));lower<<project(position(corner,y));
            }
            anchor=project({x,y+.006f,z});
        }
        painter.setPen(QPen(canDrop?QColor("#9bcfc4"):QColor("#ee866f"),1.2));
        for(qsizetype i=0;i<lower.size();++i)painter.drawLine(lower[i],upper[i]);
        painter.drawPolygon(upper);
        if(!m_mountGuide){painter.setBrush(QColor("#b1ddd2"));painter.drawEllipse(anchor,3,3);}
        QString label=m_supportName.isEmpty()?tr("Move"):m_supportName;
        if(m_duplicate)label=tr("Copy   ")+label;
        if(m_handle>=3)label+=" "+QStringList{"YZ","XZ","XY"}.at(m_handle-3);
        if(m_moveAxis>=0)label+=QString(" %1").arg(QString("XYZ")[m_moveAxis]);
        if(m_mountGuide){
            label+=tr(", %1 mm").arg(qRound(m_mountGuide->pin.y()*1000));
            label+=tr("    Gap %1 mm").arg(previewGap()*1000,0,'f',1);
        }else label+=tr(", %1 mm").arg(qRound(base*1000));
        if(m_quarterTurn)label=tr("Turn 90°    Enter / Esc");
        else if(!m_surfaceMove && m_document.plannerPlacement() && !m_grabbed.isEmpty() && m_moveAxis<0 && !isCad(m_preview) && !m_preview.value("hung").toBool() && m_wheelRotate)
            label+=tr("    %1°").arg(m_preview["angle"].toDouble(),0,'f',1);
        // Gestures belong in Help, not over the item being placed. Prefer
        // a clear strip below the entire projected footprint or above it.
        const auto metrics=painter.fontMetrics();
        label=metrics.elidedText(label,Qt::ElideMiddle,std::max(0,width()-32));
        const auto bounds=lower.boundingRect().united(upper.boundingRect());
        QRectF at(0,0,metrics.horizontalAdvance(label)+12,metrics.height()+6);
        const auto last=std::max(42.,height()-at.height()-74.);
        const auto below=bounds.bottom()+10.,above=bounds.top()-at.height()-10.;
        at.moveTop(std::clamp(below<=last || above<42. ? below : above,42.,last));
        at.moveLeft(std::clamp(anchor.x()-at.width()*.5,8.,std::max(8.,width()-at.width()-8.)));
        painter.save();
        painter.setPen(QPen(canDrop?QColor("#c1ad8d"):QColor("#ff866b"),1));
        painter.setBrush(QColor(32,32,32,238));painter.setRenderHint(QPainter::Antialiasing);
        painter.drawRoundedRect(at.adjusted(-3,-2,3,2),6,6);
        painter.setPen(QColor("#fff4e4"));painter.drawText(at,Qt::AlignCenter,label);
        painter.restore();
    }

}
std::optional<Viewport::Ray> Viewport::rayAt(QPointF screen) const {
    bool good=false;
    const auto inverse=m_projection.inverted(&good);
    if (!good || width()==0 || height()==0 || !m_ready) return {};
    const auto x=float(screen.x()/width()*2.0-1.0),y=float(1.0-screen.y()/height()*2.0);
    const auto near=(inverse*QVector4D(x,y,-1,1)).toVector3DAffine();
    const auto far=(inverse*QVector4D(x,y,1,1)).toVector3DAffine();
    return Ray{near,(far-near).normalized()};
}
std::optional<QPointF> Viewport::floorPoint(QPointF screen,float level) const {
    const auto ray=rayAt(screen);
    if (!ray || std::abs(ray->direction.y())<.0001f) return {};
    const auto t=(level-ray->origin.y())/ray->direction.y();
    if (t<0) return {};
    const auto point=ray->origin+ray->direction*t;
    return QPointF(point.x(),point.z());
}
std::optional<Viewport::SurfaceHit> Viewport::pick(QPointF screen,const QString &ignore,PickLayer layer) const {
    const auto ray=rayAt(screen);
    if (!ray) return {};
    const auto [origin, direction]=*ray;
    auto closest=std::numeric_limits<float>::infinity();
    std::optional<SurfaceHit> result;
    const auto clip=editorClip();
    auto hitsBounds=[&](const Batch &batch) {
        float low=0, high=closest;
        for (int axis=0;axis<3;++axis) {
            float a=batch.minimum[axis]-.0001f, b=batch.maximum[axis]+.0001f;
            if (std::abs(direction[axis])<1e-7f) {
                if (origin[axis]<a || origin[axis]>b) return false;
                continue;
            }
            a=(a-origin[axis])/direction[axis]; b=(b-origin[axis])/direction[axis];
            if (a>b) std::swap(a,b);
            low=std::max(low,a); high=std::min(high,b);
        }
        return high>=low;
    };
    auto pointOf=[](const Vertex &v) { return QVector3D(v.x,v.y,v.z); };
    QSet<QString> exclude;
    if(!ignore.isEmpty()){
        exclude.insert(ignore);
        if(m_document.plannerPlacement()){
            const auto list=m_document.objects();
            qsizetype previous=0;
            while(previous!=exclude.size()){
                previous=exclude.size();
                for(const auto &raw:list){
                    const auto item=raw.toObject();
                    if(exclude.contains(item["restsOn"].toObject()["id"].toString()))exclude.insert(item["id"].toString());
                }
            }
        }
    }
    for (const auto &batch : m_batches) {
        const bool wall=batch.paintWall>=0 || batch.door;
        if((layer==PickLayer::BehindWalls && wall) || (layer==PickLayer::Walls && !wall))continue;
        if (!batch.count || exclude.contains(batch.object) || editorHidden(batch) || !hitsBounds(batch)) continue;
        for (int i=batch.first;i<batch.first+batch.count;i+=3) {
            const auto a=pointOf(m_vertices[i]);
            const auto side=pointOf(m_vertices[i+1])-a, edge=pointOf(m_vertices[i+2])-a;
            const auto crossRay=QVector3D::crossProduct(direction,edge);
            const auto determinant=QVector3D::dotProduct(side,crossRay);
            if (std::abs(determinant)<1e-8f) continue;
            const auto relative=origin-a;
            const auto u=QVector3D::dotProduct(relative,crossRay)/determinant;
            if (u<0 || u>1) continue;
            const auto crossOrigin=QVector3D::crossProduct(relative,side);
            const auto v=QVector3D::dotProduct(direction,crossOrigin)/determinant;
            if (v<0 || u+v>1) continue;
            const auto t=QVector3D::dotProduct(edge,crossOrigin)/determinant;
            if (t>0 && t<closest && QVector3D::dotProduct(clip.toVector3D(),origin+direction*t)<=clip.w()) {
                closest=t;
                result=SurfaceHit{&batch,i,origin+direction*t};
            }
        }
    }
    return result;
}
#include "wall_canvas.inc"
static QString paintKeyHint(QWidget *view) {
    auto *a=view->window()->findChild<QAction *>("open-wall-palette");
    const auto key=a?kriv::shortcutText(a->shortcut()):QString();
    return key.isEmpty()?Viewport::tr("Double-click for the palette."):Viewport::tr("Hold %1 for brushes. Double-click to keep the palette open.").arg(key);
}
void Viewport::setWallPainting(bool enabled) {
    if (enabled && m_document.selectedPartitionWall()>=0) m_document.select({});
    if(!enabled){cancelDot();if(auto *c=findChild<QWidget *>("wall-canvas"))c->close();}
    clearGesture();
    m_wallPainting=enabled;
    if (!enabled && m_wallPalette) m_wallPalette->hide();
    if(enabled)setFocus();
    refreshPaintHint();
}
void Viewport::refreshPaintHint() {
    if(!m_wallPainting){emit paintHint({});return;}
    const bool active=m_wallFace.wall>=0 && !wallPaintLocator(m_document.room(),m_wallFace).isEmpty();
    const auto target=active ? tr("Wall %1, side %2").arg(m_wallFace.wall+1).arg(m_wallFace.side==1?"A":"B")
                             : tr("Select a wall side, then drag to paint.");
    emit paintHint(target+"   "+paintKeyHint(this));
}
// Colour swatches and preset controls are native Qt widgets.
class PaletteSwatch final : public QAbstractButton {
public:
    explicit PaletteSwatch(QWidget *parent):QAbstractButton(parent){setAttribute(Qt::WA_Hover);setFocusPolicy(Qt::StrongFocus);}
protected:
    bool hitButton(const QPoint &at) const override {const auto delta=QPointF(at)-QRectF(rect()).center();return delta.x()*delta.x()+delta.y()*delta.y()<=width()*height()*.25;}
    void enterEvent(QEnterEvent *event) override {QAbstractButton::enterEvent(event);update();}
    void leaveEvent(QEvent *event) override {QAbstractButton::leaveEvent(event);update();}
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setBrush(palette().color(QPalette::Window));
        p.setPen(QPen(palette().color(underMouse()||hasFocus()?QPalette::Highlight:QPalette::Mid),hasFocus()?3:2));
        p.drawEllipse(QRectF(rect()).adjusted(2,2,-2,-2));
    }
};
// The popup owns placement, shortcuts and numeric wall settings. Krita's
// shared component owns layout, painting and input for the preset ring.
class RadialPalette final : public QFrame {
    QGraphicsOpacityEffect *fade=new QGraphicsOpacityEffect(this);
    QPropertyAnimation reveal{fade,"opacity"};
    void showEvent(QShowEvent *e) override {
        QFrame::showEvent(e);
        reveal.stop();
        if(qApp->property("krivReduceMotion").toBool() ||
           style()->styleHint(QStyle::SH_Widget_Animation_Duration,nullptr,this)==0) {
            fade->setEnabled(false);return;
        }
        fade->setEnabled(true);
        reveal.start();
    }
public:
    KisPopupPalette *ring;
    QWidget *footer;
    void wheelEvent(QWheelEvent *event) override {
        const int dir=event->angleDelta().y()>0?1:-1;
        if(event->modifiers()&Qt::ControlModifier) {
            if(auto *size=findChild<QDoubleSpinBox *>("wall-brush-size"))size->setValue(size->value()+dir*5);
        }else if(auto *action=findChild<QAction *>("wall-brush-"+QString::number((qMax(0,ring->activePreset())-dir+5)%5)))action->trigger();
        event->accept();
    }
    explicit RadialPalette(QWidget *parent):QFrame(parent,Qt::Popup) {
        // Fade the selector and the controls together without changing their
        // layout or relying on compositor support for window opacity.
        setAttribute(Qt::WA_TranslucentBackground);
        setGraphicsEffect(fade);
        reveal.setStartValue(.12);reveal.setEndValue(1.);
        reveal.setDuration(110);reveal.setEasingCurve(QEasingCurve::OutCubic);
        connect(&reveal,&QPropertyAnimation::finished,this,[this]{fade->setEnabled(false);});
        ring=new KisPopupPalette(this);
        ring->setObjectName("krita-preset-ring");
        footer=new CanvasStrip(this);
        footer->setObjectName("wall-palette-controls");
        setFocusProxy(ring);
    }
    void arrange() {
        // Keep the real Krita selector centred at the pointer. Size the
        // separate command strip for translated controls, not painted slots.
        footer->layout()->activate();
        const int w=qMax(ring->width(),footer->minimumSizeHint().width());
        ring->move((w-ring->width())/2,0);
        footer->setGeometry(0,ring->height()+2,w,footer->sizeHint().height());
        setFixedSize(w,footer->geometry().bottom()+1);
        setMask(QRegion(ring->geometry(),QRegion::Ellipse).united(
            editor::popupShape(footer->size(),CanvasStrip::Radius).translated(footer->pos())));
    }
};

QWidget *Viewport::createWallPresets(QWidget *parent) {
    ensureWallPalette();
    auto *panel=new QWidget(parent);
    panel->setObjectName("wall-brush-presets");
    auto *grid=new QGridLayout(panel);
    grid->setContentsMargins(2,1,2,2);
    grid->setSpacing(2);
    panel->setAccessibleName(tr("Brush presets"));
    for(int i=0;i<5;++i) {
        auto *source=m_wallPalette->findChild<QAction *>("wall-brush-"+QString::number(i));
        auto *tile=new QToolButton(panel);
        tile->setObjectName("brush-tile-"+QString::number(i));
        tile->setAccessibleName(source->text());
        tile->setToolTip(source->toolTip());
        tile->setIcon(source->icon());
        tile->setFixedSize(28,28);
        tile->setIconSize({22,22});
        tile->setCheckable(true);
        tile->setChecked(source->isChecked());
        // The ring owns the preset and observes manual numeric overrides.
        connect(tile,&QToolButton::clicked,source,&QAction::trigger);
        connect(source,&QAction::toggled,tile,&QToolButton::setChecked);
        grid->addWidget(tile,i,0,Qt::AlignHCenter);
    }
    return panel;
}

void Viewport::ensureWallPalette() {
    if (!m_wallPalette) {
        auto *popup=new RadialPalette(this);
        popup->setObjectName("wall-palette");

        auto *ring=popup->ring;
        ring->setAccessibleName(tr("Brush presets"));
        auto *controls=popup->footer;
        auto *grid=new QGridLayout(controls);
        grid->setContentsMargins(8,5,8,7);grid->setHorizontalSpacing(5);grid->setVerticalSpacing(2);
        auto *swatchRow=new QHBoxLayout;swatchRow->setSpacing(3);
        grid->addLayout(swatchRow,0,0,1,3);
        auto *target=new QLabel(controls);
        target->setObjectName("wall-palette-target");
        target->setAlignment(Qt::AlignVCenter|Qt::AlignLeft);swatchRow->addWidget(target,1);
        auto *selector=new KoTriangleColorSelector(ring);
        selector->setObjectName("wall-colour-triangle");
        selector->setGeometry(ring->selectorRect());
        selector->setPalette(ring->palette());
        selector->setColor(m_paintColor);

        connect(selector,&KoTriangleColorSelector::colorChanged,this,[this](const QColor &color) {
            m_paintColor=color;
        });
        auto *size=new QDoubleSpinBox(controls);
        size->setObjectName("wall-brush-size");
        size->setRange(10,500);
        size->setDecimals(0);
        size->setSuffix(tr(" mm"));
        size->setValue(m_brushDiameter*1000);
        connect(size,&QDoubleSpinBox::valueChanged,this,[this](double mm) { m_brushDiameter=mm/1000; });
        auto *sizeLabel=new QLabel(tr("Size"),controls);sizeLabel->setBuddy(size);
        grid->addWidget(sizeLabel,1,0);grid->addWidget(size,2,0);
        size->setAccessibleName(tr("Brush size"));
        auto *opacity=new QDoubleSpinBox(controls);
        opacity->setObjectName("wall-brush-opacity");
        opacity->setDecimals(0);
        opacity->setRange(1,100);
        opacity->setSuffix("%");
        opacity->setValue(m_brushOpacity*100);
        connect(opacity,&QDoubleSpinBox::valueChanged,this,[this](double value) { m_brushOpacity=value/100; });
        auto *opacityLabel=new QLabel(tr("Opacity"),controls);opacityLabel->setBuddy(opacity);
        grid->addWidget(opacityLabel,1,1);grid->addWidget(opacity,2,1);
        opacity->setAccessibleName(tr("Opacity"));
        // These are physical wall presets. Only the PNG previews come from
        // Krita. No brush engine, tablet dynamics or texture data is loaded.
        struct WallPreset { int mm, percent; };
        constexpr WallPreset presets[]={{28,100},{28,35},{80,100},{140,45},{10,100}};
        QList<QImage> images;
        QStringList names;
        QList<QAction *> actions;
        for(int i=0;i<5;++i) {
            const auto preset=presets[i];
            auto *button=new QAction(popup);
            actions.append(button);
            button->setObjectName("wall-brush-"+QString::number(i));
            images.append(QImage(QString(":/assets/icons/krita/wall-%1.png").arg(i)));
            button->setIcon(QIcon(QPixmap::fromImage(images.last())));
            button->setCheckable(true);
            button->setText(tr("Brush size")+" "+QString::number(preset.mm)+tr(" mm")+
                                      "   "+tr("Opacity")+" "+QString::number(preset.percent)+"%");
            names.append(button->text());
            connect(button,&QAction::triggered,popup,[=] {
                size->setValue(preset.mm);
                opacity->setValue(preset.percent);
                button->setChecked(true);
            });
        }
        ring->setPresets(images,names);
        connect(ring,&KisPopupPalette::sigChangeActivePaintop,popup,[actions](int i) {
            if(i>=0 && i<actions.size())actions.at(i)->trigger();
        });
        auto sync=[size,opacity,actions,ring,presets] {
            int active=-1;
            for(int i=0;i<actions.size();++i) {
                const bool matches=size->value()==presets[i].mm && opacity->value()==presets[i].percent;
                actions[i]->setChecked(matches);
                if(matches)active=i;
            }
            ring->setActivePreset(active);
        };
        connect(size,&QDoubleSpinBox::valueChanged,popup,sync);
        connect(opacity,&QDoubleSpinBox::valueChanged,popup,sync);
        sync();
        auto *fill=new QPushButton(tr("Fill side"),controls);
        fill->setIcon(kritaToolIcon("krita_tool_color_fill"));
        fill->setObjectName("fill-wall-side");
        connect(fill,&QPushButton::clicked,this,[this,popup] {
            QString error;
            if (!m_document.setWallFill(m_wallFace,m_paintColor,&error)) { emit notice(error); return; }
            popup->close();
            QTimer::singleShot(0,this,[this] {
                if (m_wallPainting && isVisible()) {
                    window()->activateWindow();
                    if(auto *c=findChild<QWidget *>("wall-canvas"))c->setFocus(Qt::ShortcutFocusReason);
                    else setFocus(Qt::ShortcutFocusReason);
                }
            });
        });
        grid->addWidget(fill,2,2);
        for(int i=0;i<3;++i)grid->setColumnStretch(i,i==2?5:4);
        fill->setMinimumHeight(23);size->setMinimumHeight(23);opacity->setMinimumHeight(23);
        const QStringList swatches={"#e2dfd6","#8b9995","#607d87","#c18d72","#b8a58b","#424548"};
        for(int i=0;i<swatches.size();++i) {
            auto *b=new PaletteSwatch(controls);const auto colour=swatches[i];
            b->setAccessibleName(tr("Set brush colour %1").arg(colour));b->setToolTip(colour);
            b->setObjectName("wall-preset-"+QString::number(i));
            b->setFixedSize(24,24);swatchRow->addWidget(b);
            auto swatchPalette=b->palette();swatchPalette.setColor(QPalette::Window,QColor(colour));swatchPalette.setColor(QPalette::Mid,QColor(colour).darker(115));b->setPalette(swatchPalette);
            connect(b,&QAbstractButton::clicked,this,[this,selector,colour]{m_paintColor=QColor(colour);selector->setColor(m_paintColor);});
        }
        m_wallPalette=popup;
    }
}
void Viewport::showWallPalette(RadialHold *hold) {
    const auto mouse=hold?hold->anchor():QCursor::pos();
    paletteAt(rect().contains(mapFromGlobal(mouse))?mouse:mapToGlobal(rect().center()));
    if(hold && m_wallPalette && m_wallPalette->isVisible()) {
        auto *popup=static_cast<RadialPalette *>(m_wallPalette);
        hold->shown(popup,[popup](bool select) {
            if(select) {
                auto *ring=popup->ring;
                const int brush=ring->findPresetSlot(ring->mapFromGlobal(QCursor::pos()));
                if(brush>=0)if(auto *action=popup->findChild<QAction *>("wall-brush-"+QString::number(brush)))
                    action->trigger();
            }
            popup->close();
        });
    }
}
void Viewport::paletteAt(QPoint cursor) {
    if (!m_wallPainting || !isVisible()) return;
    ensureWallPalette();
    const auto wall=m_wallFace.wall;
    m_wallPalette->findChild<QPushButton *>("fill-wall-side")->setEnabled(wall>=0);
    m_wallPalette->findChild<QLabel *>("wall-palette-target")->setText(wall<0?tr("Select a wall side"):
        tr("Wall %1, side %2").arg(wall+1).arg(m_wallFace.side==1?"A":"B"));

    auto *palette=static_cast<RadialPalette *>(m_wallPalette);
    palette->ensurePolished();palette->arrange();
    const auto *targetScreen=QGuiApplication::screenAt(cursor);
    const auto area=(targetScreen?targetScreen:screen())->availableGeometry();
    const auto w=m_wallPalette->width(),h=m_wallPalette->height();
    m_wallPalette->move(qBound(area.left(),cursor.x()-w/2,qMax(area.left(),area.right()-w+1)),
                        qBound(area.top(),cursor.y()-palette->ring->height()/2,qMax(area.top(),area.bottom()-h+1)));
    m_wallPalette->show();
}
void Viewport::sampleWallStroke(QPointF screen) {
    if (m_stroke.size()>=4095) return;
    const auto hit=pick(screen);
    if (!hit || hit->batch->paintWall!=m_wallFace.wall ||
        hit->batch->paintSides.value(hit->triangle)!=m_wallFace.side) {
        m_breakStroke=true;
        return;
    }
    const auto &axis=hit->batch->wall;
    const auto direction=unit(axis.p2()-axis.p1());
    const auto along=QPointF::dotProduct(QPointF(hit->point.x(),hit->point.z())-axis.p1(),direction);
    const auto sample=QJsonArray{along,hit->point.y()};
    if (!m_breakStroke && !m_stroke.isEmpty() && m_stroke.last()==sample) return;
    if (m_breakStroke || m_stroke.isEmpty()) {
        if (!m_stroke.isEmpty()) m_stroke.append(QJsonValue(QJsonValue::Null));
        m_strokePreview.moveTo(screen);
        m_strokePreview.lineTo(screen+QPointF(.01,0));
    } else m_strokePreview.lineTo(screen);
    m_stroke.append(sample);
    m_breakStroke=false;
    update();
}
bool Viewport::directLight(const QString &id) const {
    return m_document.plannerPlacement() && m_document.lightState(id).has_value();
}
void Viewport::mouseDoubleClickEvent(QMouseEvent *e) {
    if(flyCameraActive()){e->accept();return;}
    if(m_wallPainting && e->button()==Qt::LeftButton){
        cancelDot();clearGesture();paletteAt(e->globalPosition().toPoint());e->accept();return;
    }
    if (!m_wallPainting && e->button()==Qt::LeftButton) {
        const auto hit=pick(e->position());
        const QString target=hit?hit->batch->object:QString{};
        if(directLight(target)) {mousePressEvent(e);e->accept();return;}
        if (!m_document.lightState(target).has_value() && m_document.toggleMotion(target)) {
            clearGesture();
            e->accept();
            return;
        }
    }
    QOpenGLWidget::mouseDoubleClickEvent(e);
}
#include "viewport_surfaces.inc"
void Viewport::startMove(int axis) {
    if(m_document.selectedObject().isEmpty())return;
    clearGesture();m_modalMove=true;m_moveAxis=axis;m_grabOriginal=m_document.selectedObject();m_grabbed=m_document.selection();
    m_press=m_last=mapFromGlobal(QCursor::pos());
    m_grabPoint={float(m_grabOriginal["x"].toDouble()),float(m_grabOriginal["y"].toDouble()),float(m_grabOriginal["z"].toDouble())};
    if(const auto ray=rayAt(m_press)) {
        const auto normal=(m_eye-m_target).normalized();const auto denom=QVector3D::dotProduct(ray->direction,normal);
        if(std::abs(denom)>.0001f)m_grabPoint=ray->origin+ray->direction*(QVector3D::dotProduct(m_grabPoint-ray->origin,normal)/denom);
    }
    m_preview=m_grabOriginal;setFocus();setCursor(Qt::SizeAllCursor);update();
}
bool Viewport::wheelFurniture() const {
    const auto o=m_document.selectedObject();
    const auto mount=placementHint(o);
    return !o.isEmpty() && !isCad(o) && !o["hung"].toBool() && mount!="wall" && mount!="ceiling";
}
void Viewport::startFurniturePreview(bool quarter) {
    if(!wheelFurniture())return;
    startMove();m_quarterTurn=quarter;m_surfaceMove=!quarter;
    if(quarter) {
        m_moving=true;
        m_preview["angle"]=std::remainder(m_grabOriginal["angle"].toDouble()+90.,360.);
        m_supportName=tr("Quarter turn");
        emit notice(tr("Click or press Enter to turn 90°. Esc cancels."));
    }else{
        m_preview={};emit notice(tr("Point at the floor or a horizontal surface."));
    }
    update();
}
void Viewport::startDuplicate() {
    const auto item=m_document.selectedObject();
    bool linked=false;
    for(const auto raw:m_document.data()["motions"].toArray()){
        const auto m=raw.toObject();
        if(m["id"]==item["id"] || m["parentId"]==item["id"] || m["requires"]==item["id"])linked=true;
    }
    if(item.isEmpty() || isCad(item) || linked || item["hung"].toBool()){
        emit notice(tr("Select a freestanding, unlinked furniture item to duplicate."));return;
    }
    startMove();
    // Empty ID makes collision and support include the source. Document::place
    // creates a fresh identity only on confirmation and reuses the GLB payload.
    m_grabOriginal["id"]="";m_preview={};m_duplicate=true;
    emit notice(tr("Move the copy, click to place or press Esc to cancel."));
}
void Viewport::commitMove() {
    const auto candidate=m_preview;
    const bool duplicate=m_duplicate;
    if(duplicate){
        QString error;
        if(candidate.isEmpty() || !m_document.canPlace(candidate,&error)){
            emit notice(error.isEmpty()?tr("Move the copy, click to place or press Esc to cancel."):error);
            return;
        }
        clearGesture();
        if(!m_document.place(candidate))emit notice(tr("Cannot place another object."));
        return;
    }
    const bool wallTurn=m_turning && m_document.plannerPlacement() && wallTurnEnabled(candidate);
    clearGesture();
    if(candidate.isEmpty())return;
    QString error;
    if(!m_document.canPlace(candidate,&error)){
        // Retire this wall-contact warning on the next gesture, not a timer
        // later over an already valid turn. Keep unrelated diagnostics intact.
        if(wallTurn)emit supportHint(error);
        else emit notice(error);
    }else if(!m_document.move(candidate))emit notice(tr("Cannot move the object and its linked parts."));
}
void Viewport::contextAt(QPointF where) {
    const auto hit=pick(where);
    const auto id=hit?hit->batch->object:QString{};
    objectContextAt(id,mapToGlobal(where.toPoint()));
}
#include "viewport_row.inc"
void Viewport::objectContextAt(const QString &id,QPoint globalPoint) {
    auto *menu=new QMenu(this);menu->setObjectName("viewport-context");
    connect(menu,&QMenu::aboutToHide,menu,&QObject::deleteLater);
    auto add=[this,menu](const char *key) {
        if(auto *a=window()->findChild<QAction *>(key))menu->addAction(a);
    };
    if(!id.isEmpty()){
        m_document.select(id);
        add("frame-selection");add("cut-to-selection");menu->addSeparator();
        add("grab-selection");add("tool-turn-object");add("exact-transform");
        if(wheelFurniture())add("duplicate-furniture");
        addRowMenu(menu);
        const auto support=m_document.selectedObject().value("restsOn").toObject()["id"].toString();
        if(!support.isEmpty()){
            auto *select=menu->addAction(tr("Select support"),this,[this,support]{m_document.select(support);});
            select->setObjectName("select-support");
        }
        if(m_document.lightState(id).has_value())
            menu->addAction(outlineIcon("bulb"),m_document.lightState(id).value()?tr("Turn light off"):tr("Turn light on"),this,[this,id]{m_document.toggleMotion(id);});
        menu->addSeparator();add("open-material-graph");add("edit-delete");
    }else{
        const auto target=pick(mapFromGlobal(globalPoint));
        if(target && target->batch->paintWall>=0 && target->batch->paintSides.value(target->triangle)!=0){
            const WallFace face{target->batch->paintWall,target->batch->paintSides.value(target->triangle)};
            if(auto *brush=window()->findChild<QAction *>("paint-wall-side")){
                auto *paint=menu->addAction(kritaToolIcon("krita_tool_freehand"),tr("Paint this side…"),
                    this,[this,brush,face,globalPoint]{
                        brush->setChecked(true);
                        m_wallFace=face;refreshPaintHint();paletteAt(globalPoint);
                    });
                paint->setObjectName("paint-context-face");
            }
            const auto selected=m_document.selectedObject();
            if(selected["kind"]=="picture" || (selected["kind"]=="rug" && selected["textile"]!="tablecloth") ||
               flatTextile(selected) || canHangImport(selected)){
                const auto axis=wallAxis(m_document.room(),face.wall);
                const auto along=unit(axis.p2()-axis.p1());
                const auto hit=target->point;
                const auto at=QPointF(QPointF::dotProduct(QPointF(hit.x(),hit.z())-axis.p1(),along),hit.y());
                const bool reverse=QPointF::dotProduct(perpendicular(along),inwardNormal(m_document.room(),face.wall))*face.side<0;
                auto *hang=menu->addAction(tr("Hang selected here"),this,[this,face,reverse,at,selected]{
                    if(m_document.selectedObject()!=selected)return;
                    QString reason;
                    const auto hung=m_document.wallPlacement(selected,face.wall,reverse,&reason,at);
                    if(hung.isEmpty() || !m_document.move(hung))
                        emit notice(reason.isEmpty()?tr("No clear span here. Choose another wall."):reason);
                });
                hang->setObjectName("hang-context-face");
            }
            menu->addSeparator();
        }
        if (target && !target->batch->door && m_document.isPartitionWall(target->batch->paintWall)) {
            // Leave the selected picture available for "Hang selected here"
            // until the user explicitly chooses the destructive action.
            const int wall=target->batch->paintWall;
            auto *remove=menu->addAction(outlineIcon("trash"),tr("Delete partition"),
                this,[this,wall,shell=m_document.room()]{
                    if (m_document.room()==shell && m_document.selectPartitionWall(wall))
                        m_document.removeSelection();
                });
            remove->setObjectName("delete-partition");
            menu->addSeparator();
        }
        add("frame-room");add("view-plan");add("placement-policy");
        menu->addSeparator();add("section-plane");add("show-grid");add("window-light");
        menu->addSeparator();add("toggle-library");add("toggle-properties");add("focus-canvas");
    }
    menu->popup(globalPoint);
}
void Viewport::dismissLightFeedback() {
    if(!m_flash.isValid())return;
    m_flash.invalidate();
    m_lightTimer->stop();
    setAccessibleDescription({});
    update();
    emit lightHint({});
}
void Viewport::mousePressEvent(QMouseEvent *e) {
    // Alt-click deliberately leaves the previous selection intact. A new
    // drag of that same selection need not emit selectionChanged.
    dismissLightFeedback();
    if(flyCameraActive()){e->accept();return;}
    setFocus(Qt::MouseFocusReason);
    if(e->button()==Qt::RightButton){
        if(!m_grabbed.isEmpty() || m_turning || m_painting || m_dragCut || m_pressedDoor || !m_lightPress.isEmpty() || m_orbit || m_panning){
            cancelDot();clearGesture();e->accept();return;
        }
        if(m_wallPainting){cancelDot();paletteAt(e->globalPosition().toPoint());e->accept();return;}
        m_contextPending=true;
    }
    if(m_modalMove && e->button()==Qt::LeftButton){
        if(m_surfaceMove)m_preview=surfacePreview(m_grabOriginal,e->position());
        commitMove();e->accept();return;
    }
    if(m_wallMode==Section && m_showCutHandles && e->button()==Qt::LeftButton && startSectionGesture(e->position())){e->accept();return;}
    m_lightPress.clear();
    m_pressedDoor.reset();
    m_press=m_last=e->position();
    const auto scheme=userPreference("navigation/orbitScheme").toString();
    const bool middle=e->button()==Qt::MiddleButton;
    const bool shifted=e->modifiers().testFlag(Qt::ShiftModifier);
    // A short right click remains contextual. The legacy right-button
    // scheme only starts orbiting once it crosses the drag threshold.
    if(scheme=="right"){
        m_orbit=e->button()==Qt::RightButton;
        m_panning=middle;
    }else{
        const bool pan=scheme=="pan-first"?!shifted:
                       scheme=="alt-pan"?e->modifiers().testFlag(Qt::AltModifier):shifted;
        m_orbit=middle && !pan;
        m_panning=middle && pan;
    }
    if(e->button()==Qt::LeftButton && !e->modifiers() && beginHandle(m_press))return;
    if(e->button()==Qt::LeftButton && m_interactionTool==3 && startTurn(e->position()))return;
    if(e->button()==Qt::LeftButton && cameraToolActive()){m_orbit=m_interactionTool==1;m_panning=m_interactionTool==2;setCursor(Qt::ClosedHandCursor);return;}
    if (m_orbit || m_panning) setCursor(Qt::ClosedHandCursor);
    if (e->button()!=Qt::LeftButton) return;
    const auto hit=pick(m_press);
    if (m_wallPainting) {
        const auto side=hit?hit->batch->paintSides.value(hit->triangle):0;
        if (!side) { emit notice("Choose a visible wall side."); return; }
        const WallFace target{hit->batch->paintWall,side};
        if (target!=m_wallFace) {
            m_wallFace=target;
            refreshPaintHint();
        } else {
            m_painting=true;
            sampleWallStroke(m_press);
        }
        return;
    }
    if (hit && hit->batch->door && m_document.selectedPartitionWall()>=0) m_document.select({});
    if (hit && !hit->batch->door && m_document.selectPartitionWall(hit->batch->paintWall)) {
        e->accept();
        return;
    }
    const auto target=hit?hit->batch->object:QString{};
    if (hit && hit->batch->door && m_document.plannerPlacement() && !e->modifiers()) {
        m_pressedDoor=hit->batch->door;
        e->accept();
        return;
    }
    if(hit && m_interactionTool!=3 && e->modifiers()==Qt::AltModifier && directLight(target)) {
        m_lightPress=target;m_flashAt=QVector4D(hit->point,1.f);e->accept();return;
    }
    m_document.select(target);
    const auto item=m_document.selectedObject();
    m_support=float(item.value("y").toDouble());
    if(!item.isEmpty() && hit) {
        m_grabbed=m_document.selection();m_grabOriginal=item;m_grabPoint=hit->point;
        m_grabOffset=QPointF(item["x"].toDouble()-m_grabPoint.x(),item["z"].toDouble()-m_grabPoint.z());
    }
}
bool Viewport::movesOnFloor(const QJsonObject &item) const {
    const auto kind=item["kind"].toString();
    if(flatTextile(item))return !item["hung"].toBool();
    if(kind=="import" && catalogLight(item))return placementHint(item)=="floor";
    return kind=="chair" || kind=="armchair" || kind=="sofa" || kind=="bed" || kind=="table" ||
        kind=="desk" || kind=="shelf" || kind=="cabinet" || kind=="side_table" || kind=="stool";
}
void Viewport::hoverThroughPartition(QPointF screen){
    if(!m_seeThrough || m_wallMode!=ByAngle || !m_document.plannerPlacement() || m_wallPainting ||
       m_insideCamera || m_focusRoom>=0 || m_interactionTool!=0 || m_catalogueOnly)return;
    // Probe only behind a wall. A visible door or another object still wins.
    const auto front=pick(screen);
    QString id;
    if(front && front->batch->paintWall>=0 && !front->batch->door){
        const auto behind=pick(screen,{},PickLayer::BehindWalls);
        if(behind)id=behind->batch->object;
    }else if(front && front->batch->object==m_hoverSubject)return;
    if(id!=m_hoverSubject){m_hoverSubject=id;updateSightLines();update();}
}
void Viewport::mouseMoveEvent(QMouseEvent *e) {
    if(flyCameraActive()){
        const auto here=e->position();
        const auto delta=here-m_flyPointer;
        if(m_flyWarp){
            if(!delta.isNull()){
                orbitBy({delta.x(),-delta.y()});
                QCursor::setPos(mapToGlobal(rect().center()));
            }
        }else{
            if(!delta.isNull() && rect().contains(m_flyPointer.toPoint()))orbitBy({delta.x(),-delta.y()});
            m_flyPointer=here;
        }
        e->accept();return;
    }
    if(m_contextPending){
        if(length(e->position()-m_press)<QApplication::startDragDistance())return;
        m_contextPending=false;
    }
    if(m_quarterTurn){e->accept();return;}
    if(!e->buttons() && !m_modalMove && m_grabbed.isEmpty() &&
       (!m_hoverTime.isValid() || m_hoverTime.elapsed()>=35)){
        m_hoverTime.start();hoverThroughPartition(e->position());
    }
    if(m_handle>=0){dragHandle(e->position());return;}
    if(m_turning){turnTo(e->position(),e->modifiers());return;}
    if(m_dragCut){dragSection(e->position());e->accept();return;}
    const auto location=e->position();
    if (m_painting && (e->buttons()&Qt::LeftButton)) {
        sampleWallStroke(location);
        return;
    }
    if(!m_lightPress.isEmpty()&&length(location-m_press)>=QApplication::startDragDistance()) {
        const auto target=m_lightPress;m_lightPress.clear();m_document.select(target);
        const auto item=m_document.selectedObject();m_support=float(item.value("y").toDouble());
        if(const auto picked=pick(m_press);!item.isEmpty()&&picked) {
            m_grabbed=target;m_grabOriginal=item;m_grabPoint=picked->point;
            m_grabOffset={item["x"].toDouble()-m_grabPoint.x(),item["z"].toDouble()-m_grabPoint.z()};
        }
    }
    if (m_orbit) {orbitBy(location-m_last);m_last=location;return;}
    if(m_panning && m_insideCamera) {
        auto direction=m_target-m_insidePosition;direction.setY(0);direction.normalize();
        const auto right=QVector3D::crossProduct(direction,{0,1,0}).normalized();
        const auto delta=location-m_last;const float scale=2*std::max(.5f,(m_target-m_insidePosition).length())*std::tan(qDegreesToRadians(m_photoCamera.fieldOfView*.5))/std::max(1,height());
        const auto step=(-right*float(delta.x())+direction*float(delta.y()))*scale;
        const auto next=m_insidePosition+step;const auto room=m_document.room();const QPointF at(next.x(),next.z());
        if(walllayers::offsetOutline(room,false,true).containsPoint(at,Qt::OddEvenFill)&&!walllayers::solidFootprint(room,next.y()).contains(at)){m_insidePosition=next;m_target+=step;update();}
        m_last=location;return;
    }
    if (m_panning) {
        const auto inverse=cameraView().inverted();const auto delta=location-m_last;
        const float scale=2*(m_eye-m_target).length()*std::tan(qDegreesToRadians(m_photoCamera.fieldOfView*.5))/std::max(1,height());
        m_target+=(-inverse.mapVector({1,0,0})*float(delta.x())+inverse.mapVector({0,1,0})*float(delta.y()))*scale;
        m_last=location;update();return;
    }
    if (!m_grabbed.isEmpty() && (m_moving || m_modalMove || length(location-m_press)>=QApplication::startDragDistance())) {
        m_moving=true;
        if(m_moveAxis>=0) {
            m_preview=m_grabOriginal;QVector3D axis;axis[m_moveAxis]=1;
            const QVector3D origin(float(m_preview["x"].toDouble()),float(m_preview["y"].toDouble()),float(m_preview["z"].toDouble()));
            const auto screenAxis=project(origin+axis)-project(origin);const auto denominator=QPointF::dotProduct(screenAxis,screenAxis);
            if(denominator>1){const double amount=QPointF::dotProduct(location-m_press,screenAxis)/denominator;const char *keys[]={"x","y","z"};m_preview[keys[m_moveAxis]]=m_grabOriginal[keys[m_moveAxis]].toDouble()+amount;}
        } else if(m_document.plannerPlacement() || m_surfaceMove) {
            if(isCad(m_grabOriginal)&&!m_grabOriginal.value("roomPlaced").toBool()) {
                if(const auto point=floorPoint(location,m_grabOriginal["y"].toDouble()))m_preview=m_document.atPosition(m_grabOriginal,*point+m_grabOffset);
            } else {
                m_precision=e->modifiers().testFlag(Qt::ControlModifier);
                m_hangRug=e->modifiers().testFlag(Qt::AltModifier) && rugTextile(m_grabOriginal);
                m_preview=surfacePreview(m_grabOriginal,location);
            }
        }
        else if(const auto ray=rayAt(location)) {
            const auto normal=(m_eye-m_target).normalized();const auto denom=QVector3D::dotProduct(ray->direction,normal);
            if(std::abs(denom)>.0001f){const auto at=ray->origin+ray->direction*(QVector3D::dotProduct(m_grabPoint-ray->origin,normal)/denom);const auto delta=at-m_grabPoint;m_preview=m_grabOriginal;const char *keys[]={"x","y","z"};for(int i=0;i<3;++i)m_preview[keys[i]]=m_grabOriginal[keys[i]].toDouble()+delta[i];}
        }
        setCursor(Qt::ClosedHandCursor);update();
    }
    m_last=location;
}
void Viewport::mouseReleaseEvent(QMouseEvent *e) {
    if(flyCameraActive()){
        if(e->button()==Qt::LeftButton)finishFlyCamera();
        e->accept();return;
    }
    if(e->button()==Qt::RightButton && m_contextPending){
        const bool shortClick=length(e->position()-m_press)<QApplication::startDragDistance();
        clearGesture();if(shortClick)contextAt(e->position());e->accept();return;
    }
    if(m_handle>=0 && e->button()==Qt::LeftButton){
        if(length(m_press-e->position())>1){dragHandle(e->position());if(m_moving)commitMove();else clearGesture();}
        else clearGesture();
        return;
    }
    if(m_turning && e->button()==Qt::LeftButton){
        if(length(e->position()-m_press)>1){turnTo(e->position(),e->modifiers());commitMove();}
        else clearGesture();
        return;
    }
    if(m_dragCut && e->button()==Qt::LeftButton){dragSection(e->position());m_dragCut=0;unsetCursor();emit wallViewChanged();e->accept();return;}
    if (e->button()==Qt::LeftButton && m_pressedDoor) {
        const auto ref=*m_pressedDoor;
        const auto hit=pick(e->position());
        clearGesture();
        if (m_document.plannerPlacement() && length(e->position()-m_press)<QApplication::startDragDistance()
            && hit && hit->batch->door==ref) {
            QString reason;
            if (!m_document.toggleDoor(ref,&reason)) emit notice(reason);
        }
        e->accept();
        return;
    }
    if(e->button()==Qt::LeftButton&&!m_lightPress.isEmpty()) {
        const auto target=m_lightPress;
        if(length(e->position()-m_press)<QApplication::startDragDistance()) {
            if(!m_document.toggleMotion(target))emit notice(tr("Could not switch this light."));
            else {
                m_flashOn=m_document.lightState(target).value_or(false);
                m_flash.start();m_lightTimer->start(1200);
                const auto state=m_flashOn?tr("Light on"):tr("Light off");
                setAccessibleDescription(state);
                emit lightHint(state);
            }
        }
        clearGesture();e->accept();return;
    }
    if (e->button()==Qt::LeftButton && m_painting && !m_stroke.isEmpty()) {
        sampleWallStroke(e->position());
        commitBrush(m_stroke);
    }
    if (e->button()==Qt::LeftButton && m_moving && !m_modalMove) {
        // Some window systems coalesce the last move and modifier release.
        const bool alt=e->modifiers().testFlag(Qt::AltModifier);
        if(m_hangRug!=alt)refreshPlacementModifier(Qt::Key_Alt,alt);
        commitMove();return;
    }
    if(m_modalMove)return;
    clearGesture();
}
void Viewport::clearGesture() {
    m_mountGuide.reset();m_mountGap.reset();m_mountPad.reset();
    emit supportHint({});
    m_precision=m_hangRug=false;
    m_handle=-1;m_contextPending=false;
    if(m_dragCut){m_cutYaw=m_startYaw;m_cutTilt=m_startTilt;m_cutOffset=m_dragStart;m_dragCut=0;}
    m_grabbed.clear();m_lightPress.clear();m_pressedDoor.reset();
    m_preview={};m_grabOriginal={};m_supportName.clear();m_grabOffset={};m_moveAxis=-1;m_modalMove=false;m_surfaceMove=m_quarterTurn=false;
    m_hoverSubject.clear();
    m_duplicate=m_turning=m_orbit=m_panning=m_moving=m_painting=m_breakStroke=false;
    m_stroke={};
    m_strokePreview={};
    if(cameraToolActive())setCursor(Qt::OpenHandCursor);
    else unsetCursor();
    update();
}
bool Viewport::refreshPlacementModifier(int key,bool down) {
    if((key!=Qt::Key_Control && key!=Qt::Key_Alt) || !m_document.plannerPlacement() ||
       !m_moving || m_grabbed.isEmpty() || m_turning || m_quarterTurn ||
       m_moveAxis>=0 || m_handle>=0 || isCad(m_grabOriginal))return false;
    if(key==Qt::Key_Control)m_precision=down;
    else {
        if(!rugTextile(m_grabOriginal) || m_grabOriginal.value("hung").toBool())return false;
        m_hangRug=down;
    }
    m_preview=surfacePreview(m_grabOriginal,m_last);
    update();return true;
}
void Viewport::keyReleaseEvent(QKeyEvent *e) {
    if(flyCameraActive() && flyOwnsKey(e->key())){
        if(!e->isAutoRepeat()){
            // Account for elapsed time with this key still held, including
            // releases delivered before the next timer tick.
            tickFlyCamera();
            m_flyKeys.remove(e->key());
        }
        e->accept();return;
    }
    if(!e->isAutoRepeat() && refreshPlacementModifier(e->key(),false)){e->accept();return;}
    QOpenGLWidget::keyReleaseEvent(e);
}
void Viewport::keyPressEvent(QKeyEvent *e) {
    if(flyCameraActive() && flyOwnsKey(e->key()) &&
       !(e->modifiers()&(Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier))){
        if(!e->isAutoRepeat()){
            if(e->key()==Qt::Key_Escape)finishFlyCamera(false);
            else if(e->key()==Qt::Key_Return || e->key()==Qt::Key_Enter)finishFlyCamera();
            else {
                tickFlyCamera();
                m_flyKeys.insert(e->key());
            }
        }
        e->accept();return;
    }
    if(e->isAutoRepeat() && (e->key()==Qt::Key_Escape || e->key()==Qt::Key_G)){e->accept();return;}
    if(!e->isAutoRepeat() && refreshPlacementModifier(e->key(),true)){e->accept();return;}
    if (e->key()==Qt::Key_Escape){
        const bool idle=m_grabbed.isEmpty() && !m_dragCut && !m_painting && !m_dotPending &&
                        !m_orbit && !m_panning && !m_turning && !m_contextPending;
        const bool navigating=cameraToolActive() && (m_orbit || m_panning);
        cancelDot();clearGesture();
        if(idle && m_wallPainting && !e->isAutoRepeat()){
            if(auto *paint=window()->findChild<QAction *>("paint-wall-side"))paint->setChecked(false);
        }else if((idle || navigating) && m_interactionTool!=0) {
            if(auto *move=window()->findChild<QAction *>("tool-move-object"))move->trigger();
        }else if(idle && m_document.selectedPartitionWall()>=0) m_document.select({});
    }
    else if(const int axis=moveAxisForKey(e->key());axis>=0 && !m_quarterTurn && !m_surfaceMove && !m_grabbed.isEmpty() && !e->modifiers()){
        m_moveAxis=axis;update();
    }
    else if(e->key()==Qt::Key_G && e->modifiers()==Qt::NoModifier){
        if(auto *grab=window()->findChild<QAction *>("grab-selection");grab && grab->shortcuts().contains(QKeySequence("G")))grab->trigger();
        else QOpenGLWidget::keyPressEvent(e);
    }
    else if(m_modalMove && (e->key()==Qt::Key_Return || e->key()==Qt::Key_Enter))commitMove();
    else QOpenGLWidget::keyPressEvent(e);
}
void Viewport::wheelEvent(QWheelEvent *e) {
    if(flyCameraActive()){
        const auto delta=e->angleDelta().y()?e->angleDelta().y()/120.:e->pixelDelta().y()/80.;
        m_flySpeed=std::clamp(float(m_flySpeed*std::pow(1.25,delta)),.15f,40.f);
        refreshFlyHint();e->accept();return;
    }
    if(m_mountGuide && m_document.plannerPlacement()){
        // The normal owns yaw on a face. Wheel controls only the stand-off.
        if(m_wheelRotate && !m_preview.isEmpty() && !(e->modifiers()&Qt::AltModifier) && e->angleDelta().y()){
            const auto step=(e->modifiers()&Qt::ShiftModifier)?.0001:.001;
            m_mountGap=std::clamp(previewGap()+e->angleDelta().y()/120.*step,0.,.025);
            m_preview=m_document.mountGap(m_preview,*m_mountGap);update();
        }
        e->accept();return;
    }
    // Textiles do not have a mount guide. Once upright, the wall still
    // owns the yaw; a wheel tick must not detach the preview from its face.
    if(m_quarterTurn || m_surfaceMove || (m_moving && m_preview.value("hung").toBool())){e->accept();return;}
    if(m_wheelRotate && m_document.plannerPlacement() && !m_grabbed.isEmpty() && !m_turning && !m_grabOriginal.value("hung").toBool() &&
       !isCad(m_grabOriginal) && m_moveAxis<0 && !m_orbit && !m_panning){
        const int delta=e->angleDelta().y();
        if(delta!=0){
            const double step=(e->modifiers()&Qt::ShiftModifier)?1.:m_wheelDegrees;
            double a=m_grabOriginal["angle"].toDouble()+delta/120.*step;
            a=std::fmod(std::fmod(a,360.)+360.,360.);
            m_grabOriginal["angle"]=a;
            if(m_preview.isEmpty())m_preview=m_grabOriginal;
            m_preview["angle"]=a;m_moving=true;
            if(!m_document.canPlace(m_preview))emit notice(tr("Rotation blocked here. Try another angle."));
            update();
        }
        e->accept();return;
    }
    if(m_insideCamera) {
        const auto step=(m_target-m_insidePosition).normalized()*float(e->angleDelta().y()*.001*preferenceNumber("navigation/zoomSensitivity",.1,4)*(userPreference("navigation/invertZoom").toBool()?-1:1));
        const auto next=m_insidePosition+step;const auto room=m_document.room();const QPointF floor(next.x(),next.z());
        if(walllayers::offsetOutline(room,false,true).containsPoint(floor,Qt::OddEvenFill)&&!walllayers::solidFootprint(room,next.y()).contains(floor)) {
            m_insidePosition=next;m_target+=step;update();
        }
        e->accept();return;
    }
    m_zoom=std::clamp(m_zoom*std::pow(.9987,e->angleDelta().y()*preferenceNumber("navigation/zoomSensitivity",.1,4)*(userPreference("navigation/invertZoom").toBool()?-1:1)),.48,4.0);
    update();
}
void Viewport::releaseCarry(){
    m_mountGuide.reset();m_mountGap.reset();m_mountPad.reset();emit supportHint({});
    m_precision=m_hangRug=false;
    m_replacingId.clear();m_replacementPoses.clear();m_supportName.clear();
    m_carriedHung=false;m_carriedMesh={};m_carriedRuns={};m_carriedSurfaces={};m_carriedDirty=true;
    if(m_gl)m_gl->carriedDiffusers={};
}
void Viewport::prepareCarry(const QMimeData &data){
    releaseCarry();
    if(!m_document.plannerPlacement())return;
    if(const auto *source=CatalogAssetDrag::find(data)){
        const auto roots=readGlb(source->bytes);
        const auto index=source->item.value("node").toInt(-1);
        if(index<0 || index>=roots.size() || roots[index].mesh.isEmpty())return;
        const auto &part=roots[index];const auto local=normalizedMesh(part,0);
        m_carriedSurfaces=part.materials;
        m_carriedHung=source->item.value("hung").toBool();
        auto item=source->item;item["angle"]=0;item["x"]=0;item["y"]=0;item["z"]=0;
        furniture(m_carriedMesh,m_catalog,item,&local);
        if(m_gl)m_gl->carriedDiffusers=fixtureDiffusers(item);
    } else {
        auto item=m_document.candidate(QString::fromUtf8(data.data(FurnitureMime)),{});
        if(item.isEmpty())return;
        item["y"]=0;furniture(m_carriedMesh,m_catalog,item);
    }
    for(int i=0;i+2<m_carriedMesh.size();i+=3){
        const int slot=m_carriedMesh.at(i).appearance;
        if(m_carriedRuns.isEmpty() || m_carriedRuns.last().surface!=slot)m_carriedRuns.append({i,3,slot});
        else m_carriedRuns.last().count+=3;
    }
}
void Viewport::previewFurniture(const QMimeData *mime,QPointF screen,Qt::KeyboardModifiers modifiers) {
    m_mountGuide.reset();
    const bool precision=modifiers.testFlag(Qt::ControlModifier);
    m_precision=precision;
    const auto point=floorPoint(screen);
    const auto *prepared=CatalogAssetDrag::find(*mime);
    const auto kind=QString::fromUtf8(mime->data(FurnitureMime));
    // A wall has no furniture to replace. For a rug, Alt there requests
    // an upright preview. A real, visible object still owns Alt-replace.
    const bool alt=modifiers.testFlag(Qt::AltModifier);
    if(m_document.plannerPlacement()){m_hoverSubject.clear();updateSightLines();}
    const auto hit=alt?pick(screen):std::nullopt;
    m_hangRug=m_document.plannerPlacement() && (kind=="rug" || (prepared && flatTextile(prepared->item))) &&
              hit && hit->batch->paintWall>=0 && !hit->batch->door;
    if(alt && !m_hangRug){
        QString target=hit?hit->batch->object:QString{};
        // A fitted textile covers almost every visible pixel of its carrier.
        // The user should not have to hunt for a table leg under the cloth.
        if(!target.isEmpty())for(const auto &raw:m_document.objects()){
            const auto item=raw.toObject();
            if(item["id"]!=target)continue;
            const auto parent=item["restsOn"].toObject()["id"].toString();
            if(!parent.isEmpty() && (item["textile"]=="tablecloth" || item["kind"]=="mattress"))target=parent;
            break;
        }
        // A GLB deck is measured once per hovered target, not once per
        // mouse event. The actual drop independently validates it again.
        if(!target.isEmpty() && target==m_replacingId)return;
        m_replacingId=target;
        m_supportName.clear();
        QString error;
        const auto proposal=m_document.replacement(prepared?*prepared:PreparedFurniture{{},m_document.candidate(kind,{})},target,&error);
        m_preview=proposal?proposal->item:QJsonObject{};
        m_replacementPoses=proposal?proposal->poses:QHash<QString,QJsonObject>{};
        if(m_preview.isEmpty())emit notice(error);
        else {
            m_supportName=tr("Replace");
            emit notice(tr("Release to replace. Esc cancels."));
        }
        update();return;
    }
    m_replacingId.clear();m_replacementPoses.clear();m_supportName.clear();
    const bool wallDrop=(prepared && (canHangImport(prepared->item) || flatTextile(prepared->item))) ||
                        kind=="rug" || kind=="picture";
    if (point || (m_document.plannerPlacement() && wallDrop)) {
        m_grabOffset={};m_preview=catalogPreview(m_document,*mime,point.value_or(QPointF{}),precision);
        if(m_document.plannerPlacement())m_preview=surfacePreview(m_preview,screen);
    }
    else m_preview={};
    if(m_preview.isEmpty()){update();return;}
    QString error;
    if (!m_document.canPlace(m_preview,&error)) emit notice(error);
    else if(!m_document.plannerPlacement())emit notice("Release to place "+m_preview.value("name").toString()+".");
    update();
}
void Viewport::dragEnterEvent(QDragEnterEvent *e) {
    finishFlyCamera();
    if (e->mimeData()->hasFormat(FurnitureMime)) {prepareCarry(*e->mimeData());previewFurniture(e->mimeData(),e->position(),e->modifiers()); e->acceptProposedAction();}
}
void Viewport::dragMoveEvent(QDragMoveEvent *e) {
    if (e->mimeData()->hasFormat(FurnitureMime)) {previewFurniture(e->mimeData(),e->position(),e->modifiers()); e->acceptProposedAction();}
}
void Viewport::dragLeaveEvent(QDragLeaveEvent *) {releaseCarry();m_preview={};update();}
void Viewport::dropEvent(QDropEvent *e) {
    if (e->mimeData()->hasFormat(FurnitureMime)) {
        previewFurniture(e->mimeData(),e->position(),e->modifiers());
        QString error;
        bool ok=false;
        const bool replace=e->modifiers().testFlag(Qt::AltModifier) && !m_hangRug;
        if(replace){
            const auto *source=CatalogAssetDrag::find(*e->mimeData());
            if(!m_replacingId.isEmpty() && !m_preview.isEmpty())
                ok=m_document.replaceFurniture(source?*source:PreparedFurniture{{},m_preview},&error,m_replacingId);
        }else ok=dropCatalog(m_document,*e->mimeData(),m_preview,&error);
        if(ok){
            e->acceptProposedAction();
            setFocus(Qt::MouseFocusReason);
            emit notice(replace?tr("Replaced with %1.").arg(m_preview.value("name").toString()):
                        tr("Placed %1.").arg(m_preview.value("name").toString()));
        }else if(!error.isEmpty())emit notice(error);
    }
    releaseCarry();m_preview={};update();
}
}

#include <QVector2D>
#include "object_graph.hpp"
#include <QBuffer>
#include <QCoreApplication>
#include <QImageReader>
#include <QJsonDocument>
#include <QSet>
#include <QTransform>
#include <algorithm>
#include <cmath>
#include <functional>
namespace kriv {
static GraphSpec rawNodeSpec(const QString &k) {
    const GraphPort scalar{"Value","scalar"},colour{"Colour","colour"},geometry{"Geometry","geometry"},vector{"Vector","vector"};
    if(k=="rgb")return {"Colour",{},{colour},{}};
    if(k=="number")return {"Value",{},{scalar},{{"value","Value",0,30,.5}}};
    if(k=="image")return {"Image texture",{},{{"Texture","texture"}},{}};
    if(k=="pbr")return {"Surface BSDF",{{"Colour","colour"},{"Roughness","scalar"},{"Metallic","scalar"},{"Texture","texture"}},{{"Surface","surface"}},{{"roughness","Roughness",0,1,.5},{"metallic","Metallic",0,1,0}}};
    if(k=="surface")return {"Material output",{{"Surface","surface"}},{},{}};
    if(k=="cube")return {"Cube",{{"Width","scalar"},{"Height","scalar"},{"Depth","scalar"}},{geometry},{{"width","Width (m)",.01,30,1.2},{"height","Height (m)",.01,30,1},{"depth","Depth (m)",.01,30,1.2}}};
    if(k=="vector")return {"Vector",{},{vector},{{"vx","X",-1000,1000,0},{"vy","Y",-1000,1000,0},{"vz","Z",-1000,1000,0}}};
    if(k=="transform")return {"Transform",{{"Geometry","geometry"},{"Translation","vector"},{"Rotation (deg)","vector"},{"Scale","vector"}},{geometry},{{"tx","Move X (m)",-1000,1000,0},{"ty","Move Y (m)",-1000,1000,0},{"tz","Move Z (m)",-1000,1000,0},{"rx","Rotate X (deg)",-360,360,0},{"ry","Rotate Y (deg)",-360,360,0},{"rz","Rotate Z (deg)",-360,360,0},{"sx","Scale X",.01,20,1},{"sy","Scale Y",.01,20,1},{"sz","Scale Z",.01,20,1}}};
    if(k=="scene")return {"Scene output",{{"Geometry","geometry"}},{},{}};
    return {};
}
GraphSpec objectNodeSpec(const QString &kind) {
 auto spec=rawNodeSpec(kind);auto tr=[](const QString &s){return QCoreApplication::translate("kriv::ObjectNodes",s.toUtf8().constData());};
 spec.title=tr(spec.title);for(auto &p:spec.inputs)p.label=tr(p.label);for(auto &p:spec.outputs)p.label=tr(p.label);for(auto &f:spec.fields)f.label=tr(f.label);return spec;
}
namespace {
QJsonObject node(QString id,QString kind,int x,int y) {
 QJsonObject n{{"id",id},{"kind",kind},{"x",x},{"y",y}};
 for(const auto &f:objectNodeSpec(kind).fields)n[f.key]=f.value;
 if(kind=="rgb")n["colour"]="#8ba6b8";
 return n;
}
QJsonObject link(QString a,int ap,QString b,int bp){return {{"out",a},{"outPort",ap},{"in",b},{"inPort",bp}};}
QHash<QString,QJsonObject> nodes(const QJsonObject &g){QHash<QString,QJsonObject> r;for(const auto &v:g["nodes"].toArray()){auto n=v.toObject();r[n["id"].toString()]=n;}return r;}
QString upstream(const QJsonObject &g,const QString &id,int port){for(const auto &v:g["links"].toArray()){auto l=v.toObject();if(l["in"]==id && l["inPort"].toInt()==port)return l["out"].toString();}return {};}
bool fail(QString *error,QString message){if(error)*error=message;return false;}
SurfaceTexture texture(const QJsonObject &n) {
 SurfaceTexture t;t.bytes=QByteArray::fromBase64(n["image"].toString().toLatin1());t.pixels=QImage::fromData(t.bytes).convertToFormat(QImage::Format_RGBA8888);t.mime=n["mime"].toString();return t;
}
QVector3D vec(const QJsonObject &n,const char *x,const char *y,const char *z,float fallback=0){return {float(n[x].toDouble(fallback)),float(n[y].toDouble(fallback)),float(n[z].toDouble(fallback))};}
}
QJsonObject defaultObjectGraph(const QString &domain) {
 QJsonArray ns,ls;
 if(domain=="material") {
  ns={node("colour","rgb",0,0),node("image","image",0,140),node("bsdf","pbr",330,0),node("output","surface",700,50)};
  ls={link("colour",0,"bsdf",0),link("image",0,"bsdf",3),link("bsdf",0,"output",0)};
 } else {ns={node("primitive","cube",0,0),node("transform","transform",340,0),node("output","scene",760,50)};ls={link("primitive",0,"transform",0),link("transform",0,"output",0)};}
 return {{"version",1},{"domain",domain},{"nodes",ns},{"links",ls}};
}
bool validateObjectGraph(const QJsonObject &g,const QString &domain,QString *error) {
 if((domain!="material" && domain!="geometry") || g["domain"]!=domain || g["version"]!=1 || !g["nodes"].isArray() || !g["links"].isArray())return fail(error,"Unsupported object graph format.");
 const auto list=g["nodes"].toArray();if(list.isEmpty() || list.size()>24)return fail(error,"A graph needs 1–24 nodes.");
 auto ns=nodes(g);if(ns.size()!=list.size() || ns["output"]["kind"]!=(domain=="material"?"surface":"scene"))return fail(error,"A graph needs one stable output.");
 const QStringList allowed=domain=="material"?QStringList{"rgb","number","image","pbr","surface"}:QStringList{"number","vector","cube","transform","scene"};
 qint64 imageBytes=0;
 for(const auto &v:list){const auto n=v.toObject();const auto id=n["id"].toString(),kind=n["kind"].toString();
  if(id.isEmpty() || id.size()>80 || !allowed.contains(kind) || ((kind=="surface" || kind=="scene") && id!="output"))return fail(error,"Unsupported node or invalid identity.");
  for(auto key:{"x","y"})if(!n[key].isDouble() || !std::isfinite(n[key].toDouble()) || std::abs(n[key].toDouble())>30000)return fail(error,"Invalid node position.");
  for(const auto &f:objectNodeSpec(kind).fields){const auto value=n[f.key];if(!value.isDouble() || !std::isfinite(value.toDouble()) || value.toDouble()<f.minimum || value.toDouble()>f.maximum)return fail(error,"Node value outside its supported range.");}
  if(kind=="rgb" && (n["colour"].toString().size()!=7 || !n["colour"].toString().startsWith('#') || !QColor(n["colour"].toString()).isValid()))return fail(error,"Invalid RGB colour.");
  if(kind=="image" && !n["image"].toString().isEmpty()) {
   const auto encoded=n["image"].toString().toLatin1();imageBytes+=encoded.size();if(imageBytes>8*1024*1024)return fail(error,"Graph image data exceeds 8 MiB.");
   auto bytes=QByteArray::fromBase64Encoding(encoded,QByteArray::AbortOnBase64DecodingErrors);if(!bytes)return fail(error,"Invalid embedded image encoding.");
   QBuffer buffer(&bytes.decoded);buffer.open(QIODevice::ReadOnly);QImageReader reader(&buffer);const auto size=reader.size();const auto format=reader.format();
   if((format!="png" && format!="jpeg") || (n["mime"]!=(format=="png"?"image/png":"image/jpeg")) || !size.isValid() || size.width()>4096 || size.height()>4096 || reader.read().isNull())return fail(error,"Use an embedded PNG/JPEG up to 4096×4096.");
  }
 }
 QSet<QString> occupied;QHash<QString,QStringList> parents;
 for(const auto &v:g["links"].toArray()) {
  const auto l=v.toObject();const auto a=l["out"].toString(),b=l["in"].toString();const auto ap=l["outPort"].toInt(-1),bp=l["inPort"].toInt(-1);
  if(!ns.contains(a) || !ns.contains(b) || ap<0 || bp<0 || !l["outPort"].isDouble() || !l["inPort"].isDouble() || double(ap)!=l["outPort"].toDouble() || double(bp)!=l["inPort"].toDouble())return fail(error,"Invalid socket endpoint.");
  const auto as=objectNodeSpec(ns[a]["kind"].toString()),bs=objectNodeSpec(ns[b]["kind"].toString());
  auto key=b+":"+QString::number(bp);if(ap>=as.outputs.size() || bp>=bs.inputs.size() || as.outputs[ap].type!=bs.inputs[bp].type || occupied.contains(key))return fail(error,"Incompatible or duplicate socket link.");
  occupied.insert(key);parents[b].append(a);
 }
 QSet<QString> visiting,done;std::function<bool(QString)> visit=[&](QString id){if(visiting.contains(id))return false;if(done.contains(id))return true;visiting.insert(id);for(auto p:parents[id])if(!visit(p))return false;visiting.remove(id);done.insert(id);return true;};
 for(auto id:ns.keys())if(!visit(id))return fail(error,"Graph cycles are not supported.");
 for(const auto &n:ns)if(n["kind"]=="transform")for(int port:{2,3}) {
  const auto source=ns.value(upstream(g,n["id"].toString(),port));if(source.isEmpty())continue;
  for(const auto *axis:{"vx","vy","vz"})if(port==3?(source[axis].toDouble()<.01 || source[axis].toDouble()>20):std::abs(source[axis].toDouble())>360)return fail(error,"Connected rotation/scale vector is outside its range.");
 }
 return true;
}
SurfaceMaterial evaluateMaterialGraph(const QJsonObject &g) {
 SurfaceMaterial result;result.name="Node surface";if(!validateObjectGraph(g,"material"))return result;
 const auto ns=nodes(g);const auto bsdf=ns.value(upstream(g,"output",0));
 if(bsdf["kind"]!="pbr"){result.baseColor={.18f,.18f,.18f};return result;}
 const auto id=bsdf["id"].toString();const auto c=QColor(ns.value(upstream(g,id,0))["colour"].toString("#ffffff"));
 auto linear=[](float x){return x<=.04045f?x/12.92f:std::pow((x+.055f)/1.055f,2.4f);};
 result.baseColor={linear(c.redF()),linear(c.greenF()),linear(c.blueF())};
 auto scalar=[&](int port,QString key){auto n=ns.value(upstream(g,id,port));return std::clamp(n.isEmpty()?bsdf[key].toDouble():n["value"].toDouble(),0.0,1.0);};
 result.roughness=scalar(1,"roughness");result.metallic=scalar(2,"metallic");const auto im=ns.value(upstream(g,id,3));if(!im["image"].toString().isEmpty())result.texture=texture(im);
 return result;
}
QVector<Vertex> evaluateGeometryGraph(const QJsonObject &g) {
 if(!validateObjectGraph(g,"geometry"))return {};
 const auto ns=nodes(g);std::function<QVector<Vertex>(QString)> meshFor=[&](QString id)->QVector<Vertex>{
  const auto n=ns.value(id);const auto k=n["kind"].toString();if(k=="scene")return meshFor(upstream(g,id,0));
  if(k=="cube") {
   auto scalar=[&](int port,QString key){auto v=ns.value(upstream(g,id,port));return std::clamp(v.isEmpty()?n[key].toDouble():v["value"].toDouble(),.01,30.0);};
   const float w=scalar(0,"width")/2,h=scalar(1,"height"),d=scalar(2,"depth")/2;
   QVector<Vertex> out;
   auto face=[&](QVector3D a,QVector3D b,QVector3D c,QVector3D e){auto normal=QVector3D::normal(b-a,c-a);const QVector3D ps[]{a,b,c,a,c,e};const QVector2D uv[]{{0,0},{1,0},{1,1},{0,0},{1,1},{0,1}};for(int i=0;i<6;++i)out.append({ps[i].x(),ps[i].y(),ps[i].z(),normal.x(),normal.y(),normal.z(),1,1,1,5,uv[i].x(),uv[i].y()});};
   face({-w,0,d},{w,0,d},{w,h,d},{-w,h,d});face({w,0,-d},{-w,0,-d},{-w,h,-d},{w,h,-d});face({-w,0,-d},{-w,0,d},{-w,h,d},{-w,h,-d});face({w,0,d},{w,0,-d},{w,h,-d},{w,h,d});face({-w,h,d},{w,h,d},{w,h,-d},{-w,h,-d});face({-w,0,-d},{w,0,-d},{w,0,d},{-w,0,d});return out;
  }
  if(k!="transform")return {};
  auto v=[&](int port,const char *x,const char *y,const char *z,float f=0){const auto source=ns.value(upstream(g,id,port));return source.isEmpty()?vec(n,x,y,z,f):vec(source,"vx","vy","vz");};
  auto t=v(1,"tx","ty","tz"),r=v(2,"rx","ry","rz"),s=v(3,"sx","sy","sz",1);for(int i=0;i<3;++i)if(s[i]<.01 || s[i]>20 || std::abs(t[i])>1000 || std::abs(r[i])>360)return {};
  QMatrix4x4 m;m.translate(t);m.rotate(r.z(),0,0,1);m.rotate(r.y(),0,1,0);m.rotate(r.x(),1,0,0);m.scale(s);const auto normal=m.normalMatrix();auto mesh=meshFor(upstream(g,id,0));
  for(auto &a:mesh){const auto p=m.map(QVector3D(a.x,a.y,a.z));const QVector3D q(normal(0,0)*a.nx+normal(0,1)*a.ny+normal(0,2)*a.nz,normal(1,0)*a.nx+normal(1,1)*a.ny+normal(1,2)*a.nz,normal(2,0)*a.nx+normal(2,1)*a.ny+normal(2,2)*a.nz);const auto nn=q.normalized();a.x=p.x();a.y=p.y();a.z=p.z();a.nx=nn.x();a.ny=nn.y();a.nz=nn.z();}return mesh;
 };return meshFor("output");
}
QPolygonF proceduralFootprint(const QJsonObject &item,double clearance) {
 auto mesh=evaluateGeometryGraph(item["geometryGraph"].toObject());QPolygonF points;QTransform pose;pose.translate(item["x"].toDouble(),item["z"].toDouble());pose.rotate(-item["angle"].toDouble());
 for(const auto &v:mesh)points.append(pose.map(QPointF(v.x,v.z)));
 std::sort(points.begin(),points.end(),[](QPointF a,QPointF b){return a.x()==b.x()?a.y()<b.y():a.x()<b.x();});points.erase(std::unique(points.begin(),points.end()),points.end());
 if(points.size()<3)return {};
 QPolygonF hull;auto cross=[](QPointF a,QPointF b,QPointF c){return (b.x()-a.x())*(c.y()-a.y())-(b.y()-a.y())*(c.x()-a.x());};
 for(auto p:points){while(hull.size()>1 && cross(hull[hull.size()-2],hull.last(),p)<=0)hull.removeLast();hull.append(p);}const auto lower=hull.size();
 for(int i=points.size()-2;i>=0;--i){auto p=points[i];while(hull.size()>lower && cross(hull[hull.size()-2],hull.last(),p)<=0)hull.removeLast();hull.append(p);}hull.removeLast();
 if(clearance>0){const auto box=hull.boundingRect().adjusted(-clearance,-clearance,clearance,clearance);return QPolygonF(box);}return hull;
}
}

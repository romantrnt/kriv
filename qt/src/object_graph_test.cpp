#include "object_graph.hpp"
#include <QBuffer>
#include <QCoreApplication>
#include <QDebug>
#include <cmath>
#include <stdexcept>
using namespace kriv;
namespace {
void check(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
QJsonObject change(QJsonObject g,QString id,QString key,QJsonValue v){auto ns=g["nodes"].toArray();for(qsizetype i=0;i<ns.size();++i)if(ns[i].toObject()["id"]==id){auto n=ns[i].toObject();n[key]=v;ns[i]=n;}g["nodes"]=ns;return g;}
}
int main(int argc,char **argv){QCoreApplication app(argc,argv);try{
 auto geometry=defaultObjectGraph("geometry");check(validateObjectGraph(geometry,"geometry"),"Default geometry invalid");auto mesh=evaluateGeometryGraph(geometry);check(mesh.size()==36,"Cube triangle count");
 for(int i=0;i<mesh.size();i+=3){auto point=[](Vertex v){return QVector3D(v.x,v.y,v.z);};auto a=mesh[i],b=mesh[i+1],c=mesh[i+2];auto n=QVector3D(a.nx,a.ny,a.nz);check(QVector3D::dotProduct(QVector3D::normal(point(b)-point(a),point(c)-point(a)),n)>.9999,"Face winding/normal mismatch");}
 geometry=change(geometry,"primitive","width",2);geometry=change(geometry,"primitive","height",4);geometry=change(geometry,"primitive","depth",6);geometry=change(geometry,"transform","sx",2);geometry=change(geometry,"transform","sy",.5);geometry=change(geometry,"transform","sz",1.5);geometry=change(geometry,"transform","ry",90);geometry=change(geometry,"transform","tx",3);
 mesh=evaluateGeometryGraph(geometry);QVector3D low(1e6,1e6,1e6),high=-low;for(auto v:mesh){QVector3D p(v.x,v.y,v.z);for(int axis=0;axis<3;++axis){low[axis]=std::min(low[axis],p[axis]);high[axis]=std::max(high[axis],p[axis]);}check(std::abs(QVector3D(v.nx,v.ny,v.nz).length()-1)<1e-5,"Transformed normal length");check(v.u>=0&&v.u<=1&&v.v>=0&&v.v<=1,"Cube UV range");}check((low-QVector3D(-1.5,0,-2)).length()<1e-4 && (high-QVector3D(7.5,2,2)).length()<1e-4,"Independent transformed bounds");
 auto disconnected=geometry;disconnected["links"]=QJsonArray{};check(evaluateGeometryGraph(disconnected).isEmpty(),"Unconnected output contains phantom geometry");auto cyclic=geometry;auto ls=cyclic["links"].toArray();ls.append(QJsonObject{{"out","transform"},{"outPort",0},{"in","transform"},{"inPort",0}});cyclic["links"]=ls;check(!validateObjectGraph(cyclic,"geometry"),"Self cycle accepted");
 auto unknown=change(geometry,"primitive","kind","boolean-difference");check(!validateObjectGraph(unknown,"geometry"),"Unsupported kind accepted");auto duplicate=geometry;auto ns=duplicate["nodes"].toArray();ns.append(ns[0]);duplicate["nodes"]=ns;check(!validateObjectGraph(duplicate,"geometry"),"Duplicate IDs accepted");
 auto material=defaultObjectGraph("material");material=change(material,"colour","colour","#808080");material=change(material,"bsdf","roughness",.18);material=change(material,"bsdf","metallic",.72);auto m=evaluateMaterialGraph(material);check(std::abs(m.baseColor.x()-.21586)<1e-4 && std::abs(m.roughness-.18)<1e-6 && std::abs(m.metallic-.72)<1e-6,"PBR values or sRGB conversion");
 QImage image(2,2,QImage::Format_RGB32);image.fill(Qt::red);QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);check(image.save(&buffer,"PNG"),"PNG fixture");material=change(material,"image","image",QString::fromLatin1(bytes.toBase64()));material=change(material,"image","mime","image/png");check(validateObjectGraph(material,"material"),"Embedded PNG rejected");m=evaluateMaterialGraph(material);check(m.texture.bytes==bytes&&m.texture.pixels.pixelColor(0,0)==QColor(Qt::red),"Texture not preserved");auto bad=change(material,"image","image","not base64!");check(!validateObjectGraph(bad,"material"),"Corrupt image accepted");bad=material;ls=bad["links"].toArray();ls.append(QJsonObject{{"out","image"},{"outPort",0},{"in","bsdf"},{"inPort",1}});bad["links"]=ls;check(!validateObjectGraph(bad,"material"),"Texture/scalar type mismatch accepted");
 qInfo("PASS object graph backend: independent bounds, winding/normals, UV, empty output, DAG/type/identity validation, PBR and embedded image.");return 0;
 }catch(const std::exception &e){qCritical("FAIL object graph backend: %s",e.what());return 1;}}

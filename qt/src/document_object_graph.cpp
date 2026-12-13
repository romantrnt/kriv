#include <algorithm>
#include "document.hpp"
#include "object_graph.hpp"
#include <QUuid>
#include <limits>
#include <cmath>
namespace kriv {
bool objectGraphDimensions(QJsonObject &item,const QJsonObject &graph,QString *error) {
 const auto mesh=evaluateGeometryGraph(graph);if(mesh.isEmpty())return true;
 QVector3D lo(std::numeric_limits<float>::max(),std::numeric_limits<float>::max(),std::numeric_limits<float>::max()),hi=-lo;
 for(const auto &v:mesh)for(int a=0;a<3;++a){const float p=a==0?v.x:a==1?v.y:v.z;if(!std::isfinite(p) || std::abs(p)>10000){if(error)*error="Generated coordinates exceed the supported range.";return false;}lo[a]=std::min(lo[a],p);hi[a]=std::max(hi[a],p);}
 const auto size=hi-lo;if(size.x()>30 || size.y()>30 || size.z()>30 || size.x()<1e-6 || size.y()<1e-6 || size.z()<1e-6){if(error)*error="Generated bounds exceed 30 m.";return false;}
 item["w"]=double(size.x());item["h"]=double(size.y());item["d"]=double(size.z());return true;
}
bool Document::addNodeObject(QString *error) {
 if(objects().size()>=300){if(error)*error="The document exceeds 300 objects.";return false;}
 const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);const auto graph=defaultObjectGraph("geometry");
 QJsonObject item{{"id",id},{"name",tr("Node object")},{"kind","procedural"},{"x",0},{"y",0},{"z",0},{"w",1.2},{"h",1},{"d",1.2},{"angle",0},{"solid",true},{"geometryGraph",graph},{"materialGraph",defaultObjectGraph("material")}};
 if(!objectGraphDimensions(item,graph,error))return false;
 auto list=objects();list.append(item);auto next=data();next["objects"]=list;next["version"]=5;edit(next,tr("Add node object"),id);return true;
}
bool Document::setObjectGraph(const QString &id,const QString &domain,const QJsonObject &graph,QString *error) {
 if(!(domain=="material" && graph.isEmpty()) && !validateObjectGraph(graph,domain,error))return false;
 auto list=objects();
 for(qsizetype i=0;i<list.size();++i){auto item=list[i].toObject();if(item["id"]!=id)continue;
  if((domain=="material" && !hasFurnitureMaterial(item)) || (domain=="geometry" && item["kind"]!="procedural")){if(error)*error="The selected object does not support this graph.";return false;}
  const auto key=domain+"Graph";if(item[key]==graph)return true;if(domain=="geometry" && !objectGraphDimensions(item,graph,error))return false;
  if(graph.isEmpty())item.remove(key);else item[key]=graph;list[i]=item;auto next=data();next["objects"]=list;next["version"]=5;edit(next,domain=="geometry"?tr("Edit geometry graph"):tr("Edit material graph"),m_selected);return true;
 }
 if(error)*error="Select a supported object.";
 return false;
}
}

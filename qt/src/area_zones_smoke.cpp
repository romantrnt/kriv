// SPDX-License-Identifier: MIT
#include "area_zones_smoke.hpp"
#include "area_zones.hpp"
#include "document.hpp"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <cstdio>
#include <cmath>
namespace kriv {
QJsonArray areaFixtureZones(){
    return {QJsonObject{{"id","inside"},{"name","Living space"},{"kind","interior"},{"points",QJsonArray{QJsonArray{0,0},QJsonArray{6.2,0},QJsonArray{6.2,5.1},QJsonArray{0,5.1}}}},
            QJsonObject{{"id","balcony"},{"name","Balcony"},{"kind","balcony"},{"points",QJsonArray{QJsonArray{0,5.1},QJsonArray{6.2,5.1},QJsonArray{6.2,5.825},QJsonArray{0,5.825}}}}};
}
bool makeAreaFixture(Document &doc,QString *error){doc.newModel();return doc.newRoom({{0,0},{6.2,0},{6.2,5.825},{0,5.825}},error);}
int runAreaZoneTests(const QString &evidence){
    QDir out(evidence);if(!out.mkpath("."))return 1;int good=0,bad=0;auto check=[&](bool pass,const char *label){std::fprintf(stderr,"%s %s\n",pass?"PASS":"FAIL",label);pass?++good:++bad;};auto near=[](double a,double b){return std::abs(a-b)<1e-7;};QString error;Document doc;
    check(makeAreaFixture(doc,&error),"create synthetic room with 6 x 5.625 m finished floor");auto r=areazones::report(doc.room());
    check(near(r.total,33.75) && !r.classified && near(r.unclassified,33.75) && r.interior==0,"a single unclassified contour cannot be silently called 30 m2 of interior");
    const auto before=doc.data();const int index=doc.undo.index();check(doc.setAreaZones(areaFixtureZones(),&error) && doc.undo.index()==index+1 && doc.data().value("version")==5,"explicit zone polygons are one undoable version 5 edit");r=areazones::report(doc.room());
    check(near(r.total,33.75) && near(r.interior,30) && near(r.balcony,3.75) && near(r.unclassified,0),"geometry alone gives 33.75 total, 30 interior and 3.75 balcony");const auto classified=doc.data();
    doc.undo.undo();check(doc.data()==before && !doc.room().contains("areaZones"),"Undo restores the original unclassified schema without migration");doc.undo.redo();check(doc.data()==classified,"Redo restores exact zone data");
    check(doc.save(out.filePath("area-zones.kriv"),&error),"save explicit classification with project");Document loaded;check(loaded.load(out.filePath("area-zones.kriv"),&error) && loaded.data()==classified && near(areazones::report(loaded.room()).interior,30),"v5 reopens with the same geometric area split");
    auto overlap=areaFixtureZones();auto balcony=overlap[1].toObject();balcony.insert("points",QJsonArray{QJsonArray{0,4.9},QJsonArray{6.2,4.9},QJsonArray{6.2,5.825},QJsonArray{0,5.825}});overlap[1]=balcony;const int stableIndex=doc.undo.index();check(!doc.setAreaZones(overlap,&error) && doc.data()==classified && doc.undo.index()==stableIndex,"overlapping classifications cannot double-count or change history");
    auto unsupported=areaFixtureZones();balcony=unsupported[1].toObject();balcony.insert("kind","guess");unsupported[1]=balcony;check(!doc.setAreaZones(unsupported,&error) && doc.data()==classified,"unknown classifications reject instead of being inferred from labels");
    check(doc.setAreaZones({areaFixtureZones()[1]},&error),"partial explicit classification is allowed");r=areazones::report(doc.room());check(near(r.balcony,3.75) && r.interior==0 && near(r.unclassified,30),"unclassified remainder stays explicit rather than becoming assumed interior");doc.undo.undo();
    const QJsonArray finish{QJsonObject{{"id","skim"},{"name","Finish"},{"thickness",.01},{"material",QJsonObject{{"name","Plaster"},{"color","#bbbbbb"},{"roughness",.9}}}}};
    check(doc.setWallLayers(2,true,finish,&error),"add a physical finish to the balcony perimeter");r=areazones::report(doc.room());check(near(r.total,33.69) && near(r.interior,30) && near(r.balcony,3.69),"wall finish updates only the geometric area it actually occupies");doc.undo.undo();check(doc.data()==classified,"Undo finish restores area split and authored project together");
    auto broken=classified;auto room=broken.value("room").toObject();room.insert("areaZones",overlap);broken.insert("room",room);QFile file(out.filePath("invalid.kriv"));const bool wrote=file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(broken).toJson())>0;file.close();const auto loadedData=loaded.data();const auto loadedPath=loaded.path();check(wrote && !loaded.load(file.fileName(),&error) && loaded.data()==loadedData && loaded.path()==loadedPath,"invalid area metadata import leaves the current project and path intact");
    for(int version=1;version<=4;++version){auto legacy=before;legacy.insert("version",version);const auto path=out.filePath(QString("legacy-%1.kriv").arg(version));QFile f(path);const bool saved=f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(legacy).toJson())>0;f.close();Document old;check(saved && old.load(path,&error) && old.save(path+".copy",&error) && old.data()==legacy && !old.room().contains("areaZones"),qPrintable(QString("legacy v%1 has no implicit zone insertion or area correction").arg(version)));}
    std::fprintf(stderr,"Area zone checks: %d passed, %d failed\n",good,bad);return bad?1:0;
}
}

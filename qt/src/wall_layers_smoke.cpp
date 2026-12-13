// SPDX-License-Identifier: MIT
#include "wall_layers_smoke.hpp"
#include "wall_layers.hpp"
#include "light_graph.hpp"
#include "area_zones.hpp"
#include "area_zones_smoke.hpp"
#include "final_render.hpp"
#include "document.hpp"
#include "window.hpp"
#include "plan.hpp"
#include "viewport.hpp"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QImage>
#include <QSignalSpy>
#include <QSpinBox>
#include <QXmlStreamReader>
#include <QTabWidget>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTest>
#include <cmath>
#include <cstdio>
namespace kriv {
namespace {
struct Checks {
    int good=0,bad=0;
    void operator()(bool pass,const char *label){std::fprintf(stderr,"%s %s\n",pass?"PASS":"FAIL",label);pass?++good:++bad;}
    int result()const{std::fprintf(stderr,"Wall layer checks: %d passed, %d failed\n",good,bad);return bad?1:0;}
};
bool near(double a,double b,double tolerance=1e-7){return std::abs(a-b)<tolerance;}
QJsonObject layer(QString id,QString name,double millimetres,QString color="#ac8460",QString material="Board",double roughness=.8){
    return {{"id",id},{"name",name},{"thickness",millimetres/1000},{"material",QJsonObject{{"name",material},{"color",color},{"roughness",roughness}}}};
}
QJsonArray assembly(){return {layer("board","Cladding",45),layer("plaster","Plasterboard",12.5,"#c7bdb0","Gypsum",.95),layer("finish","Finish",3,"#768e8e","Lime plaster",.65)};}
bool fixture(Document &doc,QString *error){doc.newModel();return doc.newRoom({{0,0},{4,0},{4,3},{0,3}},error) && doc.setOpening({0,-1,false},{{"offset",1.0},{"width",.9},{"height",2.1},{"angle",45}},error) && doc.setOpening({0,-1,true},{{"offset",2.8},{"width",1.2},{"height",1.1},{"sill",.9}},error);}
double volume(const QVector<walllayers::Piece> &geometry,const QString &id,bool core=false){double sum=0;for(const auto &p:geometry)if((core && p.core)||(!core && p.id==id))sum+=walllayers::pathArea(p.footprint)*(p.top-p.bottom);return sum;}
bool contains(const QJsonObject &room,const QString &id,QPointF at,double y){for(const auto &p:walllayers::section(room,y))if(p.id==id && p.footprint.contains(at))return true;return false;}
bool write(const QString &path,const QJsonObject &data){QFile f(path);const auto bytes=QJsonDocument(data).toJson();return f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size();}
}
int runWallLayerTests(const QString &evidence){
    Checks check;QDir out(evidence);if(!out.mkpath("."))return 1;QString error;Document doc;
    check(fixture(doc,&error),"create a synthetic 4 x 3 m room with door and window");
    const auto initial=doc.data();const int index=doc.undo.index();check(near(finishedArea(doc.room()),10.64),"core-only finished floor is 3.8 x 2.8 m");
    check(doc.setWallLayers(0,true,assembly(),&error),"create three physical layers from 45, 12.5 and 3 mm inputs");
    const auto first=doc.data();check(first.value("version")==5 && doc.undo.index()==index+1,"one wall-side edit upgrades schema and adds exactly one Undo command");
    check(near(walllayers::total(doc.room(),0,true),.0605),"stack sums real thickness in metres");
    check(near(insideEdge(doc.room(),3).length(),2.7395) && near(finishedArea(doc.room()),10.4101),"room-side layers update finished edge and floor area");
    doc.undo.undo();check(doc.data()==initial,"Undo restores the full unlayered document");doc.undo.redo();check(doc.data()==first,"Redo restores stable layer identities and order");
    const auto pieces=walllayers::geometry(doc.room());
    check(near(volume(pieces,"board"),7.05*.045),"cladding volume deducts full door and window apertures");
    check(near(volume(pieces,"plaster"),7.05*.0125) && near(volume(pieces,"finish"),7.05*.003),"each additional layer has its own measurable cut volume");
    check(near(volume(pieces,{},true),2.8*2.7-3.21*.2),"joined core volume has no corner overlaps and respects both openings");
    check(!contains(doc.room(),"board",{1,.12},1.4) && !contains(doc.room(),"finish",{1,.159},1.4),"door void passes through every room-side layer");
    check(!contains(doc.room(),"board",{2.8,.12},1.4) && !contains(doc.room(),"finish",{2.8,.159},1.4),"window void passes through every room-side layer");
    check(contains(doc.room(),"board",{2.8,.12},.4) && contains(doc.room(),"board",{2.8,.12},2.4),"window sill and header retain physical cladding");
    check(contains(doc.room(),"board",{1,.12},2.4),"door header retains physical cladding");
    const auto beforeOutside=finishedArea(doc.room());check(doc.setWallLayers(0,false,{layer("insulation","Insulation",30,"#aab48c","Fibre",.98)},&error) && near(finishedArea(doc.room()),beforeOutside),"outer-side physical layer does not reduce the room floor");
    check(contains(doc.room(),"insulation",{2,-.115},1) && !contains(doc.room(),"insulation",{1,-.115},1),"outside layer is on the correct wall side and has its own door cut");
    check(doc.setWallLayers(3,true,{layer("return","Cladding",20)},&error) && near(finishedArea(doc.room()),3.78*2.7395),"adjacent wall finish joins without a corner gap and updates both dimensions");
    for(const double height:{.4,1.4,2.4}) {
        const auto section=walllayers::section(doc.room(),height);bool disjoint=true;
        for(int i=0;i<section.size();++i)for(int j=i+1;j<section.size();++j)if(walllayers::pathArea(section[i].footprint.intersected(section[j].footprint))>1e-8)disjoint=false;
        check(disjoint,qPrintable(QString("core and layer footprints are disjoint at height %1 m").arg(height)));
    }
    const auto unchanged=doc.data();const auto unchangedIndex=doc.undo.index();
    check(doc.setWallLayers(0,true,assembly(),&error) && doc.data()==unchanged && doc.undo.index()==unchangedIndex,"applying unchanged layers preserves assignment order and adds no Undo step");
    check(contains(doc.room(),"board",{.11,.12},.4),"the first wall owns the joined corner without leaving a void");
    auto changed=assembly();auto board=changed[0].toObject();board.insert("thickness",.05);changed[0]=board;const auto beforeEdit=doc.data();const auto undoIndex=doc.undo.index();
    check(doc.setWallLayers(0,true,changed,&error) && near(finishedArea(doc.room()),3.78*2.7345) && doc.undo.index()==undoIndex+1,"a thickness edit changes real geometry and measurements in one action");
    doc.undo.undo();check(doc.data()==beforeEdit,"one Undo restores geometry, material and measurements together");doc.undo.redo();const auto saved=doc.data();
    const auto path=out.filePath("layered-room.kriv");check(doc.save(path,&error) && !doc.dirty(),"save the complete layered room atomically");Document opened;check(opened.load(path,&error) && opened.data()==saved && near(finishedArea(opened.room()),3.78*2.7345),"reopen restores author layers, units, materials and derived area without sources");
    auto bad=assembly();board=bad[0].toObject();board.insert("thickness",-.01);bad[0]=board;auto stable=opened.data();auto history=opened.undo.index();
    check(!opened.setWallLayers(0,true,bad,&error) && opened.data()==stable && opened.undo.index()==history,"invalid thickness rejects without changing scene or history");
    bad=assembly();board=bad[0].toObject();auto material=board.value("material").toObject();material.insert("color","red");board.insert("material",material);bad[0]=board;
    check(!opened.setWallLayers(0,true,bad,&error) && opened.data()==stable,"invalid author material rejects atomically");
    bad=assembly();board=bad[0].toObject();board.insert("id","plaster");bad[0]=board;check(!opened.setWallLayers(0,true,bad,&error),"duplicate layer identities reject");
    check(!opened.setWallLayers(99,true,{},&error) && opened.data()==stable,"unknown wall cannot be edited or cleared");
    check(!opened.setWallLayers(0,true,{layer("a","A",200),layer("b","B",150)},&error) && opened.data()==stable,"excessive total thickness rejects");
    auto corrupt=stable;auto room=corrupt.value("room").toObject();auto stacks=room.value("wallLayers").toArray();auto stack=stacks[0].toObject();stack.insert("side","invalid");stacks[0]=stack;room.insert("wallLayers",stacks);corrupt.insert("room",room);
    check(write(out.filePath("invalid.kriv"),corrupt) && !opened.load(out.filePath("invalid.kriv"),&error) && opened.data()==stable && opened.path()==path,"bad layered file leaves current project, path and Undo intact");
    corrupt=stable;room=corrupt.value("room").toObject();auto windows=room.value("windows").toArray();auto window=windows[0].toObject();window.insert("sill","nine hundred");windows[0]=window;room.insert("windows",windows);corrupt.insert("room",room);
    check(write(out.filePath("invalid-sill.kriv"),corrupt) && !opened.load(out.filePath("invalid-sill.kriv"),&error) && opened.data()==stable,"nonnumeric window sill cannot corrupt layered geometry or current project");
    corrupt=stable;corrupt.insert("version",4);check(write(out.filePath("wrong-version.kriv"),corrupt) && !opened.load(out.filePath("wrong-version.kriv"),&error) && opened.data()==stable,"old schema number cannot silently disguise physical layer data");
    Document legacy;check(legacy.load(":/assets/demo.kriv",&error),"open an actual existing version 1 room");
    for(int version=1;version<=4;++version){auto old=legacy.data();old.insert("version",version);const auto input=out.filePath(QString("legacy-v%1.kriv").arg(version));Document d;check(write(input,old) && d.load(input,&error) && d.save(out.filePath(QString("legacy-v%1-roundtrip.kriv").arg(version)),&error) && d.data()==old && !d.room().contains("wallLayers"),qPrintable(QString("legacy version %1 opens and saves without inserted wall layers").arg(version)));}
    Document datums;datums.newModel();check(datums.newRoom({{0,0},{4,0},{4,3},{0,3}},&error) && datums.setConstructionAxis({},"A",{500,0},90,true,&error) && datums.setElevationLevel({},"Floor",3000,&error),"create actual version 4 datum document before layering");const auto datumState=datums.data();
    check(datums.setWallLayers(0,true,assembly(),&error) && datums.data().value("datums")==datumState.value("datums"),"wall-layer upgrade preserves previously accepted construction datums");
    Document furnished;fixture(furnished,&error);auto chair=furnished.candidate("chair",{2,1});chair.insert("z",.52);check(furnished.place(chair),"place a chair close to the original finished face");const auto furniture=furnished.data();history=furnished.undo.index();check(!furnished.setWallLayers(0,true,assembly(),&error) && furnished.data()==furniture && furnished.undo.index()==history,"finish that crosses existing furniture is rejected atomically");
    const auto beforeOpening=opened.data();const auto oldVolume=volume(walllayers::geometry(opened.room()),"board");
    auto resized=opened.room().value("windows").toArray().first().toObject();resized.insert("width",1.0);resized.insert("height",.9);resized.insert("sill",1.0);
    check(opened.setOpening({0,0,true},resized,&error) && near(volume(walllayers::geometry(opened.room()),"board"),oldVolume+(.42*.05)) && contains(opened.room(),"board",{2.8,.12},.95),"editing an existing window rebuilds all layer cuts, sill and measured volume");
    opened.undo.undo();check(opened.data()==beforeOpening,"Undo the opening edit restores exact layer apertures and project data");
    check(opened.addPartition({2,.5},{2,2.5},&error) && opened.setOpening({4,0,false},{{"offset",1.0},{"width",.6},{"height",2.0}},&error),"add a partition and door to the same layered room");const double without=finishedArea(opened.room());
    check(opened.setWallLayers(4,true,{layer("left","Left board",15)},&error) && opened.setWallLayers(4,false,{layer("right","Right board",25)},&error) && near(finishedArea(opened.room()),without-1.4*.04),"partition left and right stacks deduct actual occupied floor, excluding its door");
    check(!contains(opened.room(),"left",{1.89,1.5},1) && !contains(opened.room(),"right",{2.11,1.5},1),"partition door cuts both asymmetric side stacks");
    check(opened.save(out.filePath("layered-partition.kriv"),&error),"save perimeter and partition layer assemblies together");
    Document concave;concave.newModel();check(concave.newRoom({{0,0},{4,0},{4,2},{3,2},{3,3},{0,3}},&error) && concave.setWallLayers(2,true,{layer("reentrant","Finish",10)},&error),"support a layer on a reentrant wall of an L-shaped room");
    check(near(finishedArea(concave.room()),9.63),"L-shaped finished floor has the exact expected 10 mm inset area");
    check(concave.setWallLayers(3,true,{layer("reentrant-return","Finish",15)},&error),"join another finish at the concave corner");
    const auto free=polygonPath(walllayers::offsetOutline(concave.room(),false,false)).subtracted(walllayers::solidFootprint(concave.room(),.01));
    check(near(walllayers::pathArea(free),finishedArea(concave.room())),"concave physical layer footprints agree with the reported finished floor");
    Document clockwise;clockwise.newModel();check(clockwise.newRoom({{0,0},{0,3},{4,3},{4,0}},&error) && clockwise.setWallLayers(0,true,{layer("cw","Cladding",12)},&error) && contains(clockwise.room(),"cw",{.106,1},1) && near(finishedArea(clockwise.room()),3.788*2.8),"room side stays inward when the room contour is clockwise");
    check(doc.setWallLayers(0,true,{},&error) && walllayers::stack(doc.room(),0,true).isEmpty(),"clear one wall-side stack without deleting other sides");doc.undo.undo();check(doc.data()==saved,"Undo clearing restores the exact authored stack");
    return check.result();
}
int runWallLayerSmoke(Window &window,const QString &evidence){
    Checks check;QDir out(evidence);if(!out.mkpath("."))return 1;auto &doc=window.document();QString error;check(fixture(doc,&error),"native synthetic room includes a door and a window");window.setViewMode(ViewMode::Plan);
    auto *action=window.findChild<QAction *>("edit-wall-layers");check(action!=nullptr,"Insert exposes the native wall layer editor");if(!action)return 1;action->trigger();QTest::qWait(80);auto *dialog=window.findChild<QDialog *>("wall-layer-editor");check(dialog && dialog->isVisible(),"native wall layer editor opens");if(!dialog)return 1;
    auto *table=dialog->findChild<QTableWidget *>("wall-layer-table");auto *walls=dialog->findChild<QComboBox *>("layer-wall");auto *side=dialog->findChild<QComboBox *>("layer-side");auto *add=dialog->findChild<QPushButton *>("layer-add");auto *apply=dialog->findChild<QPushButton *>("layer-apply");
    if(!table || !walls || !side || !add || !apply)return 1;
    walls->setCurrentIndex(0);side->setCurrentIndex(0);
    const auto type=[](QWidget *widget,const QString &value){auto *edit=qobject_cast<QLineEdit *>(widget);if(!edit)edit=widget->findChild<QLineEdit *>();edit->setFocus();QTest::keyClick(edit,Qt::Key_A,Qt::ControlModifier);QTest::keyClicks(edit,value);};
    const auto requested=assembly();const int undo=doc.undo.index();
    for(int row=0;row<requested.size();++row){QTest::mouseClick(add,Qt::LeftButton);const auto layer=requested[row].toObject(),material=layer.value("material").toObject();type(table->cellWidget(row,0),layer.value("name").toString());type(table->cellWidget(row,1),QString::number(layer.value("thickness").toDouble()*1000));type(table->cellWidget(row,2),material.value("name").toString());type(table->cellWidget(row,3),material.value("color").toString());type(table->cellWidget(row,4),QString::number(material.value("roughness").toDouble()));}
    auto *up=dialog->findChild<QPushButton *>("layer-up");auto *down=dialog->findChild<QPushButton *>("layer-down");
    type(table->cellWidget(2,0),"Finish");if(up)QTest::mouseClick(up,Qt::LeftButton);
    check(qobject_cast<QLineEdit *>(table->cellWidget(1,0))->text()=="Finish" && doc.undo.index()==undo,"Move up reorders the focused author row without changing the document");
    if(down)QTest::mouseClick(down,Qt::LeftButton);
    check(qobject_cast<QLineEdit *>(table->cellWidget(2,0))->text()=="Finish","Move down restores the staged layer order");
    QTest::mouseClick(apply,Qt::LeftButton);QApplication::processEvents();check(walllayers::stack(doc.room(),0,true).size()==3 && near(walllayers::total(doc.room(),0,true),.0605) && doc.undo.index()==undo+1,"typed mm and material controls create three real layers as one Undo action");
    check(near(finishedArea(doc.room()),10.4101),"visible native finished floor uses layer thickness");check(dialog->grab().save(out.filePath("01-layer-editor.png")),"capture native authoring controls");
    const auto stable=doc.data();const int beforeInvalid=doc.undo.index();type(table->cellWidget(0,3),"wrong");QTest::mouseClick(apply,Qt::LeftButton);auto *message=dialog->findChild<QLabel *>("layer-error");check(message && !message->text().isEmpty() && doc.data()==stable && doc.undo.index()==beforeInvalid,"invalid material input reports a reason and keeps project intact");
    dialog->close();QApplication::processEvents();check(window.grab().save(out.filePath("02-plan-layers.png")),"capture actual Plan with layered jambs and openings");
    window.setViewMode(ViewMode::MaterialPreview);
    auto *fit=window.findChild<QAction *>("frame-room");const bool fitted=fit!=nullptr;if(fit)fit->trigger();
    check(fitted,"exercise the existing Fit room command");QTest::qWait(200);check(window.viewport()->ready() && window.viewport()->vertexCount()>0,"real layered 3D mesh initializes on the native renderer");std::fprintf(stderr,"Native renderer: %s\n",qPrintable(window.viewport()->gpu()));check(window.grab().save(out.filePath("03-room-layers.png")),"capture real 3D wall core, cladding and finish");
    const auto exported=out.filePath("wall-layers.glb");
    check(window.viewport()->exportBlender(exported,&error),"export actual material-bearing layer meshes through existing GLB path");
    QFile meshFile(exported);const bool readable=meshFile.open(QIODevice::ReadOnly);const auto roots=readable?readGlb(meshFile.readAll(),&error):QVector<GlbRoot>{};QHash<QString,double> volumes;bool normals=true,finishMaterial=false;
    for(const auto &root:roots) {
        for(const auto &material:root.materials)if(material.name=="Lime plaster" && near(material.roughness,.65,1e-5))finishMaterial=true;
        QHash<QString,double> signedVolumes;
        for(int i=0;i+2<root.mesh.size();i+=3) {
            const auto &a=root.mesh[i],&b=root.mesh[i+1],&c=root.mesh[i+2];
            if(a.appearance<0 || a.appearance>=root.materials.size())continue;
            const auto name=root.materials[a.appearance].name;
            if(name!="Board" && name!="Gypsum" && name!="Lime plaster")continue;
            signedVolumes[name]+=(double(a.x)*(double(b.y)*c.z-double(b.z)*c.y)-double(a.y)*(double(b.x)*c.z-double(b.z)*c.x)+double(a.z)*(double(b.x)*c.y-double(b.y)*c.x))/6;
            const QVector3D ab(b.x-a.x,b.y-a.y,b.z-a.z),ac(c.x-a.x,c.y-a.y,c.z-a.z),n(a.nx,a.ny,a.nz);
            normals=normals && QVector3D::dotProduct(QVector3D::crossProduct(ab,ac),n)>=-1e-8;
        }
        for(auto it=signedVolumes.cbegin();it!=signedVolumes.cend();++it)volumes[it.key()]+=std::abs(it.value());
    }
    check(!roots.isEmpty() && near(volumes.value("Board"),7.05*.045,1e-5) && near(volumes.value("Gypsum"),7.05*.0125,1e-5) && near(volumes.value("Lime plaster"),7.05*.003,1e-5),"exported real layer meshes have the same aperture-cut volumes as the model");
    check(normals,"exported layer triangle winding agrees with its outward normals");
    check(finishMaterial,"export retains the author finish material and roughness");
    auto *undoAction=window.findChild<QAction *>("edit-undo");auto *redoAction=window.findChild<QAction *>("edit-redo");if(undoAction)undoAction->trigger();check(!walllayers::enabled(doc.room()) && near(finishedArea(doc.room()),10.64),"Edit Undo removes the complete stack and restores dimensions");if(redoAction)redoAction->trigger();check(doc.data()==stable,"Edit Redo restores ordered layers, materials and opening cuts");
    const auto path=out.filePath("native-layered-room.kriv");check(window.savePath(path) && window.openPath(path) && doc.data()==stable,"native save/open preserves the complete authored assembly");QTest::qWait(120);check(window.grab().save(out.filePath("04-reopened-layers.png")),"capture reopened native layered room");
    const auto top=window.viewport()->project({2,2.7f,.13f}).toPoint();const auto centre=window.viewport()->mapTo(&window,top);
    const auto detail=QRect(centre-QPoint(220,75),QSize(440,150)).intersected(window.rect());
    check(!detail.isEmpty() && window.grab().copy(detail).save(out.filePath("05-layer-top-detail.png")),"capture a native pixel crop of the exposed layer cross-section");
    doc.newModel();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);action->trigger();QTest::qWait(30);
    auto *empty=window.findChild<QDialog *>("wall-layer-editor");auto *emptyApply=empty?empty->findChild<QPushButton *>("layer-apply"):nullptr;
    check(empty && emptyApply && !emptyApply->isEnabled() && empty->findChild<QTableWidget *>("wall-layer-table")->rowCount()==0,"roomless model shows a safe empty layer editor");if(empty)empty->close();
    return check.result();
}
}

namespace kriv {
int runLayerIntegrationSmoke(Window &window,const QString &evidence){
    if(runWallLayerSmoke(window,evidence))return 1;
    Checks check;QDir out(evidence);QString error;auto &doc=window.document();
    check(window.openPath(out.filePath("native-layered-room.kriv")),"open authored v5 through integrated workbench");
    auto lamp=doc.candidate("lamp",{2,1.25});lamp.insert("on",true);lamp.insert("brightness",2.0);
    check(doc.place(lamp),"add an existing catalogue lamp for a readable synthetic render");
    window.setViewMode(ViewMode::Rendered);window.viewport()->fit();QTest::qWait(150);
    check(window.savePath(out.filePath("layered-render-scene.kriv")) && window.viewport()->exportBlender(out.filePath("layered-render-scene.glb"),&error),"save and export the same lit layered scene used for final rendering");
    check(window.grab().save(out.filePath("10-layered-render-preview.png")),"capture the lit native source for the autonomous final frame");
    const auto baseline=doc.data();const auto xmlPath=out.filePath("layered-final-scene.xml");
    check(window.viewport()->exportCycles(xmlPath,{640,400},&error),"standalone Cycles receives the same prepared scene as GLB");
    QFile glb(out.filePath("layered-render-scene.glb"));const bool readable=glb.open(QIODevice::ReadOnly);const auto roots=readable?readGlb(glb.readAll(),&error):QVector<GlbRoot>{};
    QHash<QString,SurfaceMaterial> looks;for(const auto &root:roots)for(const auto &material:root.materials)if(material.name=="Board" || material.name=="Gypsum" || material.name=="Lime plaster")looks.insert(material.name,material);
    QFile xmlFile(xmlPath);const bool xmlReadable=xmlFile.open(QIODevice::ReadOnly);QXmlStreamReader xml(xmlReadable?xmlFile.readAll():QByteArray{});QHash<QString,QString> shaderLayer;QHash<QString,double> volumes;QString shader,state;
    auto numbers=[](const QString &s){QVector<double> result;for(const auto &v:s.split(' ',Qt::SkipEmptyParts))result.append(v.toDouble());return result;};
    bool triangles=true;
    while(!xml.atEnd()){
        xml.readNext();if(!xml.isStartElement())continue;const auto attrs=xml.attributes();
        if(xml.name()=="shader")shader=attrs.value("name").toString();
        if(xml.name()=="principled_bsdf"){
            const auto color=numbers(attrs.value("base_color").toString());const double roughness=attrs.value("roughness").toDouble();
            if(color.size()==3)for(auto it=looks.cbegin();it!=looks.cend();++it)if(near(roughness,it.value().roughness,1e-5) && (QVector3D(color[0],color[1],color[2])-it.value().baseColor).length()<1e-4)shaderLayer.insert(shader,it.key());
        }
        if(xml.name()=="state")state=attrs.value("shader").toString();
        if(xml.name()=="mesh" && shaderLayer.contains(state)){
            const auto points=numbers(attrs.value("P").toString());const auto counts=numbers(attrs.value("nverts").toString());
            triangles=triangles && points.size()%9==0;for(auto count:counts)triangles=triangles && count==3;
            double signedVolume=0;for(int i=0;i+8<points.size();i+=9){const auto *p=points.constData()+i;signedVolume+=(p[0]*(p[4]*p[8]-p[5]*p[7])-p[1]*(p[3]*p[8]-p[5]*p[6])+p[2]*(p[3]*p[7]-p[4]*p[6]))/6;}
            volumes[shaderLayer.value(state)]+=std::abs(signedVolume);
        }
    }
    check(xmlReadable && !xml.hasError() && triangles && near(volumes.value("Board"),7.05*.045,1e-5) && near(volumes.value("Gypsum"),7.05*.0125,1e-5) && near(volumes.value("Lime plaster"),7.05*.003,1e-5),"Cycles triangle volumes preserve the same door and window cuts as Plan and GLB");
    auto *render=window.findChild<QAction *>("final-render");check(render!=nullptr,"integrated native final-render action exists");if(!render)return 1;render->trigger();QTest::qWait(30);
    auto *dialog=window.findChild<FinalRenderDialog *>("final-render-dialog");if(!dialog)return 1;
    const auto frame=out.absoluteFilePath("layered-final-frame.png");QFile::remove(frame);
    dialog->findChild<QLineEdit *>("render-output")->setText(frame);
    dialog->findChild<QSpinBox *>("render-width")->setValue(640);dialog->findChild<QSpinBox *>("render-height")->setValue(400);dialog->findChild<QSpinBox *>("render-samples")->setValue(32);dialog->findChild<QSpinBox *>("render-threads")->setValue(2);
    QSignalSpy finished(dialog,&FinalRenderDialog::completed);QTest::mouseClick(dialog->findChild<QPushButton *>("render-start"),Qt::LeftButton);
    QElapsedTimer timer;timer.start();while(finished.isEmpty() && timer.elapsed()<120000)QTest::qWait(10);
    const QImage frameImage(frame);const bool rendered=!finished.isEmpty() && finished.first().at(0).toBool() && !frameImage.isNull();
    check(rendered && frameImage.size()==QSize(640,400),"real standalone CPU Cycles renders the layered room from the native action");
    check(doc.data()==baseline,"final rendering does not migrate or edit the v5 project");
    check(dialog->grab().save(out.filePath("08-layered-final-dialog.png")),"capture native final-render result and controls");dialog->reject();
    // Existing paint should attach to the last physical surface, not the buried core.
    auto *brush=window.findChild<QAction *>("paint-wall-side");const int beforePick=doc.undo.index();
    if(brush && !brush->isChecked()) { brush->trigger(); }
    window.viewport()->fit();QTest::qWait(80);
    QTest::mouseClick(window.viewport(),Qt::LeftButton,Qt::NoModifier,window.viewport()->project({.3f,1.2f,.1605f}).toPoint());
    window.viewport()->showWallPalette();QTest::qWait(30);auto *palette=window.viewport()->findChild<QWidget *>("wall-palette");auto *fill=palette?palette->findChild<QPushButton *>("fill-wall-side"):nullptr;
    check(brush && fill && fill->isEnabled(),"native picking selects the outermost physical finish for existing paint controls");if(palette)palette->hide();if(brush && brush->isChecked())brush->trigger();
    while(doc.undo.index()>beforePick) { doc.undo.undo(); }
    check(doc.data()==baseline,"picking/brush verification restores the exact layered baseline");
    const auto beforePaint=window.viewport()->grabFramebuffer();const int paintIndex=doc.undo.index();
    check(doc.setWallFill({0,1},QColor("#a04438"),&error),"existing wall fill applies to a layered wall side");QTest::qWait(80);
    check(window.viewport()->grabFramebuffer()!=beforePaint && near(walllayers::total(doc.room(),0,true),.0605),"paint changes the exposed finish without changing physical thickness");
    check(window.viewport()->exportCycles(out.filePath("painted-layered-scene.xml"),{640,400},&error) && window.viewport()->exportBlender(out.filePath("painted-layered-room.glb"),&error),"layered paint remains in both export paths");
    doc.undo.undo();check(doc.undo.index()==paintIndex && doc.data()==baseline,"one Undo restores the unpainted layered assembly");
    const auto layeredBaseline=doc.data();const auto authoredLayers=doc.room().value("wallLayers");
    auto *nodeEntry=window.findChild<QAction *>("open-light-graph");check(nodeEntry!=nullptr,"combined workspace exposes native lighting nodes beside physical layers");if(!nodeEntry)return 1;
    nodeEntry->trigger();QTest::qWait(80);auto *nodeDock=window.findChild<QWidget *>("native-light-graph");
    check(nodeDock && nodeDock->isVisible() && doc.data()==layeredBaseline,"opening native nodes preserves the authored v5 layered room");
    const int graphUndo=doc.undo.index();
    check(doc.setLightGraph(defaultLightGraph()) && doc.room().value("wallLayers")==authoredLayers && doc.undo.index()==graphUndo+1,"committing a light graph preserves layers as one document Undo action");
    doc.undo.undo();const bool exactUndo=doc.data()==layeredBaseline;doc.undo.redo();
    check(exactUndo && doc.room().value("wallLayers")==authoredLayers && doc.room().value("lightGraph").toObject()==defaultLightGraph(),"Undo and Redo preserve the shared layered geometry and lighting graph");
    const auto combined=doc.data();
    check(window.savePath(out.filePath("layered-node-room.kriv")) && window.openPath(out.filePath("layered-node-room.kriv")) && doc.data()==combined && window.grab().save(out.filePath("11-layered-light-graph.png")),"native v5 save and reopen retains physical layers and nodes together");
    if(nodeDock)nodeDock->hide();
    check(makeAreaFixture(doc,&error) && doc.setAreaZones(areaFixtureZones(),&error),"load explicit synthetic interior and balcony polygons");window.setViewMode(ViewMode::Plan);window.plan()->fit();window.propertiesDock()->show();if(auto *tabs=window.findChild<QTabWidget *>("properties-tabs"))tabs->setCurrentIndex(0);QTest::qWait(60);
    auto *metrics=window.findChild<QLabel *>("finished-area-metrics");const auto totals=areazones::report(doc.room());
    check(near(totals.total,33.75) && near(totals.interior,30) && near(totals.balcony,3.75) && metrics && metrics->text().contains("Interior: 30.00") && metrics->text().contains("Balcony: 3.75"),"same scene reports total, interior and balcony separately with no area correction");
    check(window.savePath(out.filePath("explicit-area-zones.kriv")) && window.openPath(out.filePath("explicit-area-zones.kriv")) && near(areazones::report(doc.room()).interior,30),"explicit area classification survives native v5 save and reopen");
    check(window.grab().save(out.filePath("09-explicit-area-zones.png")),"capture native area breakdown from explicit data");
    std::fprintf(stderr,"Integrated wall/area/render ");return check.result();
}
}

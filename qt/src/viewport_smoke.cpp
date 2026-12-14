// SPDX-License-Identifier: MIT
#include "viewport_smoke.hpp"
#include "wall_roll.hpp"
#include "window.hpp"
#include "viewport.hpp"
#include "view_navigation.hpp"
#include "plan.hpp"
#include <QAction>
#include <QApplication>
#include <QCursor>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QFile>
#include <QJsonDocument>
#include <QMouseEvent>
#include <QTest>
#include <QTabBar>
#include <QToolButton>
#include <cmath>
#include <stdexcept>
namespace kriv {
int runViewportSmoke(Window &window,const QString &destination) {
    int passed=0;auto check=[&](bool ok,const char *name){if(!ok)throw std::runtime_error(name);++passed;qInfo().noquote()<<"PASS"<<name;};
    const auto wait=[](){QTest::qWait(130);};
    auto clickAction=[&](const char *name){auto *action=window.findChild<QAction *>(name);if(!action)throw std::runtime_error(name);for(auto *button:window.findChildren<QToolButton *>())if(button->isVisible()&&button->defaultAction()==action){QTest::mouseClick(button,Qt::LeftButton);return;}throw std::runtime_error("Camera tool has no visible button");};
    try {
        QDir out(destination);check(out.mkpath("."),"output directory");auto &d=window.document();auto *v=window.viewport();QString error;
        auto *policy=window.findChild<QAction *>("placement-policy");
        check(policy && !policy->isChecked() && !d.plannerPlacement(),"fresh editor uses Free");
        policy->trigger();
        d.newModel();check(d.newRoom({{0,0},{6,0},{6,5},{0,5}},&error),"synthetic closed room");
        auto table=d.candidate("table",{3.6,2.5});table["w"]=1.8;table["d"]=1.2;table["h"]=.75;check(d.place(table),"table on floor");const auto tableId=d.selection();
        auto lamp=d.candidate("lamp",{1.4,2.5});lamp["w"]=.3;lamp["d"]=.3;lamp["h"]=.48;check(d.place(lamp),"lamp on floor");const auto lampId=d.selection();
        window.resize(1280,900);window.setViewMode(ViewMode::MaterialPreview);v->fit();wait();check(v->ready(),"native OpenGL viewport ready");
        auto *grid=window.findChild<QAction *>("show-grid");check(grid && grid->isEnabled() && grid->isChecked(),"grid action available in 3D");wait();const auto withGrid=v->grabFramebuffer();clickAction("show-grid");wait();const auto withoutGrid=v->grabFramebuffer();
        check(withGrid!=withoutGrid && !v->gridVisible(),"grid changes the actual 3D framebuffer");
        const auto floor=(v->project({3.f,0,3.5f})*v->devicePixelRatioF()).toPoint();
        const QRect sample(floor-QPoint(18,18),QSize(37,37));
        check(withGrid.rect().contains(sample) && withGrid.copy(sample)==withoutGrid.copy(sample),
              "material preview grid does not cross the finished floor");
        clickAction("show-grid");wait();window.grab().save(out.filePath("isometric.png"));
        // A close view of the lamp puts the orbit camera off centre but inside
        // the perimeter. No exterior wall should be classified as a cutaway.
        auto exportedCutaway=[&](const QString &name){
            const auto path=out.filePath(name);
            check(v->exportBlender(path,&error),"export current view with wall visibility");
            QFile file(path);
            check(file.open(QIODevice::ReadOnly),"current view GLB opens");
            return file.readAll().contains("Cutaway_Architecture");
        };
        check(exportedCutaway("room-overview.glb"),"outside overview cuts away the near walls");
        v->frameSelection();wait();
        const auto closeEye=v->cameraPosition();
        check(outline(d.room()).containsPoint({closeEye.x(),closeEye.z()},Qt::OddEvenFill),
              "framing a small lamp moves the eye inside the room perimeter");
        check(!exportedCutaway("lamp-closer.glb"),"framing an object inside keeps the walls behind it");
        v->fit();wait();
        auto *nav=v->findChild<ViewNavigation *>("view-navigation");check(nav&&nav->isVisible(),"separate XYZ navigator is visible");
        const auto state=d.data();
        for(int axis=0;axis<3;++axis)for(int sign:{-1,1}){v->isometricView();wait();QTest::mouseClick(nav,Qt::LeftButton,{},nav->axisPoint(axis,sign).toPoint());wait();QVector3D expected;expected[axis]=sign;check(v->orthographic()&&QVector3D::dotProduct(v->viewDirection(),expected)>.99,"six signed axes are not inverted");}
        v->isometricView();wait();QTest::mouseClick(nav,Qt::LeftButton,{},nav->axisPoint(0,1).toPoint());wait();
        check(v->orthographic()&&QVector3D::dotProduct(v->viewDirection(),{1,0,0})>.99,"positive X click selects orthographic X");window.grab().save(out.filePath("axis-x.png"));
        QTest::mouseClick(nav,Qt::LeftButton,{},nav->axisPoint(0,1).toPoint());wait();check(v->viewDirection().x()<-.99,"aligned axis click reverses view");
        QTest::mouseDClick(nav,Qt::LeftButton,{},QPoint(56,53));wait();
        check(!v->orthographic(),"double-click on the navigator restores perspective");
        auto *resetView=window.findChild<QAction *>("restore-perspective");
        check(resetView && resetView->shortcut()==QKeySequence("Alt+0"),"perspective command has its own binding");
        v->axisView(2,1);window.activateWindow();v->setFocus();wait();
        QTest::keyClick(v,Qt::Key_0,Qt::AltModifier);wait();
        check(!v->orthographic() && d.data()==state,"perspective shortcut changes the camera only");
        const auto direction=v->viewDirection();QTest::mousePress(nav,Qt::LeftButton,{},QPoint(55,52));QTest::mouseMove(nav,QPoint(70,61),30);QTest::mouseRelease(nav,Qt::LeftButton,{},QPoint(70,61));wait();
        check((v->viewDirection()-direction).length()>.02 && d.data()==state,"navigator orbit changes camera only");v->isometricView();wait();
        const auto orbitDirection=v->viewDirection();clickAction("tool-orbit-camera");QTest::mousePress(v,Qt::LeftButton,{},QPoint(150,150));QTest::mouseMove(v,QPoint(175,165),30);QTest::mouseRelease(v,Qt::LeftButton,{},QPoint(175,165));wait();
        check((v->viewDirection()-orbitDirection).length()>.02&&d.data()==state,"visible Orbit tool works without selecting furniture");
        const auto panEye=v->cameraPosition();clickAction("tool-pan-camera");QTest::mousePress(v,Qt::LeftButton,{},QPoint(150,150));QTest::mouseMove(v,QPoint(185,150),30);QTest::mouseRelease(v,Qt::LeftButton,{},QPoint(185,150));wait();
        check((v->cameraPosition()-panEye).length()>.02&&d.data()==state,"visible Pan tool moves camera only");
        auto *pointer=window.findChild<QToolButton *>("quick-planner-select");
        auto *aux=window.findChild<QToolButton *>("direct-tool-move-object");
        const auto edits=d.undo.index();
        d.select({});v->fit();v->isometricView();wait();
        auto start=v->project({1.4f,.48f*.85f,2.5f}).toPoint();auto finish=v->project({3.6f,.75f,2.5f}).toPoint();
        check(pointer && pointer->isVisible() && !pointer->isChecked() && aux && aux->isVisible() &&
              pointer->defaultAction()==aux->defaultAction(),"empty Planner has a left selector beside Pan and the same action below");
        QTest::mouseClick(v,Qt::LeftButton,{},start);
        check(d.selection().isEmpty() && v->cameraToolActive(),"Pan remains intentional until dismissed");
        QTest::mouseClick(pointer,Qt::LeftButton);
        QTest::mouseClick(v,Qt::LeftButton,{},start);
        check(d.selection()==lampId && pointer->isChecked() && aux->isChecked(),"left selector returns directly from Pan to normal picking");
        clickAction("tool-orbit-camera");QTest::keyClick(v,Qt::Key_Escape);
        check(pointer->isChecked(),"Esc leaves Orbit");
        clickAction("tool-pan-camera");policy->trigger();wait();
        check(!pointer->isVisible() && !v->cameraToolActive(),"switching to Free exits Pan");
        clickAction("tool-orbit-camera");policy->trigger();wait();
        check(pointer->isVisible() && pointer->isChecked() && d.data()==state && d.undo.index()==edits,
              "switching back to Planner exits Orbit without editing the model");
        const auto before=d.data();const int undoBefore=d.undo.index();QTest::mousePress(v,Qt::LeftButton,{},start);QTest::mouseMove(v,finish,80);wait();
        const auto preview=v->placementPreview();qInfo()<<"surface preview"<<preview;
        check(!preview.isEmpty()&&std::abs(preview["y"].toDouble()-.75)<.0001,"drag finds table support before release");
        check(d.data()==before&&d.undo.index()==undoBefore,"live preview does not mutate document or Undo");window.grab().save(out.filePath("lamp-support-preview.png"));
        QTest::mouseRelease(v,Qt::LeftButton,{},finish);wait();check(d.selection()==lampId&&std::abs(d.selectedObject()["y"].toDouble()-.75)<.0001,"mouse release places lamp on table");
        check(d.undo.index()==undoBefore+1,"one drop creates one Undo command");const auto supported=d.data();d.undo.undo();check(d.data()==before,"one Undo restores the whole drop");d.undo.redo();check(d.data()==supported,"Redo restores support height");
        window.grab().save(out.filePath("lamp-on-table.png"));
        QFile model(":/assets/woven-chair.glb");check(model.open(QIODevice::ReadOnly),"public local GLB fixture opens");auto prepared=d.prepareFurniture(model.readAll(),0,1,"Test model",&error);check(bool(prepared),"prepare public GLB furniture");
        prepared->item["w"]=.22;prepared->item["d"]=.22;prepared->item["h"]=.3;
        CatalogAssetDrag mime(*prepared);const auto dropPoint=v->project({4.15f,.75f,2.5f}).toPoint();
        QDragEnterEvent enter(dropPoint,Qt::CopyAction,&mime,Qt::LeftButton,{});QApplication::sendEvent(v,&enter);
        QDragMoveEvent drag(dropPoint,Qt::CopyAction,&mime,Qt::LeftButton,{});QApplication::sendEvent(v,&drag);wait();
        check(std::abs(v->placementPreview()["y"].toDouble()-.75)<.0001,"native library drag preview uses table support");
        const int importUndo=d.undo.index();QDropEvent drop(dropPoint,Qt::CopyAction,&mime,Qt::LeftButton,{});QApplication::sendEvent(v,&drop);wait();
        check(drop.isAccepted()&&d.objects().size()==3&&std::abs(d.selectedObject()["y"].toDouble()-.75)<.0001&&d.undo.index()==importUndo+1,"local GLB drop preserves support height and creates one object and Undo");
        d.undo.undo();check(d.data()==supported,"GLB drop Undo restores the scene and embedded asset data");d.select(lampId);
        const int cleanIndex=d.undo.index();CatalogAssetDrag invalidMime(*prepared);const auto outside=v->project({7,0,2.5f}).toPoint();
        QDragEnterEvent invalidEnter(outside,Qt::CopyAction,&invalidMime,Qt::LeftButton,{});QApplication::sendEvent(v,&invalidEnter);
        QDropEvent invalidDrop(outside,Qt::CopyAction,&invalidMime,Qt::LeftButton,{});QApplication::sendEvent(v,&invalidDrop);
        check(d.data()==supported&&d.undo.index()==cleanIndex,"invalid library drop changes neither document nor Undo");
        QDragEnterEvent cancelEnter(dropPoint,Qt::CopyAction,&invalidMime,Qt::LeftButton,{});QApplication::sendEvent(v,&cancelEnter);QTest::keyClick(v,Qt::Key_Escape);QDragLeaveEvent leave;QApplication::sendEvent(v,&leave);
        check(v->placementPreview().isEmpty()&&d.data()==supported&&d.undo.index()==cleanIndex,"cancelled library preview leaves the project intact");
        auto *workspaces=window.findChild<QTabBar *>("workspace-tabs");
        for (int tab:{0,1}) {
            QTest::mouseClick(workspaces,Qt::LeftButton,{},workspaces->tabRect(tab).center());wait();
            check(d.plannerPlacement() && d.data()==supported && d.selection()==lampId,
                  "Plan and Modeling preserve active policy, object and scene");
        }
        policy->trigger();
        check(!d.plannerPlacement() && d.data()==supported,"switch to Free does not change scene");
        auto moved=d.selectedObject();start=v->project({float(moved["x"].toDouble()),float(moved["y"].toDouble()+.48*.85),float(moved["z"].toDouble())}).toPoint();
        QTest::mousePress(v,Qt::LeftButton,{},start);QTest::mouseMove(v,start+QPoint(25,-50),80);wait();
        check(!v->placementPreview().isEmpty()&&std::abs(v->placementPreview()["y"].toDouble()-.75)>.01,"Free drag changes height without support snapping");
        // Read the GL target, not a second, independently painted child.
        // The white centre ring is 13 logical pixels from the live pivot.
        const auto ringAt=[v](const QJsonObject &pose) {
            const auto frame=v->grabFramebuffer();
            const auto centre=v->project({float(pose["x"].toDouble()),float(pose["y"].toDouble()+pose["h"].toDouble()*.5),
                                          float(pose["z"].toDouble())});
            int matches=0;
            for(int i=0;i<72;++i) {
                QLineF ray(centre,centre+QPointF(13.,0));ray.setAngle(i*5);
                const auto pixel=(ray.p2()*v->devicePixelRatioF()).toPoint();
                if(!frame.valid(pixel))continue;
                const auto c=frame.pixelColor(pixel);
                if(qMin(c.red(),qMin(c.green(),c.blue()))>=195)++matches;
            }
            return matches>18;
        };
        check(ringAt(v->placementPreview()),"Free ring follows the moving body before mouse release");
        QTest::keyClick(v,Qt::Key_Escape);QTest::mouseRelease(v,Qt::LeftButton,{},start+QPoint(25,-50));check(d.data()==supported,"Esc cancels unfinished free drag");
        QTest::mousePress(v,Qt::MiddleButton,Qt::ShiftModifier,start);
        const auto panned=start+QPoint(60,22);
        QMouseEvent pan(QEvent::MouseMove,panned,v->mapToGlobal(panned),Qt::NoButton,Qt::MiddleButton,Qt::ShiftModifier);
        QApplication::sendEvent(v,&pan);
        check(ringAt(d.selectedObject()) && d.data()==supported,"active camera pan and the pivot share one frame");
        QTest::mouseRelease(v,Qt::MiddleButton,Qt::ShiftModifier,panned);
        v->fit();v->isometricView();wait();
        start=v->project({float(moved["x"].toDouble()),float(moved["y"].toDouble()+.48*.85),float(moved["z"].toDouble())}).toPoint();
        QCursor::setPos(v->mapToGlobal(start));QTest::keyClick(v,Qt::Key_G);QTest::keyClick(v,Qt::Key_Y);QTest::mouseMove(v,start+QPoint(0,-50),80);wait();
        auto axis=v->placementPreview();check(!axis.isEmpty()&&axis["x"]==moved["x"]&&axis["z"]==moved["z"]&&std::abs(axis["y"].toDouble()-.75)>.01,"G then Y moves only vertical axis");
        QTest::keyClick(v,Qt::Key_Return);check(d.undo.index()==undoBefore+2,"axis movement commits as one action");d.undo.undo();check(d.data()==supported,"axis Undo restores supported lamp");
        auto previewAxis=[&] {
            QCursor::setPos(v->mapToGlobal(start));
            QTest::keyClick(v,Qt::Key_G);QTest::keyClick(v,Qt::Key_Y);
            QTest::mouseMove(v,start+QPoint(0,30),80);wait();
            check(!v->placementPreview().isEmpty(),"move preview active before context change");
        };
        previewAxis();
        policy->trigger();
        QTest::keyClick(v,Qt::Key_Return);
        check(d.plannerPlacement()&&d.data()==supported && v->placementPreview().isEmpty() && d.undo.index()==undoBefore+1,
              "switch to Planner discards the pending Free move without committing it");
        policy->trigger();
        previewAxis();
        d.undo.undo();
        QTest::keyClick(v,Qt::Key_Return);
        check(d.data()==before && v->placementPreview().isEmpty() && d.undo.canRedo(),
              "Undo during G cancels the stale preview and retains Redo");
        d.undo.redo();
        d.select(lampId);
        policy->trigger();check(d.plannerPlacement()&&d.data()==supported,"return to Planner preserves scene");
        auto *transform=window.findChild<QAction *>("exact-transform");check(transform&&transform->isEnabled()&&transform->shortcut()==QKeySequence("Ctrl+T"),"exact Transform remains available");
        check(d.save(out.filePath("supported-room.kriv"),&error),"save supported furniture");Document reopened;check(reopened.load(out.filePath("supported-room.kriv"),&error)&&reopened.data()==d.data(),"reopen preserves exact placement");
        const auto beforeInside=d.data();const auto selectionInside=d.selection();check(v->placeCamera({1,1},{3,2},1.25),"inside camera placed in synthetic room");wait();const auto insideEye=v->cameraPosition();
        QTest::mousePress(nav,Qt::LeftButton,{},QPoint(55,52));QTest::mouseMove(nav,QPoint(72,61),30);QTest::mouseRelease(nav,Qt::LeftButton,{},QPoint(72,61));wait();
        check(v->insideCamera()&&(v->cameraPosition()-insideEye).length()<.0001&&d.data()==beforeInside&&d.selection()==selectionInside,"inside navigator turns in place without changing scene or selection");
        v->axisView(1,1);wait();check(v->exportCycles(out.filePath("orthographic.xml"),{640,400},&error),"orthographic Cycles scene exports without changing geometry");QFile xml(out.filePath("orthographic.xml"));check(xml.open(QIODevice::ReadOnly),"orthographic export opens");check(xml.readAll().contains("type=\"orthographic\""),"axis projection is preserved in final renderer input");
        check(v->saveCameraView(),"bookmark the signed orthographic view");
        v->isometricView();wait();
        check(v->recallCameraView() && v->orthographic(),"camera recall retains orthographic projection");
        d.undo.undo();
        check(d.data()==supported,"removing the new bookmark with Undo leaves the room intact");
        v->isometricView();wait();
        check(d.setOpening({0,-1,false},{{"offset",1.5},{"width",.9},{"height",2.1}},&error),
              "ordinary hinged door added");
        check(v->placeCamera({1.5,2},{1.5,0},1.25),"camera faces the door");wait();
        const auto shut=d.data();
        const auto doorHistory=d.undo.index();
        QTest::mouseClick(v,Qt::LeftButton,{},v->project({1.5f,1.2f,0}).toPoint());wait();
        check(d.undo.index()==doorHistory+1 && d.room()["doors"].toArray().first().toObject()["angle"]==90,
              "one Planner click opens a native door without an imported motion");
        d.undo.undo();
        check(d.data()==shut,"door Undo restores original opening metadata");
        check(d.place(d.candidate("chair",{1.4,.5})),"place a real obstacle inside the swing");
        const auto blocked=d.data();
        const auto blockedIndex=d.undo.index();
        check(!d.toggleDoor({0,0,false},&error) && !error.isEmpty() && d.data()==blocked && d.undo.index()==blockedIndex,
              "blocked swing leaves the plan and history untouched");
        // A turned wall textile keeps its own edges, not the axis-aligned
        // extrusion of its plan footprint. Sample the actual front top seam.
        check(d.newRectangle(12.,12.,3.4,.2,&error) && d.addPartition({-3.,0.},{3.,0.},&error),
              "room with a second face for the textile");
        auto hanging=d.wallPlacement(d.candidate("rug",{}),4,false,&error);
        setToolRotation(hanging,true,45.);
        check(d.place(hanging) && v->placeCamera({0,5.15},{0,0},1.7),"camera facing a tilted rug");wait();
        const auto beforeSlide=d.data();
        const auto grip=v->project({0,1.7f,float(hanging["z"].toDouble())}).toPoint()+QPoint(-22,7);
        const auto slide=grip+QPoint(56,8);
        QTest::mousePress(v,Qt::LeftButton,{},grip);
        QMouseEvent dragTextile(QEvent::MouseMove,slide,v->mapToGlobal(slide),Qt::NoButton,Qt::LeftButton,Qt::ControlModifier);
        QApplication::sendEvent(v,&dragTextile);wait();
        const auto slidePose=v->placementPreview();
        check(wallRoll(slidePose)==45. && slidePose["x"]!=hanging["x"] && d.data()==beforeSlide,"wall slide preserves roll until release");
        const auto image=v->grabFramebuffer();
        int covered=0;
        for(int i=-12;i<=12;++i){
            const auto along=i*slidePose["w"].toDouble()/28.,up=slidePose["h"].toDouble()*.5;
            const auto edge=v->project({float(slidePose["x"].toDouble()+(along-up)/std::sqrt(2.)),
                                        float(slidePose["y"].toDouble()+up+(along+up)/std::sqrt(2.)),
                                        float(slidePose["z"].toDouble()+slidePose["d"].toDouble()*.5)});
            const auto at=(edge*v->devicePixelRatioF()).toPoint();
            bool hit=false;
            for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
                const auto pixel=at+QPoint(x,y);
                if(!image.valid(pixel))continue;
                const auto c=image.pixelColor(pixel);
                if(c.green()>165 && c.green()-c.red()>24 && c.blue()-c.red()>16)hit=true;
            }
            if(hit)++covered;
        }
        check(covered>=19,"held wall guide tracks the actual rotated top edge in the GL frame");
        QTest::keyClick(v,Qt::Key_Escape);QTest::mouseRelease(v,Qt::LeftButton,{},slide);
        check(d.data()==beforeSlide,"cancelling a wall slide retains the exact rotated placement");
        QFile report(out.filePath("result.json"));check(report.open(QIODevice::WriteOnly),"native report opens");report.write(QJsonDocument(QJsonObject{{"passed",true},{"checks",passed},{"gpu",v->gpu()},{"scope","native viewport, no CPU rendering"}}).toJson());
        d.undo.setClean();qInfo()<<"PASS viewport navigation and surface placement";return 0;
    } catch(const std::exception &e){qCritical()<<"FAIL viewport:"<<e.what();return 1;}
}
}

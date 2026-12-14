// SPDX-License-Identifier: MIT
#include "partition_delete_smoke.inc"
// Runs inside the real Qt workspace, on an isolated CI display only.
static void exerciseWallView(Window &w,const QDir &out) {
    auto check=[](bool ok,const char *why){if(!ok)throw std::runtime_error(why);qInfo()<<"PASS"<<why;};
    auto &d=w.document();auto *v=w.viewport();
    QString error;
    check(d.newRoom({{0,0},{8,0},{8,4},{4,4},{4,7},{0,7}},&error)
        && d.addPartition({3,0},{3,7},&error) && d.addPartition({4,0},{4,4},&error)
        && d.setOpening({6,0,false},{{"offset",2},{"width",.9},{"height",2.1}},&error),
        "L plan with corridor and a shared wall door");
    check(d.place(d.candidate("desk",{1.5,2})) && d.place(d.candidate("sofa",{6,2})),"furniture in two distinct rooms");
    const auto sofa=d.selection();d.select({});
    w.setViewMode(ViewMode::MaterialPreview);v->fit();v->isometricView();QTest::qWait(280);
    auto *walls=w.findChild<QComboBox *>("wall-visibility");
    auto *rooms=w.findChild<QMenu *>("focus-room");
    auto *viewMenu=w.findChild<QMenu *>("view-commands");
    auto *wallBar=v->findChild<QWidget *>("wall-view-controls");
    auto frame=[&](const char *name){QTest::qWait(200);check(w.grab().save(out.filePath(name)),"captured editor wall mode");};
    const auto before=d.data();const int history=d.undo.index();
    auto scene=[&](){
        const auto path=out.filePath("visibility.glb");check(v->exportBlender(path,&error),"export intact GLB");
        QFile file(path);check(file.open(QIODevice::ReadOnly),"GLB readable");return file.readAll();
    };
    const auto intact=scene();
    check(walls && walls->isVisible() && rooms && viewMenu && viewMenu->actions().contains(rooms->menuAction())
          && rooms->menuAction()->isVisible() && wallBar && !wallBar->isVisible() && v->focusRooms().size()==3,
          "3D header and three separate rooms under View, not an idle floating control");
    const auto byAngle=v->grabFramebuffer();
    QTest::keyClick(walls,Qt::Key_Down);frame("walls-all.png");const auto all=v->grabFramebuffer();
    check(v->wallMode()==Viewport::AllWalls && all!=byAngle && scene()==intact,"All walls differs from By angle, same GLB");
    v->setFocus();QTest::keyClick(v,Qt::Key_C,Qt::ShiftModifier);QTest::qWait(150);
    check(v->wallMode()==Viewport::Section && !QApplication::activeModalWidget(),"Shift+C starts a live section without a dialog");
    const auto old=v->sectionOffset();
    auto pt=v->sectionHandle().toPoint();
    QTest::mousePress(v,Qt::LeftButton,{},pt);QTest::mouseMove(v,pt+QPoint(36,0),30);
    QTest::mouseRelease(v,Qt::LeftButton,{},pt+QPoint(36,0));frame("walls-section.png");
    check(v->wallMode()==Viewport::Section && std::abs(v->sectionOffset()-old)>.01,"in-view section grip drags the existing clip plane");
    auto *flip=w.findChild<QToolButton *>("cut-flip"),*reset=w.findChild<QToolButton *>("cut-reset");
    QTest::mouseClick(reset,Qt::LeftButton);QTest::qWait(100);
    const auto centre=v->sectionHandle().toPoint();
    auto drag=[v](QPoint from,QPoint by) {
        QTest::mousePress(v,Qt::LeftButton,{},from);QTest::mouseMove(v,from+by,40);
        QTest::mouseRelease(v,Qt::LeftButton,{},from+by);QTest::qWait(120);
    };
    drag(centre+QPoint(0,-39),{70,0});
    check(std::abs(v->sectionYaw()-35)<.01,"rotation arc turns plane by 35 degrees");
    drag(v->sectionHandle().toPoint()+QPoint(-50,0),{0,-24});
    check(std::abs(v->sectionTilt()-12)<.01,"second arc tilts by 12 degrees");
    const auto from=v->sectionOffset();
    const auto n=QVector3D(.80125,.20791,.56104);
    const auto axis=v->project(QVector3D(4,1.26,3.5)+n)-v->project(QVector3D(4,1.26,3.5));
    drag(v->sectionHandle().toPoint(),(-1.8*axis).toPoint());
    const auto low=v->sectionOffset();
    drag(v->sectionHandle().toPoint(),(3.3*axis).toPoint());
    check(low<from-1. && v->sectionOffset()>from+.4,"moving the tilted plane sweeps both partition centres");
    frame("walls-rotated.png");
    const auto cut=v->grabFramebuffer();
    QTest::mouseClick(flip,Qt::LeftButton);QTest::qWait(100);
    check(v->sectionReversed() && cut!=v->grabFramebuffer() && scene()==intact,"flip changes the view but not the exported geometry or camera");
    QTest::mouseClick(reset,Qt::LeftButton);
    check(!v->sectionReversed() && std::abs(v->sectionOffset()-old)<.0001,"reset restores the original cut");
    v->axisView(1,1);QTest::qWait(200);
    auto pickSofa=[&]{QTest::mouseClick(v,Qt::LeftButton,{},v->project({6,.45f,2}).toPoint());QTest::qWait(80);};
    pickSofa();check(d.selection().isEmpty(),"clipped sofa cannot receive picks");
    QTest::mouseClick(flip,Qt::LeftButton);QTest::qWait(100);pickSofa();
    check(d.selection()==sofa,"the same sofa is selectable from the visible side");d.select({});
    QTest::keyClick(walls,Qt::Key_Home);v->axisView(0,1);QTest::qWait(180);
    int left=-1,right=-1;
    auto chooseRoom=[&](int index,bool mouse){
        rooms->popup(walls->mapToGlobal(QPoint(0,walls->height())));QTest::qWait(100);
        check(rooms->actions().size()==4,"All rooms and three targets are available");
        auto *option=rooms->actions().at(index);
        if(mouse)QTest::mouseClick(rooms,Qt::LeftButton,{},rooms->actionGeometry(option).center());
        else {rooms->setActiveAction(option);QTest::keyClick(rooms,Qt::Key_Return);}
        QTest::qWait(100);
        check(v->focusIndex()==index-1 && !wallBar->isVisible(),"picked a camera target without a floating menu");
    };
    for(int i=1;i<=v->focusRooms().size();++i) {
        chooseRoom(i,i==1);
        if(v->wallOmitted(6) && v->wallOmitted(7))left=i;
        if(!v->wallOmitted(6) && !v->wallOmitted(7))right=i;
        check(!v->wallOmitted(5),"far wall never vanishes while looking from +X");
    }
    check(left>0 && right>0,"focus switches near and far rooms across corridor");
    chooseRoom(0,false);chooseRoom(left,true);
    v->isometricView();v->orbitBy({-30,12});frame("walls-focus.png");
    check(!v->wallOmitted(5) && !v->wallOmitted(0),"orbit preserves both far boundaries");
    v->axisView(0,-1);QTest::qWait(160);
    check(!v->wallOmitted(6) && !v->wallOmitted(7) && v->wallOmitted(5),"orbit to the opposite side restores the partitions");
    auto *eye=w.findChild<QToolButton *>("eye-wall-6");check(eye,"wall visibility button available");
    eye->click();check(v->manuallyHidden(6),"one partition hidden independently");
    QTest::keyClick(walls,Qt::Key_Down);QTest::qWait(100);
    check(!v->wallOmitted(6) && !v->wallOmitted(5),"All walls restores focused and manually hidden geometry");
    w.setViewMode(ViewMode::Plan);
    QTest::qWait(150);
    check(!walls->isVisible(),"wall mode selector is hidden in Plan");
    check(d.data()==before,"all wall modes leave the document untouched");
    check(d.undo.index()==history,"all wall modes leave undo history untouched");

    // Arrange on the visible side of an inclined cut. Move across the clipped
    // support first, then release on the visible tabletop in the same drag.
    w.findChild<QAction *>("placement-policy")->setChecked(true);
    d.newModel();
    check(d.newRoom({{0,0},{6,0},{6,5},{0,5}},&error),"furnishing room");
    check(d.addPartition({3.15,0},{3.15,5},&error),"partition across both the move and the cut");
    auto table=d.candidate("table",{2.15,2.5});
    table["w"]=1.5;table["d"]=1.2;table["h"]=.75;
    check(d.place(table),"visible table");
    auto farDesk=d.candidate("desk",{4.8,2.5});farDesk["h"]=.93;
    check(d.place(farDesk),"second table behind plane");
    auto lamp=d.candidate("lamp",{.85,2.5});
    lamp["w"]=.3;lamp["h"]=.48;lamp["d"]=.3;
    check(d.place(lamp),"start with a movable lamp on the floor");
    const auto original=d.data();const int base=d.undo.index();const auto id=d.selection();
    w.setViewMode(ViewMode::MaterialPreview);v->fit();v->isometricView();QTest::qWait(200);
    v->setFocus();QTest::keyClick(v,Qt::Key_C,Qt::ShiftModifier);QTest::qWait(150);
    drag(v->sectionHandle().toPoint()+QPoint(0,-39),{70,0});
    drag(v->sectionHandle().toPoint()+QPoint(-50,0),{0,-24});
    const auto offset=v->sectionOffset();
    auto *handles=w.findChild<QToolButton *>("section-handles");
    check(handles && handles->isVisible() && handles->isChecked(),"handles available on release");
    v->axisView(1,1);QTest::qWait(220);
    const auto start=v->project({.85f,.41f,2.5f}).toPoint();
    const auto hidden=v->project({4.8f,.93f,2.5f}).toPoint();
    const auto end=v->project({2.15f,.75f,2.5f}).toPoint();
    // Keep the guide visible for a first sweep. Neither the drawn plane
    // nor the cut partition may act as a shelf. Escape cancels this drag.
    const auto crossing=v->project({3.15f,.75f,2.5f}).toPoint();
    QTest::mousePress(v,Qt::LeftButton,{},start);
    QTest::mouseMove(v,crossing,60);QTest::qWait(110);
    check(v->placementPreview().value("y").toDouble()==0 && d.data()==original,
          "the cut wall and visible guide do not provide a support");
    QTest::mouseMove(v,end,50);QTest::qWait(100);
    check(std::abs(v->placementPreview()["y"].toDouble()-.75)<.0001,
          "drag crosses the section guide and still finds the tabletop");
    QTest::keyClick(v,Qt::Key_Escape);QTest::mouseRelease(v,Qt::LeftButton,{},end);
    QTest::mouseClick(handles,Qt::LeftButton);QTest::qWait(100);
    auto offGrid=[](const QJsonObject &item){
        for(const char *k:{"x","z"}){
            const auto p=item.value(k).toDouble()*10;
            if(std::abs(p-std::round(p))>.025)return true;
        }
        return false;
    };
    const auto floorMark=v->project({1.037f,.01f,1.64f}).toPoint();
    const auto fineEnd=v->project({2.137f,.75f,2.44f}).toPoint();
    QTest::mousePress(v,Qt::LeftButton,{},start);
    QTest::mouseMove(v,floorMark,40);QTest::qWait(90);
    const auto regular=v->placementPreview();
    check(!regular.isEmpty() && !offGrid(regular),"floor starts on the furniture grid");
    QTest::keyPress(v,Qt::Key_Control);
    check(offGrid(v->placementPreview()) && v->placementPreview().value("y").toDouble()==0 &&
          d.canPlace(v->placementPreview()),"Ctrl held mid-drag keeps the floor and removes only the grid");
    QTest::keyRelease(v,Qt::Key_Control);
    check(regular==v->placementPreview(),"Ctrl release restores the grid without regrabbing");
    QTest::mouseMove(v,fineEnd,60);QTest::qWait(90);
    QTest::keyPress(v,Qt::Key_Control);
    auto fineMove=[&](QPoint location){
        QMouseEvent motion(QEvent::MouseMove,location,v->mapToGlobal(location),Qt::NoButton,Qt::LeftButton,Qt::ControlModifier);
        QApplication::sendEvent(v,&motion);QTest::qWait(85);
    };
    fineMove(fineEnd+QPoint(1,0));
    const auto subgrid=v->placementPreview();
    fineMove(fineEnd);
    const auto precise=v->placementPreview();
    check(offGrid(precise) && std::abs(precise.value("y").toDouble()-.75)<.0001 &&
          !subgrid.isEmpty() && (precise["x"]!=subgrid["x"] || precise["z"]!=subgrid["z"]) && d.data()==original,"Ctrl drag follows single pixels across the same support");
    frame("precision-table.png");
    QTest::mouseRelease(v,Qt::LeftButton,Qt::ControlModifier,fineEnd);
    QTest::keyRelease(v,Qt::Key_Control);QTest::qWait(120);
    check(d.selectedObject()["x"]==precise["x"] && d.selectedObject()["z"]==precise["z"] &&
          d.undo.index()==base+1 && d.plannerPlacement(),"release commits exact preview in one Planner edit");
    d.undo.undo();QTest::qWait(120);
    check(d.data()==original,"one Undo restores precision drag");
    // Use the snapped fixture centres. A grab 50 mm off centre plus
    // rounding of the table position can turn an overhang into a valid drop.
    const auto centreGrip=v->project({float(lamp.value("x").toDouble()),.41f,2.5f}).toPoint();
    QTest::mousePress(v,Qt::LeftButton,{},centreGrip);
    QTest::mouseMove(v,floorMark,60);QTest::keyPress(v,Qt::Key_Control);
    const double leftEdge=table.value("x").toDouble()-table.value("w").toDouble()/2;
    const auto edgePoint=v->project({float(leftEdge+.07),.75f,2.5f}).toPoint();
    fineMove(edgePoint);
    const auto edgePose=v->placementPreview();
    check(edgePose.isEmpty() || !d.canPlace(edgePose),"Ctrl does not bypass support footprint or collision checks");
    QTest::keyClick(v,Qt::Key_Escape);QTest::keyRelease(v,Qt::Key_Control);
    QTest::mouseRelease(v,Qt::LeftButton,{},floorMark);
    check(d.data()==original && d.undo.index()==base && v->placementPreview().isEmpty(),"Esc cancels precision drag without a document edit");
    QTest::mousePress(v,Qt::LeftButton,{},start);
    QTest::mouseMove(v,hidden,70);QTest::qWait(120);
    check(v->placementPreview().isEmpty(),"clipped tabletop cannot attract the lamp");
    QTest::mouseMove(v,end,70);QTest::qWait(160);
    check(std::abs(v->placementPreview()["y"].toDouble()-.75)<.0001 && d.data()==original,
          "the visible table previews its own height before release");
    QTest::mouseRelease(v,Qt::LeftButton,{},end);QTest::qWait(160);
    v->isometricView();frame("section-placement.png");
    check(d.selection()==id && std::abs(d.selectedObject()["y"].toDouble()-.75)<.0001 &&
          d.undo.index()==base+1 && v->wallMode()==Viewport::Section && !v->sectionHandlesVisible() &&
          v->sectionOffset()==offset && std::abs(v->sectionYaw()-35)<.01 && std::abs(v->sectionTilt()-12)<.01,
          "Planner commits the lamp while keeping the inclined section fixed");
    const auto placed=d.data();const auto pose=d.selectedObject();
    v->axisView(1,1);QTest::keyClick(walls,Qt::Key_Up);
    frame("section-placed-all.png");
    check(v->wallMode()==Viewport::AllWalls && d.data()==placed,"All walls keeps the placed lamp");
    const auto file=out.filePath("placed-after-section.kriv");
    check(w.savePath(file),"save the result with All walls active");
    d.undo.undo();
    check(d.data()==original && v->wallMode()==Viewport::AllWalls,"Undo moves the lamp back without restoring the section");
    d.undo.redo();check(!d.dirty() && w.openPath(file) && d.data()==placed,"reopen the saved placement and full partition");
    d.select(id);const auto restored=d.selectedObject();
    // Compare to the actual snapped pose, not the centre of the mouse target.
    const auto snappedX=restored["x"].toDouble();
    qInfo()<<"restored lamp XYZ"<<snappedX<<restored["y"].toDouble()<<restored["z"].toDouble();
    check(restored["x"]==pose["x"] && restored["z"]==pose["z"] &&
          (std::abs(snappedX-2.1)<.0001 || std::abs(snappedX-2.2)<.0001) &&
          std::abs(restored["z"].toDouble()-2.5)<.0001 &&
          std::abs(restored["y"].toDouble()-.75)<.0001 && v->wallMode()!=Viewport::Section,
          "lamp coordinates survive reopen, temporary cut does not");
    v->isometricView();v->axisView(1,1);frame("section-reopened.png");

    // The outliner can select an object even with a wall in front of it.
    // Cut to that item without orbiting, changing the camera or moving it.
    v->setWallMode(Viewport::AllWalls);v->axisView(0,1);QTest::qWait(150);
    const auto pinnedEye=v->cameraPosition();
    const int pinnedHistory=d.undo.index();
    auto *cutTo=w.findChild<QAction *>("cut-to-selection");
    check(cutTo && cutTo->isEnabled(),"cut command available for the selected lamp");
    auto *tree=w.findChild<QTreeWidget *>("scene-tree");
    check(tree && tree->currentItem() && tree->currentItem()->data(0,Qt::UserRole)==id,
          "outliner reaches the lamp behind a partition");
    w.findChild<QDockWidget *>("outliner")->show();QTest::qWait(120);
    tree->scrollToItem(tree->currentItem());
    const auto click=tree->visualItemRect(tree->currentItem()).center();
    QContextMenuEvent request(QContextMenuEvent::Mouse,click,tree->viewport()->mapToGlobal(click));
    QApplication::sendEvent(tree->viewport(),&request);QTest::qWait(90);
    auto *context=qobject_cast<QMenu *>(QApplication::activePopupWidget());
    check(context && context->actions().contains(cutTo),"outliner offers the live viewport cut action");
    QTest::mouseClick(context,Qt::LeftButton,{},context->actionGeometry(cutTo).center());
    frame("section-to-selection.png");
    const double fixedCut=v->sectionOffset();
    check(v->wallMode()==Viewport::Section && !v->sectionHandlesVisible() &&
          handles->isVisible() && !reset->isVisible() && !flip->isVisible() &&
          std::abs(v->sectionYaw())<.01 && std::abs(v->sectionTilt())<.01 &&
          fixedCut>snappedX && fixedCut<3.15 && v->cameraPosition()==pinnedEye,
          "one command pins a clear camera-facing section between lamp and partition");
    d.select({});v->orbitBy({22,-6});QTest::qWait(150);
    check(!cutTo->isEnabled() && v->sectionOffset()==fixedCut && std::abs(v->sectionYaw())<.01,
          "the cut stays in world space through deselection and orbit");
    QTest::mouseClick(handles,Qt::LeftButton);QTest::qWait(70);
    check(v->sectionHandlesVisible() && reset->isVisible() && flip->isVisible() &&
          v->sectionOffset()==fixedCut,"Edit cut restores the same plane and precise controls");
    auto *offsetEdit=w.findChild<QDoubleSpinBox *>("section-offset");
    check(offsetEdit && offsetEdit->suffix()==displayUnitSuffix() &&
          std::abs(offsetEdit->value()/displayUnitScale()-fixedCut)<.00001,
          "precise section uses project units without rounding the pinned plane");
    v->setFocus();QTest::keyClick(v,Qt::Key_C,Qt::ShiftModifier);QTest::qWait(100);
    check(v->wallMode()==Viewport::AllWalls && d.data()==placed && d.undo.index()==pinnedHistory,
          "Shift+C restores the previous view without dirtying the scene");

    // A one-metre-deep sightline through the divider. No room focus or cut.
    d.newModel();
    check(d.newRoom({{0,0},{4.6,0},{4.6,3.5},{0,3.5}},&error) &&
          d.addPartition({2.4,0},{2.4,3.5},&error),"two compact rooms");
    check(d.place(d.candidate("chair",{1.6,1.2})),"chair behind a partition");
    const auto chair=d.selectedObject();const auto tight=d.data();const int at=d.undo.index();
    v->fit();v->isometricView();v->setWallMode(Viewport::AllWalls);QTest::qWait(200);
    check(!v->wallOmitted(4),"All walls still shows the partition");
    QProcess recording;
    const bool film=qEnvironmentVariableIsSet("KRIV_RECORD_PUBLIC_GESTURE") &&
        qEnvironmentVariableIsSet("GITHUB_ACTIONS") && QApplication::platformName()=="xcb";
    if(film){
        // Record this public fixture's native window only, inside CI Xvfb.
        recording.setProcessChannelMode(QProcess::ForwardedChannels);
        recording.start("ffmpeg",QStringList{"-loglevel","error","-y","-f","x11grab","-framerate","12",
            "-window_id",QString::number(qulonglong(w.winId())),"-i",QString::fromLocal8Bit(qgetenv("DISPLAY")),
            "-vf","pad=ceil(iw/2)*2:ceil(ih/2)*2","-an","-c:v","libx264","-preset","ultrafast","-crf","19",
            "-pix_fmt","yuv420p","-movflags","+faststart",out.absoluteFilePath("planner.mp4")});
        recording.waitForStarted(3000);QTest::qWait(950);
    }
    frame("tight-before.png");
    v->setWallMode(Viewport::ByAngle);QTest::qWait(170);
    check(d.plannerPlacement() && v->wallOmitted(4) && !v->wallOmitted(3),"selection clears just the obstructing partition");
    const auto seat=v->project({1.6f,float(chair["h"].toDouble()*.43),1.2f}).toPoint();
    const auto dest=seat+(v->project({1.45f,0,2.18f})-v->project({1.6f,0,1.2f})).toPoint();
    if(film){
        QCursor::setPos(v->mapToGlobal(seat));QTest::qWait(650);
    }
    QTest::mousePress(v,Qt::LeftButton,{},seat);
    if(film)for(int i=1;i<=16;++i){
        const auto pos=seat+(dest-seat)*i/16;
        QCursor::setPos(v->mapToGlobal(pos));
        QMouseEvent step(QEvent::MouseMove,pos,v->mapToGlobal(pos),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(v,&step);QTest::qWait(65);
    }
    QMouseEvent moving(QEvent::MouseMove,dest,v->mapToGlobal(dest),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(v,&moving);
    const auto tightEye=v->cameraPosition();
    QWheelEvent turn(dest,v->mapToGlobal(dest),{},QPoint(0,120),Qt::LeftButton,Qt::NoModifier,Qt::ScrollUpdate,false);
    QApplication::sendEvent(v,&turn);QTest::qWait(130);
    frame("tight-drag.png");
    if(film)QTest::qWait(650);
    check(v->placementPreview()["angle"].toDouble()==15 && d.data()==tight && v->cameraPosition()==tightEye,"wheel turns the chair in hand, not the camera");
    QTest::mouseRelease(v,Qt::LeftButton,{},dest);QTest::qWait(90);
    check(d.undo.index()==at+1 && d.selectedObject()["angle"].toDouble()==15 && d.selectedObject()["y"].toDouble()==0 &&
          d.selectedObject()["z"].toDouble()>1.9,"one drag turns and places on floor");
    auto blocked=d.selectedObject();blocked["x"]=2.4;
    check(!d.canPlace(blocked),"an omitted partition still collides");
    frame("tight-landed.png");
    if(film)QTest::qWait(700);
    d.undo.undo();check(d.data()==tight,"one Undo restores the chair and divider");
    if(film){
        QTest::qWait(620);d.undo.redo();QTest::qWait(740);
        if(recording.state()==QProcess::Running){recording.write("q\n");recording.waitForFinished(5000);}
        qInfo()<<"Planner X11 recording exit"<<recording.exitCode();
    }
#include "planner_pointer_smoke.inc"
#include "planner_support_smoke.inc"
    // Repeated use should navigate to the fitted model, not raise a duplicate
    // error or change the room. An Undo of its creation restores Add.
    for(bool bed:{true,false}) {
        d.newModel();
        check(d.newRoom({{0,0},{6,0},{6,6},{0,6}},&error) &&
              d.place(d.candidate(bed?"bed":"desk",{3,3})),"prepare inspector host");
        const auto parent=d.selection();
        auto *button=w.findChild<QPushButton *>(bed?"add-mattress":"add-tablecloth");
        check(button && !button->isHidden(),"host exposes the matching cover action");
        const auto add=button->text();
        button->click();
        const auto child=d.selection();
        const auto covered=d.data();
        const auto history=d.undo.index();
        check(!child.isEmpty() && child!=parent,"cover created through the inspector");
        auto *support=w.findChild<QPushButton *>("item-select-support");
        check(support && !support->isHidden(),"fitted layer exposes its support");
        support->click();
        check(d.selection()==parent && support->isHidden(),"select support returns to the bed or desk");
        check(button->text()!=add,"inspector offers to select the existing cover");
        button->click();
        check(d.selection()==child && d.data()==covered && d.undo.index()==history,
              "repeat inspector action selects without creating another layer");
        d.undo.undo();
        d.select(parent);
        check(button->text()==add,"undo restores the original cover action");
    }
    exercisePartitionBindings();
    exercisePartitionDelete(w,out);
}

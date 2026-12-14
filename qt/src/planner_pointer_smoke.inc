// SPDX-License-Identifier: MIT
// These are actual viewport events. Keep the camera fixed while the pointer
// moves from the floor onto a partition and back, with one undo per drop.
{
    d.newModel();
    check(d.newRoom({{0,0},{8,0},{8,8},{0,8}},&error) && d.addPartition({0,4},{8,4},&error) &&
          d.place(d.candidate("lamp",{2,6})),"set up Planner pointer test");
    const auto lamp=d.selection();
    check(d.place(d.candidate("chair",{6.5,6})),"place an unrelated chair");
    const auto chair=d.selection();
    v->fit();v->isometricView();v->setWallMode(Viewport::ByAngle);QTest::qWait(140);
    const auto eye=v->cameraPosition();
    const auto shade=v->project({2,1.26f,6}).toPoint();
    const auto drag=[&](QPoint p,Qt::KeyboardModifiers mods=Qt::NoModifier){
        QMouseEvent move(QEvent::MouseMove,p,v->mapToGlobal(p),Qt::NoButton,Qt::LeftButton,mods);
        QApplication::sendEvent(v,&move);
    };
    const auto lit=d.data();
    const auto start=d.undo.index();
    QTest::mouseClick(v,Qt::LeftButton,{},shade);
    check(d.selection()==lamp && d.data()==lit && d.undo.index()==start,"plain lamp click only selects");
    const auto next=v->project({2.85f,1.26f,6}).toPoint();
    QTest::mousePress(v,Qt::LeftButton,{},shade);drag(next);
    const auto held=v->placementPreview();
    check(held["id"]==lamp && held["x"].toDouble()>2.5 && held["y"].toDouble()==0 &&
          d.data()==lit && d.lightState(lamp).value_or(false),"shade drag holds lamp by its grip on the floor");
    QTest::mouseRelease(v,Qt::LeftButton,{},next);
    check(d.selectedObject()==held && d.undo.index()==start+1 &&
          d.lightState(lamp).value_or(false),"lamp moves without a power change");
    d.undo.undo();QTest::qWait(80);
    check(d.data()==lit,"one Undo restores lamp pose and power");
    d.select(chair);
    QTest::mouseClick(v,Qt::LeftButton,Qt::AltModifier,shade);
    check(!d.lightState(lamp).value_or(true) && d.selection()==chair &&
          d.undo.index()==start+1 && v->cameraPosition()==eye,"Alt-click is a separate switch operation");
    const auto lightOff=Viewport::tr("Light off");
    check(w.statusBar()->currentMessage()==lightOff && v->accessibleDescription()==lightOff,"switch reports the actual state without relying on colour");
    d.undo.undo();
    check(d.data()==lit && w.statusBar()->currentMessage()!=lightOff && v->accessibleDescription().isEmpty(),
          "Undo restores power and dismisses the old switch notice");
    QTest::mouseClick(v,Qt::LeftButton,Qt::AltModifier,shade);
    d.select(lamp);
    check(w.statusBar()->currentMessage()!=lightOff,"changing the selection dismisses the light hint");
    d.undo.undo();d.select(chair);
    QTest::mouseClick(v,Qt::LeftButton,Qt::AltModifier,shade);
    w.statusBar()->showMessage("Newer tool diagnostic");
    d.undo.undo();
    check(d.data()==lit && d.undo.index()==start && w.statusBar()->currentMessage()=="Newer tool diagnostic",
          "undoing a light leaves a newer unrelated message intact");
    w.statusBar()->clearMessage();QTest::qWait(80);
    check(d.place(d.candidate("rug",{4.7,6})),"place an exposed rug");
    const auto floor=d.data();
    const auto history=d.undo.index();
    const auto carpet=v->project({4.7f,.018f,6}).toPoint();
    const auto face=v->project({4.3f,1.23f,4.1f}).toPoint();
    const auto grabRug=[&]{
        QTest::mousePress(v,Qt::LeftButton,{},carpet);
        for(int i=1;i<=18;++i)drag(carpet+(face-carpet)*i/18);
    };
    // Grabbing the edge facing the camera can put the proposed centre
    // across the wall before the cursor itself reaches it.
    const auto edge=v->project({4.7f,.018f,6.72f}).toPoint();
    QTest::mousePress(v,Qt::LeftButton,{},edge);
    bool sameSide=true;
    for(int i=1;i<=36;++i){
        drag(edge+(face-edge)*i/36);
        const auto p=v->placementPreview();
        if(!p.isEmpty() && (p["z"].toDouble()<4.95 || p["hung"].toBool() || v->wallOmitted(4)))sameSide=false;
    }
    check(sameSide && !v->placementPreview().isEmpty(),"off-centre grip never flips a rug across a wall, even for one sample");
    QTest::keyClick(v,Qt::Key_Escape);QTest::mouseRelease(v,Qt::LeftButton,{},face);
    grabRug();
    const auto stopped=v->placementPreview();
    check(!v->wallOmitted(4) && !stopped.contains("hung") && !stopped.contains("wallAnchor") && stopped["z"].toDouble()>4.95 &&
          d.canPlace(stopped) && d.data()==floor,"plain drag keeps the rug flat against the near face");
    frame("planner-rug-floor.png");
    QTest::keyPress(v,Qt::Key_Control);
    check(!v->placementPreview()["hung"].toBool() && !v->wallOmitted(4) &&
          d.canPlace(v->placementPreview()),"Ctrl preserves floor contact");
    QTest::keyRelease(v,Qt::Key_Control);
    QTest::keyPress(v,Qt::Key_Alt);
    const auto wall=v->placementPreview();
    check(!v->wallOmitted(4) && wall["hung"].toBool() && wall["wallAnchor"].toObject()["wall"]==4 &&
          wall["z"].toDouble()>4.1 && d.data()==floor,"Alt at rest hangs the rug on the visible face");
    QWheelEvent scroll(face,v->mapToGlobal(face),{},QPoint(0,120),Qt::LeftButton,Qt::NoModifier,Qt::ScrollUpdate,false);
    QApplication::sendEvent(v,&scroll);
    check(v->placementPreview()==wall,"a wheel tick cannot twist a mounted rug through its own wall");
    frame("planner-rug-face.png");
    QTest::keyPress(v,Qt::Key_Control);
    check(v->placementPreview()["wallAnchor"].toObject()["wall"]==4 && !v->wallOmitted(4),
          "Ctrl preserves wall contact");
    QTest::keyRelease(v,Qt::Key_Control);
    QTest::keyRelease(v,Qt::Key_Alt);
    check(v->placementPreview()==stopped && !v->wallOmitted(4),"releasing Alt restores the exact floor preview");
    QTest::mouseRelease(v,Qt::LeftButton,{},face);QTest::qWait(70);
    check(d.selectedObject()==stopped && d.undo.index()==history+1,"plain drop stays on this side of the wall");
    d.undo.undo();QTest::qWait(70);
    check(d.data()==floor && !d.canPlace(d.candidate("rug",{3,4})) &&
          d.canPlace(d.candidate("rug",{2,6})),"rugs may slide under furniture, not through a partition");
    grabRug();drag(face,Qt::AltModifier);
    QTest::keyClick(v,Qt::Key_Escape);QTest::mouseRelease(v,Qt::LeftButton,{},face);QTest::qWait(70);
    check(d.data()==floor && d.undo.index()==history && !v->wallOmitted(4) &&
          v->placementPreview().isEmpty(),"cancel restores both view and object without editing history");
    grabRug();drag(face,Qt::AltModifier);
    QTest::mouseRelease(v,Qt::LeftButton,Qt::AltModifier,face);QTest::qWait(70);
    check(d.undo.index()==history+1 && d.selectedObject()==wall && v->cameraPosition()==eye,
          "release the mouse while holding Alt to keep the exact wall attachment");
    d.undo.undo();QTest::qWait(70);
    QMimeData fromShelf;fromShelf.setData(FurnitureMime,"rug");
    QDragEnterEvent enter(face,Qt::CopyAction,&fromShelf,Qt::LeftButton,{});
    QApplication::sendEvent(v,&enter);
    check(enter.isAccepted() && !v->placementPreview()["hung"].toBool() &&
          v->placementPreview()["z"].toDouble()>4.95 && d.canPlace(v->placementPreview()),
          "a new library rug stays on the near floor");
    QDragMoveEvent reach(face,Qt::CopyAction,&fromShelf,Qt::LeftButton,Qt::AltModifier);
    QApplication::sendEvent(v,&reach);
    check(reach.isAccepted() && !v->wallOmitted(4) && v->placementPreview()["wallAnchor"].toObject()["wall"]==4 &&
          d.canPlace(v->placementPreview()),"Alt over a wall hangs a library rug instead of requesting replacement");
    QDropEvent drop(face,Qt::CopyAction,&fromShelf,Qt::LeftButton,Qt::AltModifier);
    QApplication::sendEvent(v,&drop);
    check(drop.isAccepted() && d.selectedObject()["kind"]=="rug" && d.selectedObject()["wallAnchor"].toObject()["wall"]==4 &&
          d.undo.index()==history+1,"library Alt-drop adds, never replaces, a wall rug");
    d.undo.undo();
    check(d.data()==floor,"one Undo removes only the new rug");
    check(!d.addPartition({4.7,4},{4.7,8},&error) && d.data()==floor && d.undo.index()==history,
          "a new partition cannot cut through a rug");
    error.clear();
}

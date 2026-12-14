// SPDX-License-Identifier: MIT
// Real context-menu gestures. No temporary object is part of the model.
{
    auto roomForRow=[&](double depth=5.){
        d.newModel();check(d.newRoom({{0,0},{7,0},{7,depth},{0,depth}},&error),"room for spacing");
        w.setViewMode(ViewMode::MaterialPreview);v->setWallMode(Viewport::ByAngle);
    };
    roomForRow(6.5);
    auto stoolAt=[&](double x,double z){
        auto item=d.candidate("stool",{x,z},true);
        item["angle"]=180.;
        check(d.place(item),"place a stool");
        return d.selection();
    };
    check(d.place(d.candidate("desk",{1.65,1.44},true)) &&
          d.place(d.candidate("desk",{3.01,1.44},true)) &&
          d.place(d.candidate("plant",{4.37,2.19},true)),"counter and its end stop");
    const auto start=stoolAt(1.,2.19);
    const auto end=stoolAt(1.671,2.19);
    const auto row=d.furnitureRow();
    check(row.copies.size()==3 && near(row.step.x(),.671) &&
          near(row.copies.last()["x"].toDouble(),3.684) && row.limit.contains("Plant"),
          "preserve exact non-grid spacing and stop before the plant");
    d.select({});
    check(v->placeCamera({4.3,6.1},{2.85,2.13},1.48),"look across the counter");
    v->orbitBy({0,-33});QTest::qWait(180);
    const auto original=d.data();
    const auto history=d.undo.index();
    auto showRun=[&](){
        const auto where=v->project({1.671f,.448f,2.19f}).toPoint();
        QTest::mouseClick(v,Qt::RightButton,{},where);QTest::qWait(70);
        auto *menu=qobject_cast<QMenu *>(QApplication::activePopupWidget());
        auto *choices=menu?menu->findChild<QMenu *>("row-lengths"):nullptr;
        check(d.selection()==end && choices && choices->actions().size()==3,"right-click the end stool");
        menu->setActiveAction(choices->menuAction());
        QTest::keyClick(menu,Qt::Key_Right);QTest::qWait(100);
        check(choices->isVisible() && v->rowPreview().size()==1,"first ghost on opening the count menu");
        const auto at=choices->actionGeometry(choices->actions().at(2)).center();
        const auto moveTo=[&](QPoint where){
            QMouseEvent move(QEvent::MouseMove,where,choices->mapToGlobal(where),Qt::NoButton,Qt::NoButton,{});
            QApplication::sendEvent(choices,&move);
        };
        const auto startAt=choices->actionGeometry(choices->actions().first()).center();
        for(int i=0;i<=14;++i){
            moveTo(startAt+(at-startAt)*i/14);
            QTest::qWait(5);
        }
        QTest::qWait(75);
        check(v->rowPreview()==row.copies && d.data()==original && d.undo.index()==history,
              "hover three copies without dirtying the project");
        return choices;
    };
    auto *first=showRun();
    frame("support-row-preview.png");
    QTest::keyClick(first,Qt::Key_Escape);QTest::qWait(60);
    if(auto *menu=QApplication::activePopupWidget())QTest::keyClick(menu,Qt::Key_Escape);
    check(v->rowPreview().isEmpty() && d.data()==original && d.undo.index()==history,
          "Esc discards all of the row, including the ghosts");
    auto *second=showRun();
    QTest::keyClick(second,Qt::Key_Up);QTest::qWait(60);
    check(v->rowPreview().size()==2 && d.data()==original,"shorten the preview without placing anything");
    QTest::keyClick(second,Qt::Key_Down);QTest::qWait(60);
    check(v->rowPreview()==row.copies,"restore the exact preview with the keyboard");
    QTest::mouseClick(second,Qt::LeftButton,{},second->actionGeometry(second->actions().last()).center());
    QTest::qWait(100);
    const auto applied=d.data();
    check(d.objects().size()==8 && d.undo.index()==history+1 && v->rowPreview().isEmpty() &&
          near(d.selectedObject()["x"].toDouble(),3.684) && d.selectedObject()["angle"]==180 &&
          d.selection()!=start && d.selection()!=end,"commit exactly the preview in one edit");
    frame("support-row-placed.png");
    const auto lastSeat=v->project({3.684f,.448f,2.19f}).toPoint();
    QTest::mouseClick(v,Qt::RightButton,{},lastSeat);
    QTest::qWait(70);
    auto *blocked=qobject_cast<QMenu *>(QApplication::activePopupWidget());
    auto *why=blocked?blocked->findChild<QAction *>("row-blocked"):nullptr;
    check(why && !why->isEnabled() && why->text().contains("Plant") && v->rowPreview().isEmpty(),
          "a full row names the blocking plant, not an unexplained disabled command");
    QTest::keyClick(blocked,Qt::Key_Escape);
    d.undo.undo();check(d.data()==original && d.selection()==end && v->rowPreview().isEmpty(),
                        "one undo removes only the copies, no ghosts remain");
    d.undo.redo();check(d.data()==applied && v->rowPreview().isEmpty(),"redo preserves row IDs and poses");
    const auto saved=out.filePath("counter.kriv");
    check(w.savePath(saved) && w.openPath(saved) && d.data()==applied,"row save and reopen");
    d.select(end);
    const auto stable=d.data();
    check(!d.placeRow(row,3,&error) && d.data()==stable,"a stale count cannot half-apply");
    d.setPlannerPlacement(false);
    check(d.furnitureRow().seed.isEmpty() && !d.placeRow(row,1,&error),"Free never autofills a row");
    d.setPlannerPlacement(true);
    roomForRow();
    check(d.place(d.candidate("vase",{3.1,2.2},true)),"thin blocker");
    stoolAt(1.,2.2);stoolAt(2.4,2.2);
    check(d.canPlace(d.candidate("stool",{3.8,2.2},true)) && d.furnitureRow().copies.isEmpty(),
          "never jump over an obstacle between two otherwise clear positions");
    roomForRow();
    check(d.setOpening({0,-1,false},{{"offset",3.4},{"width",.92},{"height",2.1}},&error),
          "reserve the sweep of a closed door");
    stoolAt(.95,.65);stoolAt(1.55,.65);
    const auto door=d.furnitureRow();
    check(door.copies.size()==1 && door.limit==Document::tr("Door swing"),
          "room for one stool, not a second under the door swing");
    roomForRow();
    check(d.addPartition({3.,0.},{3.,5.},&error),"thin partition");
    stoolAt(1.,2.2);stoolAt(2.4,2.2);
    check(d.furnitureRow().copies.isEmpty() && d.furnitureRow().limit==Document::tr("Wall or room edge"),
          "a row never jumps a partition even when the far spot is empty");
    roomForRow();
    for(double n:{0.,1.}){
        auto chair=d.candidate("chair",{1.+n*.6,1.+n*.8},true);
        chair["angle"]=21.;check(d.place(chair),"turned chair");
    }
    const auto diagonal=d.furnitureRow();
    check(diagonal.copies.size()>=2 && d.placeRow(diagonal,2,&error) &&
          near(d.selectedObject()["x"].toDouble(),2.8) &&
          near(d.selectedObject()["z"].toDouble(),3.4) && d.selectedObject()["angle"]==21,
          "a diagonal run keeps the exact vector and yaw");
    roomForRow();
    stoolAt(1.2,1.8);
    auto turned=d.candidate("stool",{1.9,1.8},true);turned["angle"]=90.;
    check(d.place(turned) && d.furnitureRow().seed.isEmpty(),"different orientations are not a row");
    roomForRow();
    for(const auto &face:{0,1,2}){
        const auto art=d.wallPlacement(d.candidate("picture",{}),face,false,&error,QPointF(1.42,1.5));
        check(!art.isEmpty() && d.place(art) && d.furnitureRow().seed.isEmpty(),
              "perpendicular or opposite walls never provide a false spacing");
    }
    roomForRow();
    check(d.place(d.candidate("desk",{2.,2.},true)),"an occupied desk is not the floor");
    const auto desk=d.selection();
    auto vase=d.candidate("vase",{1.8,2.},true);
    check(d.place(d.onSurface(vase,desk)) && d.place(d.candidate("vase",{2.8,2.},true)) &&
          d.furnitureRow().seed.isEmpty(),"surface and floor never form a row");
    check(d.place(d.candidate("desk",{4.,2.},true)),"second desk");
    d.select(desk);
    check(d.furnitureRow().seed.isEmpty(),"a loaded carrier is never repeated as a bare desk");
    roomForRow();
    check(d.setOpening({0,-1,true},{{"width",.75},{"height",1.6},{"offset",4.84},{"sill",.8}},&error),
          "opening at the end of the wall run");
    for(double at:{.97,1.96}){
        const auto art=d.wallPlacement(d.candidate("picture",{}),0,false,&error,QPointF(at,1.5));
        check(!art.isEmpty() && d.place(art),"position a picture");
    }
    const auto strip=d.furnitureRow();
    check(strip.copies.size()==2 && d.placeRow(strip,2,&error) &&
          near(d.selectedObject()["wallAnchor"].toObject()["at"].toDouble(),3.94),
          "gallery continues on the same wall and stops before the window");
    const auto finished=d.data();
    check(d.setThickness(.26,&error) && near(d.selectedObject()["wallAnchor"].toObject()["at"].toDouble(),3.94),
          "wall keeps its new frames when the finish moves");
    d.undo.undo();check(d.data()==finished,"reverse the wall edit");
    d.undo.undo();check(d.objects().size()==2,"entire gallery undoes as one operation");
    roomForRow();
    check(d.setOpening({0,-1,true},{{"width",.65},{"height",1.6},{"offset",3.2},{"sill",.8}},&error),
          "narrow window in the spacing gap");
    for(double at:{.8,2.4})
        check(d.place(d.wallPlacement(d.candidate("picture",{}),0,false,&error,QPointF(at,1.5))),
              "frame before a narrow opening");
    check(!d.wallPlacement(d.candidate("picture",{}),0,false,&error,QPointF(4.,1.5)).isEmpty() &&
          d.furnitureRow().copies.isEmpty() && d.furnitureRow().limit==Document::tr("Wall opening"),
          "a gallery cannot jump over the window to the far wall span");
}

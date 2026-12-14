// SPDX-License-Identifier: MIT
// Synthetic, distributable furniture only. This runs on the regular packaged
// editor with the same mesh picker as a mouse drag, not a screenshot mockup.
{
    d.newModel();
    check(d.newRoom({{0,0},{7,0},{7,5},{0,5}},&error),"support scene");
    w.setViewMode(ViewMode::MaterialPreview);
    v->setWallMode(Viewport::ByAngle);
    const auto object=[&](const QString &key) {
        for(const auto &raw:d.objects())if(raw.toObject()["id"]==key)return raw.toObject();
        return QJsonObject{};
    };
    auto near=[](double a,double b){return std::abs(a-b)<.00001;};
    auto carrier=d.candidate("desk",{2,2});carrier["w"]=1.8;carrier["d"]=1.1;
    check(d.place(carrier),"place a desk");
    const auto deskId=d.selection();carrier=d.selectedObject();
    check(d.addTablecloth(&error),"fit a cloth without changing the desk");
    const auto clothId=d.selection();
    const auto cloth=d.selectedObject();
    d.select(deskId);
    check(cloth["restsOn"].toObject()["id"]==deskId && !d.addTablecloth(&error),"cloth has one parent");
    auto books=d.onSurface(d.candidate("books",{2.3,2.1}),clothId);
    check(d.place(books),"book stack rests on the cloth, not inside the desk");
    const auto bookId=d.selection();
    auto vase=d.candidate("vase",{2.3,2.1});vase["w"]=.11;vase["d"]=.11;
    check(d.place(d.onSurface(vase,bookId)),"a fourth level over the desk");
    const auto vaseId=d.selection();
    check(d.onSurface(carrier,vaseId).isEmpty(),"a carrier cannot rest on a descendant");
    check(d.place(d.candidate("chair",{1,3.2})) && d.place(d.candidate("bed",{5.6,1.5})),"room context");
    const auto bedId=d.selection();
    const auto bedPose=d.selectedObject();
    auto pad=d.candidate("books",{5.6,1.5});pad["w"]=1.45;pad["d"]=1.75;pad["h"]=.15;
    const auto fitted=d.onSurface(pad,bedId,{},.05);
    check(!fitted.isEmpty() && near(fitted["y"].toDouble(),.34+.16*bedPose["h"].toDouble()) &&
          d.canPlace(fitted),"bed contact is on the pad and clear of the headboard");
    auto exact=d.candidate("books",{2,2});exact["w"]=carrier["w"];exact["d"]=carrier["d"];
    check(!d.onSurface(exact,deskId).isEmpty(),"equal footprints are supported without epsilon shrink");
    exact["w"]=1.803;
    check(d.onSurface(exact,deskId,{},.05).isEmpty(),"snap cannot shrink an oversized load");
    d.select(deskId);
    v->fit();v->isometricView();QTest::qWait(190);
    frame("support-before.png");
    const auto beforeCarry=d.data();
    const auto index=d.undo.index();
    auto move=d.atPosition(carrier,{3.5,3.4});move["angle"]=90;
    const auto preview=d.placementGroup(move);
    check(preview.size()==4 && d.data()==beforeCarry && d.undo.index()==index,"carrying preview is non-destructive");
    check(d.move(move) && d.undo.index()==index+1,"desk and three levels move and turn in one command");
    for(const auto &key:{bookId,vaseId}){
        const auto result=object(key);
        check(near(result["x"].toDouble(),3.6) && near(result["z"].toDouble(),3.1) &&
              near(result["angle"].toDouble(),90),"nested pose follows exactly once");
    }
    const auto afterCarry=d.data();
    d.undo.undo();check(d.data()==beforeCarry,"one Undo restores the complete surface tree");
    d.undo.redo();check(d.data()==afterCarry,"one Redo reinstates the placement");
    const auto path=out.filePath("support-tree.kriv");
    check(w.savePath(path) && w.openPath(path) && d.data()==afterCarry,"support tree survives save and reopen");
    d.select(deskId);v->fit();v->isometricView();QTest::qWait(150);
    frame("support-after.png");
    auto blocked=d.selectedObject();blocked["h"]=d.room()["height"].toDouble()-.1;
    check(!d.canPlace(blocked) && !d.move(blocked) && d.data()==afterCarry,"ceiling blocks carried contents before mutation");
    auto resized=d.selectedObject();resized["h"]=.88;
    check(d.move(resized) && near(object(vaseId)["y"].toDouble(),.88+.004+.065),"resizing a carrier adjusts every elevation");
    d.undo.undo();
    d.setPlannerPlacement(false);
    check(d.move(carrier) && !object(clothId).contains("restsOn") &&
          near(object(clothId)["x"].toDouble(),3.5) && near(object(bookId)["x"].toDouble(),3.6),
          "Free moves only the selected object and releases the explicit link");
    d.undo.undo();d.setPlannerPlacement(true);
    check(d.data()==afterCarry,"undo release restores exact links");
    d.removeSelection();
    check(!object(clothId).contains("restsOn") && object(bookId)["restsOn"].toObject()["id"]==clothId,
          "removing the carrier preserves its contents without dangling links");
    d.undo.undo();
    check(d.data()==afterCarry,"undo carrier removal");
    // Replacing an item must retain its pose, support link and identity.
    d.select(vaseId);
    const auto atVase=object(vaseId);
    auto mini=d.candidate("radio",{.3,.7});
    mini["w"]=.14;mini["d"]=.095;mini["h"]=.12;
    check(d.replaceFurniture({{},mini},&error) && d.selection()==vaseId &&
          d.selectedObject()["kind"]=="radio" && d.selectedObject()["restsOn"]==atVase["restsOn"] &&
          d.selectedObject()["x"]==atVase["x"] && d.selectedObject()["angle"]==atVase["angle"],
          "replacement retains pose, identity and support");
    d.undo.undo();
    check(!d.replaceFurniture({{},d.candidate("sofa",{})},&error,vaseId) &&
          d.data()==afterCarry,"invalid swap is atomic");
    d.select(bedId);
    check(d.addMattress(&error) && d.selectedObject()["kind"]=="mattress" &&
          d.selectedObject()["restsOn"].toObject()["id"]==bedId &&
          near(d.selectedObject()["y"].toDouble(),.4392),"fitted mattress rests on bed instead of headboard");
    const auto mattressId=d.selection();
    d.select(bedId);
    check(!d.addMattress(&error),"no duplicate fitted mattress");
    auto shift=bedPose;shift["angle"]=90;shift["x"]=5.65;
    check(d.move(shift) && near(object(mattressId)["angle"].toDouble(),90) &&
          near(object(mattressId)["z"].toDouble(),1.5),"bed carries fitted mattress around its pivot");
    const auto shifted=d.data();
    check(d.save(out.filePath("bed.kriv"),&error),"save fitted mattress");
    d.undo.undo();d.undo.undo();
    check(d.data()==afterCarry,"undo mattress and bed move");
    d.undo.redo();d.undo.redo();
    check(d.data()==shifted,"redo mattress and bed move");
    d.undo.undo();d.undo.undo();
    const auto wallFit=d.besideWall(d.candidate("desk",{.79,.475},true),false);
    check(near(wallFit["x"].toDouble(),.751) && near(wallFit["z"].toDouble(),.426) &&
          d.canPlace(wallFit),"nearby finished walls capture two sides of a desk in a corner");
    const auto freeFixture=d.candidate("desk",{.79,.475},true);
    d.setPlannerPlacement(false);
    check(d.besideWall(freeFixture,false)==freeFixture,"Free is independent of the wall magnet");
    d.setPlannerPlacement(true);
    // Grab a supported stack from above. Both the old object and its load
    // must be ignored by the picker, so the cloth underneath remains hittable.
    v->axisView(1,1);QTest::qWait(200);
    const auto grip=v->project({3.6f,.82f,3.18f}).toPoint();
    const auto slide=v->project({3.44f,.82f,3.63f}).toPoint();
    QTest::mousePress(v,Qt::LeftButton,{},grip);QTest::mouseMove(v,slide,70);
    QTest::keyPress(v,Qt::Key_Control);QTest::qWait(140);
    const auto carried=v->placementPreview();
    qInfo()<<"Support drag"<<d.selection()<<carried;
    check(d.selection()==bookId && carried["restsOn"].toObject()["id"]==clothId &&
          near(carried["y"].toDouble(),.764) && d.canPlace(carried) && d.data()==afterCarry,
          "precision drag keeps the stack on the selected support");
    frame("support-preview.png");
    QTest::keyClick(v,Qt::Key_Escape);QTest::keyRelease(v,Qt::Key_Control);
    QTest::mouseRelease(v,Qt::LeftButton,{},slide);QTest::qWait(70);
    check(d.data()==afterCarry && v->placementPreview().isEmpty(),"Esc restores the entire surface preview");
    // Alt replaces the model actually under the pointer, without moving
    // the current selection or touching the document during preview.
    const auto oldSeat=d.objects().at(4).toObject();
    d.select(oldSeat["id"].toString());v->isometricView();v->frameSelection();d.select({});
    frame("support-chair-before.png");
    v->axisView(1,1);QTest::qWait(140);
    const auto seatPoint=v->project({1.f,.5f,3.2f}).toPoint();
    QMimeData stool;stool.setData(FurnitureMime,"stool");
    QDragEnterEvent enterSeat(seatPoint,Qt::CopyAction,&stool,Qt::LeftButton,Qt::AltModifier);
    QApplication::sendEvent(v,&enterSeat);QTest::qWait(120);
    check(v->placementPreview()["kind"]=="stool" && v->placementPreview()["id"]==oldSeat["id"] &&
          d.data()==afterCarry,"Alt drag previews a replacement in place");
    QDropEvent swapSeat(seatPoint,Qt::CopyAction,&stool,Qt::LeftButton,Qt::AltModifier);
    QApplication::sendEvent(v,&swapSeat);QTest::qWait(110);
    check(swapSeat.isAccepted() && d.selectedObject()["kind"]=="stool" && d.selection()==oldSeat["id"].toString() &&
          d.objects().size()==afterCarry["objects"].toArray().size(),"replacement has no duplicate");
    d.select({});v->isometricView();
    frame("support-chair-after.png");
    d.undo.undo();check(d.data()==afterCarry,"undo model swap");
    check(v->placeCamera({3.6,2.5},{3.6,0},1.4),"camera faces a clear wall");
    QTest::qWait(170);
    const auto wallPoint=v->rect().center();
    QMimeData carpet;carpet.setData(FurnitureMime,"rug");
    QDragEnterEvent wallEnter(wallPoint,Qt::CopyAction,&carpet,Qt::LeftButton,{});
    QApplication::sendEvent(v,&wallEnter);QTest::qWait(100);
    const auto upright=v->placementPreview();
    check(upright["hung"].toBool() && near(upright["d"].toDouble(),.015) &&
          upright["wallAnchor"].toObject()["wall"]==0 && d.data()==afterCarry,
          "direct rug preview rotates onto the picked wall");
    QDropEvent hang(wallPoint,Qt::CopyAction,&carpet,Qt::LeftButton,{});
    QApplication::sendEvent(v,&hang);QTest::qWait(150);
    check(hang.isAccepted() && d.selectedObject()["z"]==upright["z"] &&
          d.selectedObject()["angle"]==upright["angle"],"rug drop commits preview on the wall");
    check(v->placeCamera({1.65,4.15},{3.85,.1},1.45),"view the mounted rug from across the room");
    v->orbitBy({0,-9});
    frame("support-wall.png");
    check(v->placeCamera({3.6,2.5},{3.6,0},1.4),"return to paint the selected side");
    const auto alongWall=d.moved({4,1.5},true);
    check(near(alongWall["z"].toDouble(),upright["z"].toDouble()) &&
          near(alongWall["x"].toDouble(),4.),"Plan slides the rug instead of lifting it off the wall");
    d.undo.undo();QTest::qWait(150);
    QTest::mouseClick(v,Qt::RightButton,{},wallPoint);QTest::qWait(100);
    auto *paintSide=v->findChild<QAction *>("paint-context-face");
    check(paintSide && paintSide->isEnabled(),"right-click addresses this wall side");
    paintSide->trigger();QTest::qWait(180);
    auto *fill=v->findChild<QPushButton *>("fill-wall-side");
    check(fill && fill->isVisible() && fill->isEnabled(),"palette opens with the clicked side selected");
    QTest::mouseClick(fill,Qt::LeftButton);QTest::qWait(120);
    check(!d.room()["wallPaint"].toObject().isEmpty(),"one fill paints the targeted side");
    w.findChild<QAction *>("paint-wall-side")->setChecked(false);
    d.undo.undo();check(d.data()==afterCarry,"undo wall colour independently of furniture");
    d.select(bedId);
    check(d.addMattress(&error),"fit mattress in furnished room");
    d.select(bedId);v->fit();v->isometricView();v->frameSelection();
    frame("support-fitted-bed.png");
    d.select(deskId);v->frameSelection();
    frame("support-fitted-desk.png");
    // Export the native bed as a separate public mesh and import its root.
    // Its top bound is a headboard. The bedding must land below that bound.
    const auto exportPath=out.filePath("furnished-layout.glb");
    check(v->exportBlender(exportPath,&error),"export fitted textiles and bed");
    QFile exported(exportPath);check(exported.open(QIODevice::ReadOnly),"read exported room");
    const auto bytes=exported.readAll();
    const auto roots=readGlb(bytes,&error);
    int bedNode=-1;
    for(int i=0;i<roots.size();++i)if(roots.at(i).name==bedPose["name"].toString())bedNode=i;
    const auto imported=d.prepareFurniture(bytes,bedNode,1.,"Imported frame",&error);
    check(imported.has_value(),"prepare the exported bed as a plain GLB");
    d.newModel();
    check(d.newRoom({{0,0},{5,0},{5,5},{0,5}},&error) &&
          d.placeFurniture(*imported,QPointF(2.5,2.5),&error),"place imported frame");
    const auto host=d.selectedObject();
    check(d.addMattress(&error) && d.selectedObject()["y"].toDouble()<host["h"].toDouble()-.1 &&
          d.selectedObject()["w"].toDouble()>1.3 && d.selectedObject()["d"].toDouble()>1.6,
          "imported mattress uses the measured sleeping surface, not the highest vertex");
    v->fit();v->isometricView();d.select(host["id"].toString());v->frameSelection();
    frame("support-imported-bed.png");
    // A My models replacement may have a measured deck below its highest
    // point. It must carry the existing textile as-is, not silently resize it.
    auto importedCopy=*imported;importedCopy.item["name"]="Frame copy";
    const auto importedPadId=d.objects().last().toObject()["id"].toString();
    const auto padBefore=object(importedPadId);
    check(d.replaceFurniture(importedCopy,&error,host["id"].toString()) &&
          object(importedPadId)["restsOn"]==padBefore["restsOn"] &&
          near(object(importedPadId)["y"].toDouble(),padBefore["y"].toDouble()),
          "a copied imported bed retains contact below the headboard");
    d.newModel();
    check(d.newRoom({{0,0},{6,0},{6,5},{0,5}},&error) &&
          d.place(d.candidate("desk",{3,2.5})),"fresh table for a My models swap");
    const auto hostId=d.selection();
    check(d.addTablecloth(&error),"fit a cloth to the original desk");
    const auto coverId=d.selection();
    const auto originalCover=object(coverId);
    check(d.place(d.onSurface(d.candidate("books",{3.3,2.5}),coverId)),"keep a load on the fitted cloth");
    const auto loadId=d.selection();
    const auto deskMesh=Viewport::builtinGeometry("desk");
    const auto copyBytes=furnitureGlb("Workshop desk",deskMesh,{});
    const auto full=d.prepareFurniture(copyBytes,0,1.,"Workshop desk",&error);
    const auto small=d.prepareFurniture(copyBytes,0,.72,"Small desk",&error);
    check(full && small,"prepare an identical desk and a smaller copy from the same GLB");
    const auto originalDesk=d.data();
    const auto undoDesk=d.undo.index();
    d.select(hostId);v->fit();v->isometricView();v->frameSelection();v->axisView(1,1);QTest::qWait(170);
    const auto coverPoint=v->project({2.7f,.764f,2.5f}).toPoint();
    CatalogAssetDrag dragCopy(*full);
    QDragEnterEvent overCloth(coverPoint,Qt::CopyAction,&dragCopy,Qt::LeftButton,Qt::AltModifier);
    QApplication::sendEvent(v,&overCloth);QTest::qWait(90);
    check(v->placementPreview()["id"]==hostId && v->placementPreview()["kind"]=="import" &&
          d.data()==originalDesk && d.undo.index()==undoDesk,"Alt over the cloth previews the desk beneath without mutation");
    QDropEvent replaceDesk(coverPoint,Qt::CopyAction,&dragCopy,Qt::LeftButton,Qt::AltModifier);
    QApplication::sendEvent(v,&replaceDesk);QTest::qWait(140);
    check(replaceDesk.isAccepted() && d.undo.index()==undoDesk+1 && object(hostId)["kind"]=="import" &&
          object(coverId)["w"]==originalCover["w"] && object(coverId)["d"]==originalCover["d"] &&
          object(coverId)["restsOn"].toObject()["id"]==hostId &&
          object(loadId)["restsOn"].toObject()["id"]==coverId && near(object(loadId)["y"].toDouble(),full->item["h"].toDouble()+.004),
          "a compatible GLB replaces the desk under the cloth and books in one command");
    const auto copied=d.data();
    check(!d.replaceFurniture(*small,&error,hostId) && d.data()==copied && d.undo.index()==undoDesk+1,
          "undersized copy is rejected without shrinking the cloth or changing history");
    QVector<Vertex> splitTop;
    for(float sign:{-1.f,1.f})for(auto vertex:deskMesh){
        vertex.x=vertex.x*.28f+sign*.36f*float(full->item["w"].toDouble());
        splitTop.append(vertex);
    }
    const auto hollow=d.prepareFurniture(furnitureGlb("Split support",splitTop,{}),0,1.,"Split support",&error);
    check(hollow && near(hollow->item["w"].toDouble(),full->item["w"].toDouble()) &&
          near(hollow->item["d"].toDouble(),full->item["d"].toDouble()) &&
          !d.replaceFurniture(*hollow,&error,hostId) && d.data()==copied && d.undo.index()==undoDesk+1,
          "matching outer dimensions cannot hide a gap under the cloth");
    d.undo.undo();check(d.data()==originalDesk,"Undo removes only the replacement and its unused asset");
    d.undo.redo();check(d.data()==copied,"Redo restores the complete imported assembly");
    const auto swapPath=out.filePath("covered-swap.kriv");
    check(w.savePath(swapPath) && w.openPath(swapPath) && d.data()==copied,
          "the GLB, cloth and load reopen with their links intact");
    // A fitted frame belongs to a finished face, not an old world point.
    d.newModel();
    check(d.newRoom({{0,0},{7,0},{7,5},{0,5}},&error),"mounted scene");
    const auto portrait=d.wallPlacement(d.candidate("picture",{}),1,false,&error,QPointF(3.,1.55));
    check(d.place(portrait),"frame on right-hand wall");
    const auto pictureId=d.selection();
    auto offset=[&](){return wallAxis(d.room(),1).x1()-object(pictureId)["x"].toDouble();};
    const auto origin=offset();
    check(d.setThickness(.24,&error) && near(offset(),origin+.02),"frame follows a thicker wall face");
    const auto lining=[](const QString &id){return QJsonArray{QJsonObject{{"id",id},{"name","Cladding"},{"thickness",.02},
        {"material",QJsonObject{{"name","Board"},{"color","#819685"},{"roughness",.8}}}}};};
    check(d.setWallLayers(1,true,lining("frame-side"),&error) && near(offset(),origin+.04),
          "a physical lining moves the frame onto the finished side");
    const auto lined=d.data();
    const auto beforeResize=d.undo.index();
    check(!d.previewLength(0,7.66,&error).isEmpty() && d.data()==lined &&
          d.resizeWall(0,7.66,&error) && d.undo.index()==beforeResize+1 &&
          near(offset(),origin+.04) && near(d.selectedObject()["z"].toDouble(),3.),
          "translated wall carries the frame in a single edit");
    const auto expanded=d.data();
    d.undo.undo();check(d.data()==lined,"undo wall and mounted frame together");
    d.undo.redo();check(d.data()==expanded,"redo wall and mounted frame together");
    check(!d.setOpening({1,-1,false},{{"offset",3.},{"width",.9},{"height",2.1}},&error) &&
          d.undo.index()==beforeResize+1 && d.data()==expanded,"a new door cannot cut through a mounted frame");
    const auto previousX=d.selectedObject()["x"].toDouble();
    d.setPlannerPlacement(false);
    auto detached=d.selectedObject();detached["x"]=3.;
    check(d.move(detached) && !d.selectedObject().contains("wallAnchor") && near(d.selectedObject()["x"].toDouble(),3.),
          "moving in Free releases the wall without changing the chosen pose");
    d.undo.undo();
    check(d.setThickness(.3,&error) && !d.selectedObject().contains("wallAnchor") &&
          near(d.selectedObject()["x"].toDouble(),previousX),
          "a Free wall edit releases the old attachment");
    d.undo.undo();d.setPlannerPlacement(true);
    check(d.data()==expanded,"undo restores the original wall attachment");
    check(d.addPartition({3.8,0},{3.8,5},&error),"create two-sided carrier");
    const auto reverse=d.wallPlacement(d.candidate("rug",{}),4,true,&error,QPointF(2.5,1.4));
    check(d.place(reverse) && d.objectAt({reverse["x"].toDouble(),2.5})==d.selection(),
          "the hanging rug can be picked directly in Plan");
    check(d.setWallLayers(4,true,lining("reverse-side"),&error) && d.selectedObject()["x"]==reverse["x"] &&
          d.setWallLayers(4,false,lining("rug-side"),&error) &&
          near(std::abs(d.selectedObject()["x"].toDouble()-reverse["x"].toDouble()),.02),
          "only the occupied partition face carries its rug");
    check(d.place(d.candidate("rug",{6.3,3.},true)) && d.objectAt({6.3,3.})==d.selection(),
          "exposed floor rug is draggable in Plan");
    check(d.place(d.candidate("chair",{6.3,3.},true)) && d.objectAt({6.3,3.})==d.selection(),
          "furniture takes precedence over the floor rug");
    const auto mountedPath=out.filePath("mounted-layout.kriv");
    const auto mountedLayout=d.data();
    check(w.savePath(mountedPath) && w.openPath(mountedPath) && d.data()==mountedLayout &&
          d.setThickness(.26,&error) && near(offset(),origin+.05),
          "reopened frame follows subsequent edits to the shell");
    // Confirm the mounted item remains usable as a frame and the measured
    // face can still be painted. All geometry and artwork are built in.
    d.select(pictureId);
    QFile poster(out.filePath("portrait.bin"));
    check(poster.open(QIODevice::ReadWrite|QIODevice::Truncate) &&
          Viewport::builtinPortrait("sofa").save(&poster,"PNG") && poster.seek(0) &&
          d.attachPicture(poster.readAll(),false,&error),"fit artwork to the moved frame");
    check(d.setWallFill({1,1},QColor("#8c9d8b"),&error),"paint the finished side behind the artwork");
    auto sideboard=d.candidate("cabinet",{7.43,3.},true);sideboard["angle"]=-90.;
    check(d.place(sideboard),"sideboard below the mounted frame");
    const auto cabinetId=d.selection();
    check(d.place(d.onSurface(d.candidate("books",{7.45,2.5},true),cabinetId)) &&
          d.place(d.onSurface(d.candidate("vase",{7.43,3.45},true),cabinetId)) &&
          d.place(d.candidate("lamp",{7.3,1.73},true)) &&
          d.place(d.candidate("plant",{7.25,4.3},true)),"furnish the wall with freestanding and supported items");
    d.select({});
    w.setViewMode(ViewMode::MaterialPreview);
    check(v->placeCamera({4.5,1.65},{7.63,3.},1.4),"inspect wall-contact scene");
    v->orbitBy({0,-14});
    frame("support-mounted-layout.png");
}

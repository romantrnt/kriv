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
}

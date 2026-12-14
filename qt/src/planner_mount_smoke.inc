// SPDX-License-Identifier: MIT
// Exercise a real external mesh, not the bounding box. A shelving unit
// with an open bay is yawed *inside* its GLB; its item angle is still 0.
{
    d.newModel();
    check(d.newRoom({{0,0},{7,0},{7,5},{0,5}},&error),"mount scene");
    const auto panel=[](QVector<Vertex> &mesh,QVector3D centre,QVector3D size,QVector3D color){
        QVector3D p[8];
        for(int i=0;i<8;i++)p[i]=centre+QVector3D((i&1)?.5f:-.5f,(i&2)?.5f:-.5f,(i&4)?.5f:-.5f)*size;
        auto face=[&](int a,int b,int c,int e){
            const auto n=QVector3D::crossProduct(p[b]-p[a],p[c]-p[a]).normalized();
            for(int j:{a,b,c,a,c,e})mesh.append({p[j].x(),p[j].y(),p[j].z(),n.x(),n.y(),n.z(),color.x(),color.y(),color.z(),5});
        };
        face(0,2,3,1);face(4,5,7,6);face(0,1,5,4);
        face(2,6,7,3);face(0,4,6,2);face(1,3,7,5);
    };
    const QVector3D oak(.34f,.18f,.09f),brass(.48f,.25f,.09f),ink(.06f,.075f,.07f);
    QVector<Vertex> shelves,flag,light;
    for(float x:{-.73f,.73f})panel(shelves,{x,.7f,0},{.04f,1.4f,.54f},oak);
    for(float y:{.02f,.59f,1.38f})panel(shelves,{0,y,0},{1.42f,.04f,.54f},oak);
    QMatrix4x4 turn;turn.rotate(-22.f,0.f,1.f,0.f);
    for(auto &u:shelves){
        const auto p=turn.mapVector({u.x,u.y,u.z}),n=turn.mapVector({u.nx,u.ny,u.nz});
        u.x=p.x();u.y=p.y();u.z=p.z();u.nx=n.x();u.ny=n.y();u.nz=n.z();
    }
    const QVector3D centre(3,0,2.5f);
    const auto outward=turn.mapVector({1,0,0});
    const auto pin=centre+turn.mapVector({.75f,1.037f,.017f});
    const auto target=[&](QVector3D point){return v->project(point).toPoint();};
    const auto load=[&](QString name,const QVector<Vertex> &mesh){
        auto value=d.prepareFurniture(furnitureGlb(name,mesh,{}),0,1.,name,&error);
        check(value.has_value(),"prepare a real GLB part");
        return value.value();
    };
    const auto fixture=load("Open oak shelves",shelves);
    check(d.placeFurniture(fixture,QPointF(3.,2.5),&error),"open shelving unit");
    const auto owner=d.selection();
    auto enter=[&](QMimeData &data,QPoint at,Qt::KeyboardModifiers modifier=Qt::ControlModifier){
        QDragEnterEvent event(at,Qt::CopyAction,&data,Qt::LeftButton,modifier);
        QApplication::sendEvent(v,&event);QTest::qWait(45);
        return v->placementPreview();
    };
    auto place=[&](QMimeData &data,QPoint at,Qt::KeyboardModifiers modifier=Qt::ControlModifier){
        QDropEvent event(at,Qt::CopyAction,&data,Qt::LeftButton,modifier);
        QApplication::sendEvent(v,&event);QTest::qWait(95);
        return event.isAccepted();
    };
    auto leave=[&](){QDragLeaveEvent event;QApplication::sendEvent(v,&event);};
    check(v->placeCamera({1.99,4.45},{3.,2.5},.96),"look through the open bay");
    QTest::qWait(140);
    QMimeData stack;stack.setData(FurnitureMime,"books");
    const auto shelfAt=target({3,.61f,2.5f});
    const auto deckPreview=enter(stack,shelfAt);
    check(deckPreview["restsOn"].toObject()["id"]==owner && near(deckPreview["y"].toDouble(),.61) &&
          place(stack,shelfAt),"a real middle shelf receives books, never the top of the box");
    const auto booksKey=d.selection();
    // A small bracket sits at the foot and to the side of a tall post.
    // The full pennant is deliberately taller than the available surface.
    panel(flag,{0,.07f,.012f},{.12f,.14f,.024f},ink);
    panel(flag,{0,.07f,.071f},{.038f,.04f,.122f},brass);
    panel(flag,{0,.475f,.128f},{.021f,.91f,.021f},brass);
    panel(flag,{-.156f,.744f,.128f},{.3f,.21f,.012f},{.62f,.14f,.07f});
    const auto pennant=load("Brass flag bracket",flag);
    check(v->placeCamera({5.12,4.19},{3.45,2.6},1.04),"see shelf and real right face");
    d.select({});QTest::qWait(150);
    const auto original=d.data();
    const auto grab=target(pin);
    {
        CatalogAssetDrag bracket(pennant);
        const auto test=enter(bracket,grab);
        const auto joint=test["restsOn"].toObject();
        const auto socket=joint["face"].toObject()["socket"].toArray();
        check(joint["id"]==owner && test["hung"].toBool() && !test.contains("wallAnchor") &&
              std::abs(test["angle"].toDouble()-68.)<.02 && socket.size()==2 &&
              std::abs(socket.at(0).toDouble()-.123)<.001 && std::abs(socket.at(1).toDouble()-.07)<.001 &&
              std::abs(test["y"].toDouble()-.967)<.008 && d.canPlace(test) && d.data()==original,
              "rear plate, not centre or box normal, drives the hover");
        frame("support-mount-preview.png");
        check(place(bracket,grab) && d.selectedObject()["restsOn"]==joint,"drop commits the exact side anchor");
    }
    const auto flagKey=d.selection();
    const auto mountedFlag=d.selectedObject();
    d.select({});
    frame("support-mount-shelf.png");
    const auto onSide=d.data();
    const auto pinAt=Viewport::mountAnchor(mountedFlag);
    const auto exactAnchor=pinAt+QPointF(.0462,-.0843);
    const auto adjusted=v->withMountAnchor(mountedFlag,exactAnchor);
    check(!adjusted.isEmpty() && d.move(adjusted) &&
          QLineF(Viewport::mountAnchor(object(flagKey)),exactAnchor).length()<.00001,
          "precise bracket offsets and height use the measured panel");
    d.undo.undo();check(d.data()==onSide,"undo exact offsets");
    check(v->withMountAnchor(mountedFlag,pinAt+QPointF(.44,0)).isEmpty(),
          "exact input cannot slide the plate beyond an edge");
    d.undo.undo();check(d.data()==original,"undo a side mount");
    d.undo.redo();check(d.data()==onSide,"redo a side mount");
    const auto host=object(owner);
    auto pose=host;pose["x"]=4.;pose["z"]=2.25;pose["angle"]=90;
    const auto before=d.undo.index();
    check(d.move(pose) && d.undo.index()==before+1,"turn shelf, side fixture and books in a single edit");
    const auto carriedFlag=object(flagKey);
    check(near(carriedFlag["x"].toDouble(),4.+mountedFlag["z"].toDouble()-2.5) &&
          near(carriedFlag["z"].toDouble(),2.25-mountedFlag["x"].toDouble()+3.) &&
          near(carriedFlag["angle"].toDouble(),mountedFlag["angle"].toDouble()+90.) &&
          near(object(booksKey)["angle"].toDouble(),90.),"local normal, asymmetric bracket and horizontal load rotate once");
    const auto turned=d.data();
    d.undo.undo();check(d.data()==onSide,"undo side and deck together");
    d.undo.redo();check(d.data()==turned,"redo side and deck together");
    const auto saved=out.filePath("mount.kriv");
    check(w.savePath(saved) && w.openPath(saved) && d.data()==turned &&
          d.move(host) && object(flagKey)==mountedFlag,"save, reopen and return the carrier to its original pose");
    d.select(owner);
    auto resizedFace=host;resizedFace["d"]=.4;
    check(!d.move(resizedFace) && !d.replaceFurniture({{},d.candidate("cabinet",{})},&error,owner) &&
          d.data()==onSide,"do not assume the same triangle on a new or resized host");
    d.setPlannerPlacement(false);
    check(d.move(pose) && !object(flagKey).contains("restsOn") && object(flagKey)["x"]==mountedFlag["x"],
          "Free leaves the mounted fixture in place and releases its link");
    d.undo.undo();d.setPlannerPlacement(true);
    check(d.data()==onSide,"undo a Free release");
    d.select(owner);d.removeSelection();
    check(!object(flagKey).contains("restsOn") && !object(booksKey).contains("restsOn"),
          "deleting the host leaves no dangling mount");
    d.undo.undo();check(d.data()==onSide,"restore owner with both attachments");
    // The cursor can point through the open bay or past the top. The
    // retained contact is the socket/feet, not the triangle behind them.
    const auto slide=[&](QVector3D from,QVector3D to,const QString &id) {
        const auto src=target(from),dest=target(to);
        QTest::mouseMove(v,src,25);QTest::mousePress(v,Qt::LeftButton,{},src);
        QMouseEvent move(QEvent::MouseMove,dest,v->mapToGlobal(dest),Qt::NoButton,Qt::LeftButton,Qt::ControlModifier);
        QApplication::sendEvent(v,&move);QTest::qWait(75);
        const auto drag=v->placementPreview();
        check(d.selection()==id && drag["restsOn"].toObject()["id"]==owner &&
              d.canPlace(drag) && d.data()==onSide,"preserve the real grip above or beyond the host");
        QTest::mouseRelease(v,Qt::LeftButton,Qt::ControlModifier,dest);QTest::qWait(75);
        check(object(id)==drag && d.data()!=onSide,"commit a retained grip exactly");
        d.undo.undo();check(d.data()==onSide,"undo the slide");QTest::qWait(60);
    };
    check(v->placeCamera({1.99,4.45},{3.,2.5},.96),"open bay at eye level");QTest::qWait(145);
    slide({3,.665f,2.54f},centre+turn.mapVector({-.315f,.665f,.035f}),booksKey);
    check(v->placeCamera({5.53,4.39},{3.45,2.6},1.34),"see the projecting pennant");QTest::qWait(145);
    slide(pin+turn.mapVector({.129f,.674f,.156f}),pin+turn.mapVector({.129f,.58f,.092f}),flagKey);
    // A wall sconce can move from a real finished wall onto the shelf
    // without changing the click-to-switch and Alt-select gestures.
    // A window on the same run, with a seat below its sill. Both light
    // states and every stage of the hand-off use the same camera and room.
    check(d.setOpening({0,-1,true},{{"offset",2.22},{"width",1.8},{"height",1.3},{"sill",.98}},&error)
          && d.place(d.candidate("sofa",{2.22,.83})) && d.place(d.candidate("plant",{3.84,.76})),
          "furnish the window bay clear of the sconce");
    auto *windowLight=w.findChild<QToolButton *>("direct-window-light");
    check(windowLight && windowLight->isVisible() && !windowLight->isChecked(),"viewport light command available");
    QTest::mouseClick(windowLight,Qt::LeftButton);
    check(d.room().contains("windowLook") && v->interiorLighting(),"window light applies in the working viewport");
    d.setLighting(2);
    // Exercise the ninth emitter in the actual drag/release path. The
    // other eight lamps are behind the chosen view; they may not suppress
    // the beam on the visible wall, during placement or after deselection.
    for(int i=0;i<8;++i){
        auto dim=d.candidate("lamp",{.54+i*.73,4.56});
        dim["w"]=.24;dim["d"]=.24;dim["h"]=.33;
        dim["on"]=true;dim["brightness"]=.08;
        check(d.place(dim),"preceding switched-on lamp");
    }
    panel(light,{0,.09f,.01f},{.11f,.18f,.02f},ink);
    panel(light,{0,.095f,.085f},{.026f,.028f,.145f},brass);
    panel(light,{0,.17f,.14f},{.13f,.16f,.1f},{.84f,.65f,.31f});
    auto sconce=load("Brass sconce",light);
    sconce.item["on"]=true;
    sconce.item["behavior"]=QJsonObject{{"type","light"},{"mount","wall"},{"anchorSource","material"},
        {"defaultOn",true},{"emitters",QJsonArray{QJsonObject{{"position",QJsonArray{.5,.33,.74}},
        {"direction",QJsonArray{0,-1,-.16}},{"coneDegrees",96.},{"color","#ffe7bc"},{"intensity",2.}}}}};
    check(v->placeCamera({4.55,4.1},{4.55,0},.995),"aim at a visible finished wall");
    QTest::qWait(150);
    const auto wallPin=v->rect().center();
    {
        CatalogAssetDrag plain(pennant);
        const auto hang=enter(plain,wallPin);
        check(hang.contains("wallAnchor") && std::abs(hang["y"].toDouble()-.925)<.009 &&
              std::abs(hang["x"].toDouble()-4.427)<.01,
              "an untagged bracket can also hang by its actual socket on a room wall");
        leave();
    }
    {
        CatalogAssetDrag lamp(sconce);
        const auto onWall=enter(lamp,wallPin);
        check(onWall.contains("wallAnchor") && !onWall.contains("restsOn"),"real wall contact of light");
        QWheelEvent space(wallPin,v->mapToGlobal(wallPin),{},QPoint(0,120),Qt::LeftButton,{},Qt::NoScrollPhase,false);
        QApplication::sendEvent(v,&space);
        check(near(v->placementPreview()["z"].toDouble()-onWall["z"].toDouble(),.001),
              "the same wheel adjusts stand-off from a finished wall");
        check(place(lamp,wallPin) && d.lightState(d.selection()).value_or(false) &&
              near(d.selectedObject()["wallAnchor"].toObject()["gap"].toDouble(),.005),
              "directly attach a lit sconce to a finished wall");
    }
    const auto lampKey=d.selection();
    const auto lampRoom=d.data();
    const auto sources=lightInstances(d.objects(),lampRoom["motions"].toArray());
    check(sources.size()==9 && sources.last().toObject().contains("direction"),
          "the sconce is outside the former first-eight budget");
    check(d.setThickness(.24,&error) && near(object(lampKey)["wallAnchor"].toObject()["gap"].toDouble(),.005),
          "wall changes retain the exact sconce offset");
    d.undo.undo();check(d.data()==lampRoom,"undo the wall and its spaced sconce together");
    check(v->placeCamera({5.05,4.37},{3.86,1.65},1.06),"wall sconce and open shelves in one view");
    d.select({});QTest::qWait(150);
    frame("support-mount-wall-light.png");
    const auto wallOn=v->grabFramebuffer();
    check(!wallOn.isNull(),"the live scene has a framebuffer");
    const auto fixedLamp=object(lampKey);
    const auto fromLamp=target({float(fixedLamp["x"].toDouble()),float(fixedLamp["y"].toDouble()+.17),
                               float(fixedLamp["z"].toDouble()+.09)});
    const auto toLamp=target(centre+turn.mapVector({.75f,.765f,.025f}));
    const auto pull=[&](){
        QTest::mousePress(v,Qt::LeftButton,{},fromLamp);QTest::mouseMove(v,toLamp,60);
        QTest::keyPress(v,Qt::Key_Control);QTest::qWait(60);
        check(d.selection()==lampKey && v->placementPreview()["restsOn"].toObject()["id"]==owner &&
              !v->placementPreview().contains("wallAnchor") && d.data()==lampRoom,
              "drag the light from room wall to a vertical panel without switching it");
        QWheelEvent gap(toLamp,v->mapToGlobal(toLamp),{},QPoint(0,120),Qt::LeftButton,Qt::ControlModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(v,&gap);
        QWheelEvent fine(toLamp,v->mapToGlobal(toLamp),{},QPoint(0,120),Qt::LeftButton,Qt::ShiftModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(v,&fine);
        const auto gapPose=v->placementPreview();
        check(near(gapPose["restsOn"].toObject()["face"].toObject()["gap"].toDouble(),.0021) &&
              std::abs(gapPose["angle"].toDouble()-68.)<.02 &&
              d.mountGap(gapPose,.026).isEmpty(),"wheel and Shift-wheel adjust the gap, not the normal");
    };
    pull();
    QTest::keyClick(v,Qt::Key_Escape);QTest::keyRelease(v,Qt::Key_Control);
    QTest::mouseRelease(v,Qt::LeftButton,{},toLamp);QTest::qWait(60);
    check(d.data()==lampRoom && v->placementPreview().isEmpty(),"Esc cancels side remount and gap together");
    pull();
    const auto finalLink=v->placementPreview()["restsOn"].toObject();
    frame("support-mount-live.png");
    const auto live=v->grabFramebuffer();
    check(d.data()==lampRoom && v->placementPreview()["restsOn"]==finalLink,
          "the held light stays on the prospective face without committing");
    QTest::mouseRelease(v,Qt::LeftButton,{},toLamp);QTest::keyRelease(v,Qt::Key_Control);QTest::qWait(100);
    check(object(lampKey)["restsOn"]==finalLink && d.lightState(lampKey).value_or(false),
          "release commits the exact side preview without switching off");
    const auto lampSide=d.data();
    const auto lampPose=object(lampKey);
    const auto lampCentre=QVector3D(float(lampPose["x"].toDouble()),float(lampPose["y"].toDouble()+.17),
                                    float(lampPose["z"].toDouble()))+outward*.055f;
    d.select({});frame("support-mount-shelf-light.png");
    const auto shelfOn=v->grabFramebuffer();
    // Read irradiance on actual receivers well below the mounting plate.
    // Positions are world points, never hard-coded screenshot coordinates.
    const auto wallProbe=target({4.55f,.68f,.10f});
    const auto sideProbe=target(centre+turn.mapVector({.75f,.46f,.025f}));
    const auto red=[&](const QImage &buffer,QPoint probe){
        const QPoint at(qRound(probe.x()*double(buffer.width())/v->width()),
                        qRound(probe.y()*double(buffer.height())/v->height()));
        const auto area=QRect(at-QPoint(5,5),QSize(11,11)).intersected(buffer.rect());
        if(area.isEmpty())return -1;
        int sum=0;
        for(int y=area.top();y<=area.bottom();++y)
            for(int x=area.left();x<=area.right();++x)sum+=qRed(buffer.pixel(x,y));
        return sum/(area.width()*area.height());
    };
    const auto wallA=red(wallOn,wallProbe),wallB=red(live,wallProbe),wallC=red(shelfOn,wallProbe);
    const auto sideA=red(wallOn,sideProbe),sideB=red(live,sideProbe),sideC=red(shelfOn,sideProbe);
    qInfo()<<"Live receiver red: wall"<<wallProbe<<wallA<<wallB<<wallC
           <<"panel"<<sideProbe<<sideA<<sideB<<sideC;
    check(wallB>=0 && sideA>=0 && wallA>wallB+4 && wallA>wallC+4 && sideB>sideA+4 && sideC>sideA+4,
          "the wall loses the beam and the shelf receives it before mouse release");
    d.setLighting(1);d.select({});frame("support-mount-overcast.png");
    check(v->grabFramebuffer()!=shelfOn,"cool and warm light differ at a fixed composition");
    d.undo.undo();check(d.data()==lampSide,"restore the warm composition without changing the mount");
    QTest::mouseClick(v,Qt::LeftButton,Qt::AltModifier,target(lampCentre));
    check(d.selection()==lampKey && d.data()==lampSide,"Alt selects the remounted light without toggling");
    QTest::mouseClick(v,Qt::LeftButton,{},target(lampCentre));
    check(!d.lightState(lampKey).value_or(true),"short click still switches a mounted light");
    d.select({});QTest::qWait(1250);frame("support-mount-off.png");
    check(red(v->grabFramebuffer(),sideProbe)+4<sideC,"turning off removes reflected light below the socket");
    d.undo.undo();check(d.data()==lampSide,"restore light independently of mounting");
    d.undo.undo();check(d.data()==lampRoom,"undo back to the original wall");
    d.select({});frame("support-mount-undo.png");
    const auto undone=v->grabFramebuffer();
    check(std::abs(red(undone,wallProbe)-wallA)<=2 && std::abs(red(undone,sideProbe)-sideA)<=2,
          "Undo restores both illuminated and unlit receivers");
    d.undo.redo();check(d.data()==lampSide,"redo exact bracket pose");
    d.select({});
    const auto start=v->rect().center();
    QTest::mousePress(v,Qt::MiddleButton,{},start);
    auto previous=v->grabFramebuffer();
    int changedFrames=0;
    for(int step=1;step<=6;++step){
        QTest::mouseMove(v,start+QPoint(-step*3,-step),25);
        const auto next=v->grabFramebuffer();
        if(!next.isNull() && previous!=next)++changedFrames;
        previous=next;
    }
    QTest::mouseRelease(v,Qt::MiddleButton,{},start+QPoint(-18,-6));
    check(changedFrames>=4 && d.data()==lampSide,"orbit redraws a lit mount without editing its pose");
    frame("support-mount-orbit.png");
    w.setViewMode(ViewMode::MaterialPreview);
    auto contactTest=[&](const QVector<Vertex> &mesh,const char *why,bool accepted=false){
        d.newModel();check(d.newRoom({{0,0},{7,0},{7,5},{0,5}},&error),"contact test");
        check(d.placeFurniture(load("Panel",mesh),QPointF(3,2.5),&error),"place test panel");
        check(v->placeCamera({3,4.32},{3,2.5},.85),"face test panel");QTest::qWait(120);
        const auto snapshot=d.data();
        CatalogAssetDrag lamp(sconce);
        const auto test=enter(lamp,v->rect().center());
        leave();
        check((accepted?test["restsOn"].toObject()["id"]==d.selection() && d.canPlace(test):test.isEmpty()) &&
              d.data()==snapshot,why);
    };
    QVector<Vertex> sheet,perforated,protrusion;
    panel(sheet,{0,.75f,0},{1.2f,1.5f,.002f},oak);
    contactTest(sheet,"a 2 mm trim is not a solid mounting face");
    // The cursor and all nine depth probes land on solid material. The
    // *area* test must still find this narrow slot between probes.
    panel(perforated,{-.291f,.75f,0},{.618f,1.5f,.04f},oak);
    panel(perforated,{.317f,.75f,0},{.566f,1.5f,.04f},oak);
    contactTest(perforated,"a narrow void through the contact patch blocks placement");
    panel(protrusion,{0,.75f,0},{1.2f,1.5f,.04f},oak);
    panel(protrusion,{.046f,.87f,.075f},{.018f,.04f,.11f},ink);
    contactTest(protrusion,"protruding hardware cannot pass through the fixture");
    // Thousands of coplanar triangles are still a continuous face. A
    // missing cell between depth probes remains a genuine hole.
    QVector<Vertex> fine;
    panel(fine,{0,.75f,0},{.15f,1.5f,.04f},oak);
    fine.remove(6,6); // replace just the front
    int slit=0;
    for(int j=-1;j<=64;j++)for(int i=0;i<64;i++){
        if(i==40 && j==38)slit=int(fine.size());
        for(int k:{0,1,3,0,3,2}){
            const int row=j+(k>>1);
            const float x=.15f*((i+(k&1))/64.f-.5f),y=row<0?0.f:row>64?1.5f:.722f+.004f*row;
            fine.append({x,y,.02f,0,0,1,oak.x(),oak.y(),oak.z(),5});
        }
    }
    contactTest(fine,"a densely tessellated panel accepts the same mounting pad",true);
    fine.remove(slit,6);
    contactTest(fine,"a missing cell between probes still rejects the mount");
    // The stock cabinet's top projects 20 mm beyond the panel. The
    // bracket fits below the lip, the post is clear of it by over 90 mm.
    d.newModel();check(d.newRoom({{0,0},{7,0},{7,5},{0,5}},&error),"stock test");
    check(d.place(d.candidate("cabinet",{3,2.5})) &&
          v->placeCamera({5.35,2.5},{3.,2.5},.5),"face a stock sideboard");
    const auto stock=d.selection();QTest::qWait(145);
    const auto behindLip=target({3.75f,.396f,2.5f});
    CatalogAssetDrag tab(pennant);
    check(enter(tab,behindLip)["restsOn"].toObject()["id"]==stock && place(tab,behindLip),
          "a projecting shelf lip may pass behind the offset pole, never through it");
    const auto bound=d.data();
    check(v->placeCamera({5.35,2.5},{3.,2.5},1.2),"find empty floor");
    v->orbitBy({0,-140});QTest::qWait(135);
    v->startMove();
    const auto releaseAt=target({4.22f,0.f,3.07f});
    QMouseEvent releaseMove(QEvent::MouseMove,releaseAt,v->mapToGlobal(releaseAt),Qt::NoButton,Qt::NoButton,Qt::ControlModifier);
    QApplication::sendEvent(v,&releaseMove);QTest::qWait(65);
    const auto released=v->placementPreview();
    check(!released.contains("hung") && !released.contains("restsOn") && d.canPlace(released),
          "ordinary unlabelled mounts are also placeable on the floor");
    QTest::keyClick(v,Qt::Key_Return);
    check(d.selectedObject()==released,"drop the standalone model");
    d.undo.undo();check(d.data()==bound,"undo the detach");
}

// SPDX-License-Identifier: MIT
// A single painted surface is shared by the cap and pedestal. Only the cap
// is a diffuser. The same GLB is also tested unlit and as a plain prop.
static QByteArray sampleFixture() {
    QVector<Vertex> mesh;
    auto band=[&](float a,float y,float b,float z,int material=0) {
        const auto point=[&](int i,float r,float h) {
            const float theta=i*float(std::acos(-1.))/32;
            const float x=std::cos(theta),v=std::sin(theta);
            const auto normal=y>=.214f ? QVector3D(r*x/.04f,(h-.214f)/(.126f*.126f),r*v/.04f).normalized()
                                       : QVector3D((z-y)*x,a-b,(z-y)*v).normalized();
            return Vertex{x*r,h,v*r,normal.x(),normal.y(),normal.z(),1,1,1,5,0,0,material};
        };
        for(int i=0;i<64;i++){
            const auto l=point(i,a,y),m=point(i,b,z),r=point(i+1,a,y),s=point(i+1,b,z);
            if(a>0)mesh<<l<<m<<r;
            if(b>0)mesh<<m<<s<<r;
        }
    };
    band(0,0,.094,0,1);band(.094,0,.094,.008,1);band(.094,.008,.088,.012,1);
    band(.088,.012,.083,.018,2);band(.083,.018,.066,.023,2);band(.066,.023,.042,.034,2);
    band(.042,.034,.034,.048,2);band(.034,.048,.03,.067,2);band(.03,.067,.03,.185,2);
    band(.03,.185,.053,.205,1);band(.053,.205,.194,.205,1);band(.194,.205,.199,.208);
    band(.199,.208,.2,.214);
    for(int i=0;i<24;i++){
        const auto a=i*std::acos(-1.)/48.,b=(i+1)*std::acos(-1.)/48.;
        band(.2*std::cos(a),.214+.126*std::sin(a),.2*std::cos(b),.214+.126*std::sin(b));
    }
    SurfaceMaterial paint;paint.name="Lacquer";paint.baseColor={.65f,.024f,.013f};paint.roughness=.32f;
    SurfaceMaterial trim;trim.name="Trim";trim.baseColor={.74f,.46f,.19f};trim.metallic=.67f;
    // The encoder normally batches by slot. Reuse the FIRST slot for
    // the final primitive without changing the chunk length, to emulate
    // an imported GLB whose two separate parts share one material.
    auto bytes=furnitureGlb("Table light",mesh,{paint,trim,paint});
    if(bytes.count("\"material\":5")!=1)throw std::runtime_error("Unexpected sample GLB");
    return bytes.replace("\"material\":5","\"material\":3");
}
static void exercisePlannerFixture(Window &w,const QDir &out) {
    auto check=[](bool ok,const char *label){if(!ok)throw std::runtime_error(label);qInfo().noquote()<<"PASS"<<label;};
    auto &d=w.document();auto *v=w.viewport();
    auto *planner=w.findChild<QAction *>("placement-policy");
    check(planner && d.objects().size()==22,"public living room and placement control available");
    planner->setChecked(true);w.setViewMode(ViewMode::MaterialPreview);v->setFocus();QTest::qWait(160);
    check(v->ready() && d.plannerPlacement(),"Planner is live in Material Preview");
    const auto write=[&](const QString &name,const QByteArray &bytes) {
        QFile file(out.filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size() && file.flush();
    };
    check(write("table.glb",sampleFixture()),"write the synthetic, two-part lacquered fixture");
    const auto mask=QJsonObject{{"material","Lacquer"},{"materialOccurrence",0},{"strength",.85}};
    const auto light=[](QString colour,QJsonObject diffuser,bool on=true){
        QJsonObject lamp{{"position",QJsonArray{.5,.69,.5}},{"color",colour},{"intensity",1.8}};
        if(!diffuser.isEmpty())lamp["diffuser"]=diffuser;
        return QJsonObject{{"type","light"},{"mount","surface"},{"defaultOn",on},
                           {"anchorSource","estimated"},{"emitters",QJsonArray{lamp}}};
    };
    const QString id="demo-12",red="#FF521F";
    QString error;
    auto read=[&](const QJsonObject &behavior){
        QJsonObject model{{"id","table-light"},{"name","Table light"},{"category","Lights"},
                          {"file","table.glb"},{"root",0},{"metresPerUnit",1}};
        if(!behavior.isEmpty())model["behavior"]=behavior;
        QJsonObject library{{"schema","kriv.asset-library"},{"version",1},{"name","Fixtures"},
                            {"assets",QJsonArray{model}}};
        if(!write("fixtures.json",QJsonDocument(library).toJson()))throw std::runtime_error("Write fixture library");
        return loadAssetLibrary(out.filePath("fixtures.json"),error);
    };
    for(const auto &bad:{QJsonObject{{"material",""}},QJsonObject{{"material","Lacquer"},{"color","#12"}},
                         QJsonObject{{"material","Lacquer"},{"materialOccurrence",.5}},
                         QJsonObject{{"material","Lacquer"},{"strength",4.1}},
                         QJsonObject{{"material","Lacquer"},{"min",QJsonArray{0,.4,0}}},
                         QJsonObject{{"material","Lacquer"},{"min",QJsonArray{0,.7,0}},{"max",QJsonArray{1,.4,1}}}})
        check(!read(light(red,bad)),"malformed diffuser rejected on library load");
    auto install=[&](const QJsonObject &behavior){
        const auto pack=read(behavior);
        if(!pack || pack->assets.size()!=1)throw std::runtime_error("Read fixture library");
        const auto sample=prepareLibraryAsset(d,pack->assets.first(),error);
        if(!sample || !d.replaceFurniture(*sample,&error,id))throw std::runtime_error("Place fixture from library");
        d.select(id);QTest::qWait(80);
    };
    install(light(red,mask,false));
    v->setFocus();QTest::keyClick(v,Qt::Key_Period);QTest::qWait(180);
    const auto middle=v->rect().center();
    QWheelEvent pullBack(middle,v->mapToGlobal(middle),{},QPoint(0,-240),{},Qt::NoModifier,Qt::ScrollUpdate,false);
    QApplication::sendEvent(v,&pullBack);QTest::qWait(130);
    const auto project=[&](QVector3D at){return v->project(at).toPoint();};
    const auto cap=project({-1.22f,.701f,.53f});
    const auto pedestal=project({-1.205f,.474f,.55f});
    const auto table=project({-.95f,.421f,.526f});
    const auto grab=[&](QString path) {
        d.select({});QTest::qWait(130);
        if(!path.isEmpty() && !w.grab().save(out.filePath(path+".png")))throw std::runtime_error("Save fixture window");
        return v->grabFramebuffer();
    };
    const auto unlit=grab("01-off");
    const auto before=d.data();const auto history=d.undo.index();const auto eye=v->cameraPosition();
    QTest::mouseClick(v,Qt::LeftButton,{},cap);QTest::qWait(150);
    check(d.selection()==id && d.data()==before && d.undo.index()==history && d.lightState(id)==false,
          "plain click selects the lamp without switching or creating an edit");
    check(w.grab().save(out.filePath("02-selected.png")),"capture normal selection");
    d.select({});
    auto toggle=[&](){QTest::mouseClick(v,Qt::LeftButton,Qt::AltModifier,cap);QTest::qWait(1275);};
    toggle();
    check(d.lightState(id)==true && d.selection().isEmpty() && d.undo.index()==history+1 &&
          v->cameraPosition()==eye && w.viewMode()==ViewMode::MaterialPreview,
          "Alt-click powers one lamp without moving the camera or switching shading");
    const auto lit=grab("03-on");
    auto probe=[&](const QImage &im,QPoint point){
        point=(QPointF(point)*im.devicePixelRatio()).toPoint();
        if(!im.rect().contains(point))throw std::runtime_error("Fixture probe outside viewport");
        const auto p=im.pixelColor(point);return QVector3D(p.red(),p.green(),p.blue());
    };
    const auto glow=probe(lit,cap)-probe(unlit,cap),spill=probe(lit,table)-probe(unlit,table);
    qInfo()<<"Unlit and lit (sRGB): cap"<<probe(unlit,cap)<<probe(lit,cap)
           <<"pedestal"<<probe(unlit,pedestal)<<probe(lit,pedestal)<<"table"<<probe(unlit,table)<<probe(lit,table);
    check(glow.x()>10 && glow.y()>10 && glow.y()>glow.z() &&
          spill.x()>25 && spill.x()>3*spill.y() && spill.y()>spill.z(),
          "warm source brightens the cap and the nearby wooden tabletop");
    const auto scene=d.data();
    const auto path=out.filePath("fixture.kriv");
    check(w.savePath(path),"save the lit fixture");
    planner->setChecked(false);QTest::qWait(130);const auto freeOn=grab("04-free");
    d.undo.undo();QTest::qWait(160);const auto freeOff=v->grabFramebuffer();
    check(freeOff==freeOn,"Free mode retains fixed studio lighting");
    d.undo.redo();planner->setChecked(true);QTest::qWait(160);
    check(d.lightState(id)==true && v->grabFramebuffer()==lit,"Redo and returning to Planner restore the exact lit frame");
    w.setViewMode(ViewMode::Rendered);QTest::qWait(130);
    const auto rendered=grab("05-scene-on");
    toggle();check(d.lightState(id)==false,"the second Alt-click turns the fixture off");
    check(probe(rendered,table).x()>probe(grab("06-scene-off"),table).x()+25,"Rendered keeps local lighting");
    w.setViewMode(ViewMode::MaterialPreview);QTest::qWait(130);
    check(v->grabFramebuffer()==unlit,"switching off restores the original material");
    install(light(red,{}));
    const auto point=grab("07-point-only");
    check(probe(point,cap)==probe(unlit,cap) && probe(point,table)==probe(lit,table) &&
          probe(point,pedestal)==probe(lit,pedestal),
          "legacy source still casts light, and adding a cap mask never makes the shared pedestal glow");
    auto region=mask;
    region.remove("materialOccurrence");
    region["min"]=QJsonArray{0,.57,0};region["max"]=QJsonArray{1,1,1};
    install(light(red,region));
    const auto boxed=grab({});
    check(probe(boxed,cap)==probe(lit,cap) && probe(boxed,pedestal)==probe(point,pedestal),
          "an equivalent local box also isolates the cap");
    auto absent=mask;absent["material"]="No such finish";
    install(light(red,absent));
    check(grab({})==point,"a missing named material does not turn the whole model emissive");
    install(light("#8CBFFF",{}));
    const auto cool=probe(grab("08-cool"),table)-probe(unlit,table);
    install(light("#FFFFFF",{}));
    const auto white=probe(grab("09-neutral"),table)-probe(unlit,table);
    check(cool.z()>cool.x() && cool.z()>15 && white.x()>cool.x() && white.y()>cool.y() && white.z()==cool.z(),
          "cool and neutral sources do not inherit their housing colour");
    auto lacquer=mask;lacquer["color"]=red;
    install(light("#FFFFFF",lacquer));
    const auto split=grab("10-warm-cap-neutral-beam");
    check(probe(split,cap)==probe(lit,cap) && probe(split,table)==probe(unlit,table)+white,
          "the shade can glow warm while the source projects neutral light");
#if defined(Q_OS_LINUX)
    {
        // Never open the user's model shelf for this regression.
        QTemporaryDir shelf;
        const auto dataHome=qgetenv("XDG_DATA_HOME");
        const auto restore=qScopeGuard([&]{
            if(dataHome.isNull())qunsetenv("XDG_DATA_HOME");
            else qputenv("XDG_DATA_HOME",dataHome);
        });
        check(shelf.isValid() && qputenv("XDG_DATA_HOME",shelf.path().toUtf8()) &&
              studio::Model::manifestPath().startsWith(shelf.path()+"/"),"isolated test model shelf");
        const auto pack=read(light(red,mask));
        if(!pack)throw std::runtime_error("Load shared finish");
        auto fixture=pack->assets.first();
        for(int pass=0;pass<2;++pass){
            QFile file(fixture.file);
            if(!file.open(QIODevice::ReadOnly))throw std::runtime_error("Read lamp GLB");
            const auto model=studio::Model::open(fixture,file.readAll(),pass!=0,error);
            if(!model)throw std::runtime_error("Open lamp in model studio");
            const auto copy=model->saveCopy("Desk light","Lighting",{},error);
            if(!copy)throw std::runtime_error("Save lamp from model studio");
            fixture=copy.value();
            const auto prepared=prepareLibraryAsset(d,fixture,error);
            if(!prepared || !d.replaceFurniture(*prepared,&error,id))throw std::runtime_error("Place personal lamp");
            const auto again=grab({});
            check(probe(again,cap)==probe(lit,cap) && probe(again,pedestal)==probe(point,pedestal),
                  "saving an editable copy does not merge the shade with a lacquered stand");
        }
    }
#endif
    install({});
    check(!d.lightState(id).has_value() && grab({})==unlit,"plain red furniture has no implicit light");
    install(light(red,mask,false));
    check(d.toggleMotion(id) && d.data()["objects"]==scene["objects"],"new library instance matches the saved one");
    const auto withFixture=d.data();
    check(w.savePath(path) && w.openPath(path) && d.data()==withFixture && d.lightState(id)==true,
          "library diffuser and switch state survive save and reopen");
}

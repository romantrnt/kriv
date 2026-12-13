// SPDX-License-Identifier: MIT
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
    auto *walls=w.findChild<QComboBox *>("wall-visibility"),*rooms=w.findChild<QComboBox *>("focus-room");
    auto frame=[&](const char *name){QTest::qWait(200);check(w.grab().save(out.filePath(name)),"captured editor wall mode");};
    const auto before=d.data();const int history=d.undo.index();
    auto scene=[&](){
        const auto path=out.filePath("visibility.glb");check(v->exportBlender(path,&error),"export intact GLB");
        QFile file(path);check(file.open(QIODevice::ReadOnly),"GLB readable");return file.readAll();
    };
    const auto intact=scene();
    check(walls && walls->isVisible() && rooms && rooms->count()==4,"3D header and three separate rooms with door closed for analysis only");
    const auto byAngle=v->grabFramebuffer();
    QTest::keyClick(walls,Qt::Key_Down);frame("walls-all.png");const auto all=v->grabFramebuffer();
    check(v->wallMode()==Viewport::AllWalls && all!=byAngle && scene()==intact,"All walls differs from By angle, same GLB");
    QTest::keyClick(walls,Qt::Key_Down);QTest::qWait(150);
    const auto old=v->sectionOffset();
    auto pt=v->sectionHandle().toPoint();
    QTest::mousePress(v,Qt::LeftButton,{},pt);QTest::mouseMove(v,pt+QPoint(36,0),30);
    QTest::mouseRelease(v,Qt::LeftButton,{},pt+QPoint(36,0));frame("walls-section.png");
    check(v->wallMode()==Viewport::Section && std::abs(v->sectionOffset()-old)>.01,"in-view section grip drags the existing clip plane");
    auto *flip=w.findChild<QToolButton *>("cut-flip"),*reset=w.findChild<QToolButton *>("cut-reset");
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
    for(int i=1;i<rooms->count();++i) {
        QTest::keyClick(rooms,Qt::Key_Down);QTest::qWait(100);
        if(v->wallOmitted(6) && v->wallOmitted(7))left=i;
        if(!v->wallOmitted(6) && !v->wallOmitted(7))right=i;
        check(!v->wallOmitted(5),"far wall never vanishes while looking from +X");
    }
    check(left>0 && right>0,"focus switches near and far rooms across corridor");
    QTest::keyClick(rooms,Qt::Key_Home);
    for(int i=0;i<left;++i)QTest::keyClick(rooms,Qt::Key_Down);
    v->isometricView();v->orbitBy({-30,12});frame("walls-focus.png");
    check(!v->wallOmitted(5) && !v->wallOmitted(0),"orbit preserves both far boundaries");
    v->axisView(0,-1);QTest::qWait(160);
    check(!v->wallOmitted(6) && !v->wallOmitted(7) && v->wallOmitted(5),"orbit to the opposite side restores the partitions");
    auto *eye=w.findChild<QToolButton *>("eye-wall-6");check(eye,"wall visibility button available");
    eye->click();check(v->manuallyHidden(6),"one partition hidden independently");
    QTest::keyClick(walls,Qt::Key_Down);QTest::qWait(100);
    check(!v->wallOmitted(6) && !v->wallOmitted(5),"All walls restores focused and manually hidden geometry");
    w.setViewMode(ViewMode::Plan);
    check(d.data()==before && d.undo.index()==history && !walls->isVisible(),"drawing, data, undo untouched by every wall mode");
}

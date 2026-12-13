// SPDX-License-Identifier: MIT
static void exerciseMotion(Window &w,const QDir &out){
    auto check=[](bool ok,const char *msg){if(!ok)throw std::runtime_error(msg);qInfo()<<"PASS"<<msg;};
    check(qEnvironmentVariableIsSet("GITHUB_ACTIONS") && QApplication::platformName()=="xcb","isolated X11 runner required for popup captures");
    auto *v=w.viewport();auto &d=w.document();
    auto frame=[&](QString name){QTest::qWait(185);check(w.grab().save(out.filePath(name+".png")),"captured native editor");};
    w.showWelcome();QTest::qWait(270);
    auto *welcome=w.findChild<QDialog *>("welcome");
    check(welcome && welcome->isVisible(),"welcome appears over the initial document");
    auto *screen=w.screen();
    const auto full=screen->grabWindow(0,w.mapToGlobal(QPoint(0,0)).x(),w.mapToGlobal(QPoint(0,0)).y(),w.width(),w.height());
    check(!full.isNull() && full.save(out.filePath("welcome.png")),"native app and greeting captured");
    QTest::keyClick(welcome,Qt::Key_Escape);QTest::qWait(100);
    check(!w.findChild<QDialog *>("welcome"),"escape closes welcome");
    w.activateWindow();w.raise();w.setViewMode(ViewMode::Rendered);
    auto *policy=w.findChild<QAction *>("placement-policy");
    auto *pointer=w.findChild<QAction *>("tool-move-object");pointer->trigger();
    auto *light=w.findChild<QAction *>("window-light");
    if(!light->isChecked())light->trigger();
    auto *library=w.findChild<QListWidget *>("catalog-list");library->setCurrentRow(2);
    d.select("demo-2");const auto before=d.data();
    auto *props=w.findChild<QTabWidget *>("properties-tabs");props->setCurrentIndex(1);
    const auto originalSelection=d.selection();
    const int history=d.undo.index();
    auto swap=[&](Qt::Key key){QTest::keyClick(QApplication::focusWidget()?QApplication::focusWidget():&w,key,Qt::AltModifier);QTest::qWait(110);};
    auto *query=w.findChild<QLineEdit *>("catalog-search");
    query->setFocus();QTest::qWait(50);const bool wasPlanner=policy->isChecked();
    swap(Qt::Key_2);check(policy->isChecked()==wasPlanner,"library search keeps typing focus");
    w.setViewMode(ViewMode::Solid);
    swap(Qt::Key_3);check(w.viewMode()==ViewMode::Rendered,"compare opens scene lighting");
    swap(Qt::Key_3);check(w.viewMode()==ViewMode::Solid,"compare restores solid");
    swap(Qt::Key_1);check(w.viewMode()==ViewMode::Plan,"swap opens plan");
    swap(Qt::Key_1);check(w.viewMode()==ViewMode::Solid,"swap restores last 3D view");
    swap(Qt::Key_2);check(policy->isChecked()!=wasPlanner,"swap changes placement in place");
    swap(Qt::Key_2);check(policy->isChecked()==wasPlanner,"second swap restores placement");
    auto *section=w.findChild<QAction *>("section-plane");section->trigger();QTest::qWait(120);
    swap(Qt::Key_4);check(v->wallMode()==Viewport::Section && !v->sectionHandlesVisible(),"hide handles only");
    swap(Qt::Key_4);check(v->sectionHandlesVisible(),"restore handles");
    section->trigger();w.setViewMode(ViewMode::Rendered);
    check(d.data()==before && d.selection()==originalSelection && d.undo.index()==history,"quick switches preserve scene, selection and history");
    auto gesture=[&](Qt::MouseButton button,Qt::KeyboardModifiers mods,QPoint from,QPoint to){
        QTest::mousePress(v,button,mods,from);
        QMouseEvent drag(QEvent::MouseMove,to,v->mapToGlobal(to),Qt::NoButton,button,mods);
        QApplication::sendEvent(v,&drag);QTest::qWait(65);
        QTest::mouseRelease(v,button,mods,to);QTest::qWait(105);
    };
    for(bool planner:{false,true}){
        policy->setChecked(planner);v->fit();v->isometricView();QTest::qWait(180);
        const auto from=v->rect().center();
        const auto eye=v->cameraPosition(),dir=v->viewDirection();
        gesture(Qt::MiddleButton,{},from,from+QPoint(60,18));
        const auto orbit=v->viewDirection(),here=v->cameraPosition();
        check((dir-orbit).length()>.01 && eye!=here,"middle drag orbits");
        gesture(Qt::MiddleButton,Qt::ShiftModifier,from,from+QPoint(48,14));
        const auto pan=v->cameraPosition();
        check(pan!=here && (orbit-v->viewDirection()).length()<.001,"Shift middle drag pans without orbit");
        QWheelEvent wheel(from,v->mapToGlobal(from),{},QPoint(0,120),Qt::NoButton,{},Qt::ScrollUpdate,false);
        QApplication::sendEvent(v,&wheel);QTest::qWait(160);
        check(pan!=v->cameraPosition() && d.data()==before,"wheel zoom leaves project intact");
    }
    policy->setChecked(false);v->fit();v->isometricView();QTest::qWait(240);
    auto *menu=w.findChild<QMenu *>("view-commands");
    check(menu && menu->actions().contains(w.libraryDock()->toggleViewAction()),"View uses the real dock toggle");
    auto *toggle=w.libraryDock()->toggleViewAction();
    toggle->trigger();check(w.libraryDock()->isHidden()&&!toggle->isChecked(),"one View click hides library");
    toggle->trigger();check(!w.libraryDock()->isHidden()&&toggle->isChecked(),"same click restores library");
    QTest::qWait(230);
    frame("free");
    auto point=[&]{auto o=d.selectedObject();return QVector3D(o["x"].toDouble(),o["y"].toDouble()+o["h"].toDouble()*.5,o["z"].toDouble());};
    const auto chair=point();
    const auto center=v->project(chair).toPoint();
    auto context=[&](QPoint p,bool item){
        QTest::mouseClick(v,Qt::RightButton,{},p);QTest::qWait(155);
        auto *popup=qobject_cast<QMenu *>(QApplication::activePopupWidget());
        check(popup && popup->objectName()=="viewport-context" && popup->actions().contains(w.findChild<QAction *>(item?"exact-transform":"frame-room")),"short right-click has contextual actions");
        if(item)screen->grabWindow(0,w.mapToGlobal(QPoint(0,0)).x(),w.mapToGlobal(QPoint(0,0)).y(),w.width(),w.height()).save(out.filePath("context.png"));
        QTest::keyClick(popup,Qt::Key_Escape);QTest::qWait(120);
    };
    context(center,true);context({12,v->height()-20},false);
    d.select("demo-2");v->startMove(0);QTest::mouseClick(v,Qt::RightButton,{},center);
    check(!QApplication::activePopupWidget() && !v->holdingItem(),"right-click cancels without menu");
    const QString keys="xyz";
    for(int k=0;k<6;++k){
        auto dir=[&](int i){
            auto q=chair;q[i]+=.1f;auto p=v->project(q)-v->project(chair);
            return p/QLineF(QPointF(),p).length();
        };
        const auto normal=k%3;
        auto delta=dir(normal);
        if(k>=3)delta=dir((k+1)%3)+dir((k+2)%3);
        delta/=QLineF(QPointF(),delta).length();
        const auto grab=(v->project(chair)+delta*(k<3?87.:36.)).toPoint();
        const auto dest=grab+(delta*36).toPoint();
        const auto was=d.selectedObject();auto idx=d.undo.index();
        gesture(Qt::LeftButton,{},grab,dest);
        const auto now=d.selectedObject();
        qInfo()<<"Free handle"<<k<<grab<<dest<<now["x"]<<now["y"]<<now["z"];
        check(was["id"]==now["id"] && d.undo.index()==idx+1,"one handle gesture is one edit");
        for(int i=0;i<3;++i){
            const auto key=keys.mid(i,1);
            check((was[key]!=now[key])==((i==normal)==(k<3)),"only requested coordinates changed");
        }
        d.undo.undo();QTest::qWait(80);check(before==d.data(),"handle undo restores all objects");
        d.select("demo-2");
    }
    policy->setChecked(true);frame("planner");
    auto *preset=w.findChild<QComboBox *>("light-preset");
    props->setCurrentIndex(2);
    for(int i:{1,2,0}){
        preset->setCurrentIndex(i);QTest::qWait(120);
        check(d.room()["lighting"].toInt()==i,"scene mood has the expected preset");
        frame(i==0?"day":i==1?"overcast":"evening");
    }
}

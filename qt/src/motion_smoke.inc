// SPDX-License-Identifier: MIT
static void exerciseMotion(Window &w,const QDir &out){
    auto check=[](bool ok,const char *msg){if(!ok)throw std::runtime_error(msg);qInfo()<<"PASS"<<msg;};
    check(qEnvironmentVariableIsSet("GITHUB_ACTIONS") && QApplication::platformName()=="xcb","isolated X11 runner required for popup captures");
    auto *v=w.viewport();auto &d=w.document();
    auto frame=[&](QString name){QTest::qWait(185);check(w.grab().save(out.filePath(name+".png")),"captured native editor");};
    w.activateWindow();w.raise();
    check(QTest::qWaitForWindowActive(&w,1800),"editor active after isolated appearance processes");
    w.showWelcome();QTest::qWait(270);
    auto *welcome=w.findChild<QWidget *>("welcome");
    check(welcome && welcome->isVisible() && !welcome->isWindow() && welcome->window()==&w &&
          !QApplication::activePopupWidget() && !QApplication::activeModalWidget(),
          "welcome is part of the editor, not a second window or popup");
    auto *first=welcome->findChild<QToolButton *>("welcome-arrange");
    auto *second=welcome->findChild<QToolButton *>("welcome-new");
    check(first && second && first->hasFocus(),"keyboard starts on Arrange furniture");
    QTest::keyClick(first,Qt::Key_Tab);
    check(second->hasFocus(),"Tab reaches Start drawing");
    QTest::keyClick(second,Qt::Key_Escape);QTest::qWait(100);
    check(!w.findChild<QWidget *>("welcome") && w.plan()->hasFocus(),"Escape returns to the initial plan");
    const auto original=d.data();
    const auto originalItem=d.selection();
    const auto originalHistory=d.undo.index();
    const auto origin=w.plan()->fromWorld({0,0});
    w.showWelcome();QTest::qWait(100);
    frame("welcome");
    auto *screen=w.screen();
    // Go through hit-testing, as opposed to calling a button/slot directly.
    QTest::mouseClick(w.windowHandle(),Qt::LeftButton,{},w.menuBar()->actionGeometry(w.menuBar()->actions().first()).center());
    QTest::qWait(100);
    check(!w.findChild<QWidget *>("welcome") && !QApplication::activePopupWidget() &&
          w.plan()->hasFocus() && d.data()==original && d.selection()==originalItem &&
          d.undo.index()==originalHistory && w.plan()->fromWorld({0,0})==origin,
          "outside click dismisses once without opening menus or changing the plan");
    w.activateWindow();w.raise();
    w.setViewMode(ViewMode::Plan);frame("01-planning");
    w.setViewMode(ViewMode::Rendered);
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
    frame(policy->isChecked()?"03-planner-3d":"02-free-3d");
    swap(Qt::Key_2);check(policy->isChecked()!=wasPlanner,"swap changes placement in place");
    frame(policy->isChecked()?"03-planner-3d":"02-free-3d");
    swap(Qt::Key_2);check(policy->isChecked()==wasPlanner,"second swap restores placement");
    auto *section=w.findChild<QAction *>("section-plane");section->trigger();QTest::qWait(120);
    swap(Qt::Key_4);check(v->wallMode()==Viewport::Section && !v->sectionHandlesVisible(),"hide handles only");
    swap(Qt::Key_4);check(v->sectionHandlesVisible(),"restore handles");
    const double cutOffset=v->sectionOffset()+0.15;
    v->shiftSection(cutOffset);
    swap(Qt::Key_4);
    check(!v->sectionHandlesVisible(),"hide handles to place furniture behind the fixed cut");
    w.setViewMode(ViewMode::Plan);section->trigger();
    check(w.viewMode()==ViewMode::Plan && v->wallMode()!=Viewport::Section && !section->isChecked(),
          "closing an active cut in Plan neither opens 3D nor leaves the menu checked");
    section->trigger();
    check(w.viewMode()!=ViewMode::Plan && v->wallMode()==Viewport::Section && section->isChecked() &&
          !v->sectionHandlesVisible() && std::abs(v->sectionOffset()-cutOffset)<1e-8,
          "reopening the cut preserves offset and hidden handles");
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
    auto *mainView=w.findChild<QMenu *>("main-view-commands");
    check(mainView && mainView->actions().contains(toggle) && !toggle->isIconVisibleInMenu() &&
          toggle->isChecked() && !toggle->icon().isNull(),"shared panel state leaves its icon on the toolbar and check mark in View");
    auto *viewButton=w.findChild<QToolButton *>("view-menu-button");
    check(viewButton && viewButton->isVisible(),"View remains on the editor header");
    const auto clickLibrary=[&]{
        menu->popup(viewButton->mapToGlobal(QPoint(0,viewButton->height())));QTest::qWait(125);
        const auto pos=menu->actionGeometry(toggle).center();
        check(menu->actionAt(pos)==toggle,"library entry under pointer");
        QTest::mouseClick(menu,Qt::LeftButton,{},pos);QTest::qWait(135);
    };
    clickLibrary();check(w.libraryDock()->isHidden()&&!toggle->isChecked(),"one View click hides library");
    clickLibrary();check(!w.libraryDock()->isHidden()&&toggle->isChecked(),"same click restores library");
    QTest::qWait(230);
    query->clear();library->setCurrentRow(2);v->setFocus();QTest::qWait(120);
    frame("free");
    auto *x=w.findChild<QDoubleSpinBox *>("item-transform-x");
    auto *z=w.findChild<QDoubleSpinBox *>("item-transform-z");
    auto *y=w.findChild<QDoubleSpinBox *>("item-transform-y");
    auto *disclosure=w.findChild<QToolButton *>("item-transform-section");
    check(x && z && y && disclosure && x->isVisible(),"transform stack available");
    check(x->geometry().right()==z->geometry().right() && z->geometry().right()==y->geometry().right() &&
          z->y()-x->geometry().bottom()<=2 && y->y()-z->geometry().bottom()<=2,"position fields share one compact column");
    x->setFocus();QTest::qWait(100);
    check(x->hasFocus(),"exact position has keyboard focus");
    frame("position");
    disclosure->click();QTest::qWait(90);
    check(!x->isVisible(),"fold hides its values");disclosure->click();QTest::qWait(90);
    check(x->isVisible() && d.data()==before,"restoring fold preserves values");
    menu->popup(viewButton->mapToGlobal(QPoint(0,viewButton->height())));QTest::qWait(125);
    QAction *navigation=nullptr;
    for(auto *a:menu->actions())if(a->menu()){navigation=a;break;}
    check(navigation && !menu->mask().isEmpty(),"shaped View popup with navigation");
    menu->setActiveAction(navigation);
    QTest::keyClick(menu,Qt::Key_Right);QTest::qWait(275);
    check(navigation->menu()->isVisible(),"open Navigation from View by keyboard");
    const auto grabMenu=[&](QString path){
        QTest::qWait(150);
        check(screen->grabWindow(0,w.mapToGlobal(QPoint(0,0)).x(),w.mapToGlobal(QPoint(0,0)).y(),w.width(),w.height()).save(out.filePath(path+".png")),"captured menu and inspector");
    };
    grabMenu("navigation");
    navigation->menu()->close();menu->close();v->setFocus();QTest::qWait(120);
    check(!QApplication::activePopupWidget() && d.data()==before && d.undo.index()==history,"return to viewport without any edit");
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
    auto *scrub=w.findChild<QLabel *>("scrub-item-transform-x");
    check(scrub && scrub->isVisible() && scrub->buddy()==x,"scrub handle linked to X editor");
    const auto from=scrub->rect().center(),to=from+QPoint(15,0);
    const auto start=x->value();
    for(bool cancel:{true,false}) {
        QTest::mousePress(scrub,Qt::LeftButton,{},from);
        QMouseEvent drag(QEvent::MouseMove,to,scrub->mapToGlobal(to),Qt::NoButton,Qt::LeftButton,{});
        QApplication::sendEvent(scrub,&drag);
        check(x->value()>start && d.data()==before,"scrub previews the field without committing motion");
        if(cancel)QTest::keyClick(scrub,Qt::Key_Escape);
        QTest::mouseRelease(scrub,Qt::LeftButton,{},to);
        if(!cancel) {
            check(x->value()>start && d.undo.index()==history+1,"release commits one coordinate edit");
            d.undo.undo();d.select("demo-2");
        }
        check(x->value()==start && d.data()==before && d.undo.index()==history,"Esc or undo restores the coordinate");
    }
    policy->setChecked(true);v->setFocus();frame("planner");
    {
        const auto fullSize=w.size();
        auto *head=w.findChild<QWidget *>("editor-header-group");
        auto *shade=w.findChild<QToolButton *>("viewport-shading-settings");
        auto *mode=w.findChild<QComboBox *>("placement-mode");
        auto *walls=w.findChild<QComboBox *>("wall-visibility");
        auto *strip=v->findChild<QFrame *>("planner-actions");
        auto *exact=v->findChild<QToolButton *>("direct-exact-transform");
        auto *bar=v->findChild<QFrame *>("wall-view-controls");
        auto usable=[head](QWidget *control){return control && control->isVisible()
            && control->window()->rect().contains(control->mapTo(control->window(),control->rect().center()))
            && (control->objectName()=="placement-mode"
                ?head->rect().contains(control->mapTo(head,control->rect().center()))
                :control->visibleRegion().contains(control->rect().center()));};
        const int rowHeight=head->height(),menuHeight=w.menuBar()->height();
        auto observe=[&](const char *name) {
            frame(name);
            check(head && usable(shade) && usable(viewButton) && usable(mode) && usable(walls)
                  && strip && strip->isVisible() && usable(exact),"header, wall mode and exact input remain reachable");
            auto center=[head](QWidget *q){return q->mapTo(head,q->rect().center()).y();};
            if(auto *label=w.findChild<QLabel *>("selected-dimensions");label && label->isVisible())
                check(label->height()>=label->heightForWidth(label->width()),
                      "the dimension label keeps every wrapped line at this width");
            qInfo()<<"Header at"<<w.size()<<head->size()<<center(viewButton)<<center(mode)<<center(shade);
            check(qAbs(center(mode)-center(shade))<7 && qAbs(center(walls)-center(shade))<7,
                  "shading never occupies an orphan row");
            check(qAbs(center(viewButton)-center(shade))<7 && head->height()==rowHeight &&
                  w.menuBar()->height()==menuHeight,"View, placement and shading on a single stable row");
            for(auto *button:w.findChildren<QToolButton *>())if(button->isVisible() &&
                  (head->isAncestorOf(button)||w.menuBar()->isAncestorOf(button)))
                check(!button->objectName().contains("_ext_button"),"no overflow button above the room");
            for(auto *a:w.menuBar()->actions())if(a->isVisible())
                check(w.menuBar()->actionGeometry(a).right()<w.menuBar()->cornerWidget(Qt::TopRightCorner)->x(),
                      "all menu names remain beside the workspace controls");
        };
        w.resize(1260,820);QTest::qWait(230);observe("header-1260");
        check(bar && !bar->isVisible(),"angle mode has no floating focus selector");
        section->trigger();v->showSectionHandles(true);QTest::qWait(160);
        observe("header-1260-section");
        check(v->wallMode()==Viewport::Section && bar->isVisible(),"section tools only while cutting");
        v->showSectionHandles(false);section->trigger();
        w.resize(980,720);QTest::qWait(230);observe("header-narrow");
        w.resize(816,680);QTest::qWait(230);observe("header-minimum");
        check(w.width()==816 && w.height()==680,"compact native editor fits 816 by 680 without widening");
        {
            auto *rail=props->tabBar();
            check(rail && rail->count()==3 && rail->currentIndex()==1 && rail->isTabVisible(2),
                  "the three inspector tabs are present with Item selected");
            const auto last=rail->tabRect(2);
            const auto corner=rail->mapTo(&w,last.bottomLeft());
            auto inspectEdge=[&]{
                // Read actual composited pixels, not the tab's opaque pixmap.
                // The outside pixel belongs to the same gutter as the row below.
                const auto shot=w.grab().toImage();
                check(rail->mapTo(&w,rail->tabRect(2).bottomLeft())==corner,
                      "inspector context changes keep the rail in place");
                if(shot.devicePixelRatio()!=1.)return;
                const auto shadeAt=[&](int dx,int dy){return qGray(shot.pixel(corner+QPoint(dx,dy)));};
                const auto gutter=shadeAt(0,3),face=shadeAt(8,0);
                check(qAbs(shadeAt(0,0)-gutter)<3 && qAbs(face-gutter)>5,
                      "outer light tab corner returns to the surrounding editor surface");
                bool blended=false;
                for(int dx=0;dx<=8;++dx){
                    const auto tone=shadeAt(dx,0);
                    check(tone>=qMin(gutter,face)-1 && tone<=qMax(gutter,face)+1,
                          "inspector corner has no second background outside the curve");
                    if(qAbs(tone-face)>1 && qAbs(tone-gutter)>1)blended=true;
                }
                check(blended,"exposed inspector end has an antialiased edge");
            };
            inspectEdge();
            QTest::mouseMove(rail,last.center());frame("inspector-light-hover");inspectEdge();
            QTest::mouseClick(rail,Qt::LeftButton,{},last.center());
            QTest::mouseMove(v,v->rect().center());v->setFocus();
            frame("inspector-light-selected");
            check(rail->currentIndex()==2,"light tab remains an interactive target");inspectEdge();
            QTest::mouseClick(rail,Qt::LeftButton,{},rail->tabRect(1).center());
            QTest::mouseMove(v,v->rect().center());v->setFocus();QTest::qWait(140);
            check(rail->currentIndex()==1 && d.selection()==originalSelection && d.data()==before,
                  "returning to Item keeps the selected object and the room intact");
        }
        w.resize(620,680);QTest::qWait(130);
        check(w.width()<=816 && usable(shade) && usable(exact),"clamping to the minimum keeps tools available");
        for(int width:{1080,1210,1160,980,1280}){
            w.resize(width,780);QTest::qWait(90);
            check(head->height()==rowHeight && w.menuBar()->height()==menuHeight &&
                  usable(viewButton) && usable(mode) && usable(shade),"resizing either way never changes the header height");
        }
        w.resize(1260,820);QTest::qWait(190);
        const auto camera=v->cameraView();const auto eye=v->cameraPosition();
        const auto lens=v->photoCamera();const auto selection=d.selection();const auto modeBefore=w.viewMode();
        const int baseline=d.undo.index();const auto untouched=d.data();
        v->setFocus();QTest::keyClick(v,Qt::Key_F12);QTest::qWait(450);
        auto *photo=w.findChild<FinalRenderDialog *>("final-render-dialog");
        check(photo && photo->isVisible() && !photo->isWindow() && !photo->isModal() && photo->window()==&w,
              "F12 is a page of this editor, not a modal window");
        auto *preview=photo->findChild<QLabel *>("render-preview");
        auto *time=photo->findChild<QComboBox *>("photo-time");
        auto *advanced=photo->findChild<QToolButton *>("render-advanced-toggle");
        auto *reset=photo->findChild<QToolButton *>("photo-reset");
        auto *save=photo->findChild<QPushButton *>("save-quick-photo");
        check(preview && time && advanced && reset && save && save->isEnabled()
              && !preview->pixmap().isNull() && v->cameraView()==camera && v->cameraPosition()==eye,
              "opening frame is the existing camera before a CPU render");
        frame("photo-entry");
        time->setCurrentIndex(1);QTest::qWait(300);
        auto *pinA=photo->findChild<QPushButton *>("photo-pin-a");
        auto *compareAB=photo->findChild<QPushButton *>("photo-compare-ab");
        auto *clearA=photo->findChild<QPushButton *>("photo-clear-a");
        check(pinA && compareAB && clearA && pinA->isEnabled() && !compareAB->isEnabled(),
              "the real Quick frame is ready to pin");
        const auto day=preview->pixmap().toImage();
        auto *output=photo->findChild<QLineEdit *>("render-output");
        check(output && time->mapTo(photo,QPoint{}).y()<output->mapTo(photo,QPoint{}).y(),
              "Quick composition controls precede the visible output path");
        QTest::mouseClick(pinA,Qt::LeftButton);QTest::qWait(100);
        check(compareAB->isChecked(),"pinning the Quick reference enters comparison, no second click");
        time->setCurrentIndex(3);QTest::qWait(300);
        const auto splitImage=preview->pixmap().toImage();
        const auto comparedPath=out.filePath("photo-ab-export.png");
        QString compareError;
        check(photo->savePreview(comparedPath,&compareError),"export the clean current frame while comparing");
        frame("photo-ab");
        w.resize(980,720);QTest::qWait(175);
        check(compareAB->isChecked() && time->isVisible() && output->isVisible(),"Quick comparison and output are reachable at 980");
        frame("photo-ab-narrow");
        w.resize(1260,820);QTest::qWait(175);
        QTest::mouseClick(compareAB,Qt::LeftButton);QTest::qWait(80);
        const auto eveningPath=out.filePath("photo-ab-full-b.png");
        check(!compareAB->isChecked() && photo->savePreview(eveningPath,&compareError) &&
              !QImage(comparedPath).isNull() && QImage(comparedPath)==QImage(eveningPath),
              "export in comparison is pixel-identical to B in normal Preview, with no split or labels");
        const auto dusk=preview->pixmap().toImage();
        const auto sample=[](const QImage &image){return image.scaled(32,24,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);};
        const auto am=sample(day),pm=sample(dusk),split=sample(splitImage);
        int distinct=0,different=0;
        const auto error=[](QColor a,QColor b){return qAbs(a.red()-b.red())+qAbs(a.green()-b.green())+qAbs(a.blue()-b.blue());};
        int ownLeft=0,otherLeft=0,ownRight=0,otherRight=0;
        if(!am.isNull() && !pm.isNull() && !split.isNull())for(int y=4;y<21;++y)for(int x=4;x<28;++x) {
            distinct+=am.pixel(x,y)!=am.pixel(0,0);
            different+=am.pixel(x,y)!=pm.pixel(x,y);
            if(x<14){ownLeft+=error(split.pixelColor(x,y),am.pixelColor(x,y));otherLeft+=error(split.pixelColor(x,y),pm.pixelColor(x,y));}
            if(x>17){ownRight+=error(split.pixelColor(x,y),pm.pixelColor(x,y));otherRight+=error(split.pixelColor(x,y),am.pixelColor(x,y));}
        }
        check(distinct>15 && different>15 && ownLeft<otherLeft && ownRight<otherRight &&
              v->cameraView()==camera && v->cameraPosition()==eye &&
              d.data()==untouched && d.undo.index()==baseline && d.selection()==selection,
              "the real viewport split displays pinned daylight at left, evening at right, without changing camera or project");
        QTest::mouseClick(clearA,Qt::LeftButton);QTest::qWait(80);
        check(!compareAB->isEnabled()&&!clearA->isEnabled()&&pinA->isEnabled(),"Clear A returns to the simple Quick path");
        QTest::mouseClick(advanced,Qt::LeftButton);QTest::qWait(130);
        const auto at=preview->rect().center();
        QTest::mousePress(preview,Qt::LeftButton,{},at);
        QTest::mouseMove(preview,at+QPoint(24,6),40);
        QTest::mouseRelease(preview,Qt::LeftButton,{},at+QPoint(24,6));
        QTest::qWait(220);
        check(v->cameraView()!=camera && photo->findChild<QSpinBox *>("render-samples")->isVisible(),
              "aim photo directly with advanced parameters in the same workspace");
        frame("photo-manual");
        QString photoError;
        const auto quick=out.filePath("photo-quick.png");
        check(photo->savePreview(quick,&photoError) && !QImage(quick).isNull() &&
              !photo->savePreview(out.filePath("not-an-image.kriv"),&photoError) &&
              !QFile::exists(out.filePath("not-an-image.kriv")),"save viewport as a separate PNG; never replace a project");
        auto *saveCamera=photo->findChild<QPushButton *>("photo-save-camera");
        auto *useCamera=photo->findChild<QPushButton *>("photo-use-camera");
        check(saveCamera && useCamera && saveCamera->isEnabled() &&
              useCamera->isEnabled()==untouched.contains("photoView"),"project camera commands are available in Photo");
        const auto targeted=v->cameraView();
        QTest::mouseClick(saveCamera,Qt::LeftButton);QTest::qWait(130);
        check(useCamera->isEnabled() && d.undo.index()==baseline+1 && d.selection()==selection &&
              d.data()["objects"]==untouched["objects"] && d.room()==untouched["room"].toObject(),
              "Save camera writes one undo step without storing the photo light or changing geometry");
        QTemporaryDir cameraDir;Document reopened;
        const auto savedPath=cameraDir.filePath("camera.kriv");
        check(cameraDir.isValid() && reopened.recover(d.recoverySnapshot(),&photoError) &&
              reopened.save(savedPath,&photoError) && reopened.load(savedPath,&photoError) && reopened.data()==d.data(),
              "the project camera round-trips through a separate Kriv file");
        QTest::mouseClick(reset,Qt::LeftButton);QTest::qWait(180);
        check(v->cameraView()==camera,"reset photo framing without moving the user's eye");
        QTest::mouseClick(useCamera,Qt::LeftButton);QTest::qWait(240);
        const auto recalled=cameraDir.filePath("recalled.png");
        check(v->cameraView()==targeted && photo->savePreview(recalled,&photoError) &&
              QImage(recalled)==QImage(quick) && d.undo.index()==baseline+1,
              "saved pose reproduces the original pixels, independent of label and panel dimensions");
        d.undo.undo();QTest::qWait(100);
        check(d.data()==untouched && useCamera->isEnabled()==untouched.contains("photoView"),
              "one undo restores the original camera slot and document version");
        QTest::mouseClick(reset,Qt::LeftButton);QTest::qWait(180);
        // Record an actual named preset, then import an independent JSON
        // derivative via the same dialog used by the Photo workspace.
        auto *presets=photo->findChild<QPushButton *>("render-presets");
        auto *fov=photo->findChild<QDoubleSpinBox *>("photo-fov");
        auto *ceiling=photo->findChild<QCheckBox *>("photo-ceiling");
        auto *grain=photo->findChild<QCheckBox *>("photo-smooth");
        check(presets && fov && ceiling && grain && ceiling->isVisible() && grain->isEnabled(),
              "render profiles and the Window light options are available");
        QTest::keyClick(ceiling,Qt::Key_Space);
        QTest::keyClick(grain,Qt::Key_Space);
        check(ceiling->isChecked() && grain->isChecked(),"set both final-image options before saving");
        QTemporaryDir exchange;
        check(exchange.isValid(),"isolated transfer folder");
        const auto duskPath=exchange.filePath("Evening study.json");
        bool savedNamed=false, exported=false;
        QTimer::singleShot(70,photo,[&]{
            auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if(!dialog)return;
            auto *button=dialog->findChild<QPushButton *>("save-render-preset");
            auto *list=dialog->findChild<QListWidget *>("render-preset-list");
            if(button && list){
                QTimer::singleShot(70,dialog,[]{
                    if(auto *input=qobject_cast<QInputDialog *>(QApplication::activeModalWidget())){
                        input->setTextValue("Dusk");input->accept();
                    }
                });
                QTest::mouseClick(button,Qt::LeftButton);
                savedNamed=list->currentItem() && list->currentItem()->text()=="Dusk";
                exported=savedNamed && choosePresetFile(dialog->findChild<QPushButton *>("export-render-preset"),duskPath);
            }
            dialog->reject();
        });
        presets->click();
        const auto stored=QSettings().value("renderPresets/itemsV1").toList();
        check(savedNamed && !stored.isEmpty() && d.data()==untouched,"named photo preset saved without applying");
        auto preset=QJsonDocument::fromJson(stored.last().toByteArray()).object();
        const auto quality=preset["render"].toObject();
        check(preset["lighting"].toInt()==2 && preset["version"]==2 &&
              quality["interiorCeiling"]==true && quality["reduceGrain"]==true,
              "saved preset includes the photo lighting override, ceiling and grain settings");
        QTest::keyClick(ceiling,Qt::Key_Space);
        QTest::keyClick(grain,Qt::Key_Space);
        QFile exportedFile(duskPath);
        check(exported && exportedFile.open(QIODevice::ReadOnly) &&
              QJsonDocument::fromJson(exportedFile.readAll()).object()==preset,
              "Export through the file chooser matches the saved profile");
        exportedFile.close();
        preset["name"]="Late afternoon";preset["lighting"]=d.room()["lighting"].toInt()==1?0:1;
        auto settings=preset["render"].toObject();settings["fov"]=49.5;settings["samples"]=12;preset["render"]=settings;
        QFile profile(exchange.filePath("afternoon.json"));
        const auto bytes=QJsonDocument(preset).toJson();
        check(exchange.isValid() && profile.open(QIODevice::WriteOnly) && profile.write(bytes)==bytes.size(),"prepare portable preset");
        profile.close();
        bool imported=false;
        QTimer::singleShot(70,photo,[&]{
            auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if(!dialog)return;
            auto *apply=dialog->findChild<QPushButton *>("apply-render-preset");
            auto *list=dialog->findChild<QListWidget *>("render-preset-list");
            imported=list && apply && dropLocalJson(list->viewport(),profile.fileName()) && list->currentItem() &&
                list->currentItem()->text()=="Late afternoon" && d.data()==untouched && apply->isEnabled() &&
                !ceiling->isChecked() && !grain->isChecked();
            imported=imported && dialog->grab().save(out.filePath("preset-drop.png"));
            if(imported)QTest::mouseClick(apply,Qt::LeftButton);else dialog->reject();
        });
        presets->click();QTest::qWait(240);
        check(imported && photo->isVisible() && time->currentIndex()==0 && fov->value()==49.5 &&
              ceiling->isChecked() && grain->isChecked() &&
              d.room()["lighting"]==preset["lighting"] && d.data()["objects"]==untouched["objects"] &&
              v->cameraPosition()==eye && d.selection()==selection && d.undo.index()==baseline+1,
              "drop is inert until Apply, lighting is undoable, camera position and geometry stay put");
        d.undo.undo();QTest::qWait(150);
        check(d.data()==untouched,"one undo reverses imported project lighting");
        w.resize(980,720);QTest::qWait(180);frame("photo-narrow");
        verifyPresetExchange(out,duskPath);
        w.activateWindow();w.raise();QTest::qWait(180);
        photo->findChild<QDoubleSpinBox *>("photo-fov")->setValue(57);QTest::qWait(160);
        auto *back=photo->findChild<QToolButton *>("back-to-editor");
        QTest::mouseClick(back,Qt::LeftButton);QTest::qWait(300);
        check(w.viewMode()==modeBefore && v->isVisible() && v->cameraView()==camera &&
              v->photoCamera().fieldOfView==lens.fieldOfView && d.selection()==selection &&
              d.undo.index()==baseline && d.data()==untouched && usable(exact),
              "leaving Photo restores the editor, lens, camera, selection and history");
        w.resize(fullSize);QTest::qWait(190);
    }
    auto *preset=w.findChild<QComboBox *>("light-preset");
    props->setCurrentIndex(2);
    {
        const auto view=w.viewMode();
        w.setViewMode(ViewMode::Plan);
        auto *open=w.findChild<QToolButton *>("lighting-presets");
        check(open && open->isVisible() && open->isEnabled(),"lighting presets in Properties");
        const auto original=d.data();
        const auto camera=v->cameraView();
        const auto selection=d.selection();
        const auto photos=QSettings().value("renderPresets/itemsV1");
        const int index=d.undo.index();
        QTest::keyClick(preset,preset->currentIndex()==2?Qt::Key_Home:Qt::Key_End);
        const auto saved=d.data();
        auto useShelf=[&](bool store){
            bool ok=false;
            QTimer target;target.setSingleShot(true);
            QObject::connect(&target,&QTimer::timeout,open,[&]{
                auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if(!dialog)return;
                auto *list=dialog->findChild<QListWidget *>("lighting-preset-list");
                auto *act=dialog->findChild<QPushButton *>(store?"save-lighting-preset":"apply-lighting-preset");
                if(list && act && act->isEnabled()){
                    if(store)QTimer::singleShot(80,dialog,[]{
                        if(auto *input=qobject_cast<QInputDialog *>(QApplication::activeModalWidget())){
                            input->setTextValue("Studio");input->accept();
                        }
                    });
                    else list->setCurrentRow(list->count()-1);
                    if(store || d.data()==original)QTest::mouseClick(act,Qt::LeftButton);
                    ok=list->currentItem() && list->currentItem()->text().startsWith("Studio");
                }
                if(dialog->isVisible())dialog->reject();
            });
            target.start(100);
            QTest::mouseClick(open,Qt::LeftButton);
            return ok;
        };
        check(saved!=original && useShelf(true) && d.data()==saved && d.undo.index()==index+1,
            "saving a named lighting profile does not edit the room");
        d.undo.undo();
        check(d.data()==original && useShelf(false) && d.data()==saved && d.undo.index()==index+1 &&
            w.viewMode()==ViewMode::Plan && v->cameraView()==camera && d.selection()==selection &&
            QSettings().value("renderPresets/itemsV1")==photos,"Apply restores only scene lighting, in Plan");
        d.undo.undo();
        check(d.data()==original && d.undo.index()==index,"one Undo restores the room before Apply");
        w.setViewMode(view);
    }
    for(int i:{1,2,0}){
        preset->setCurrentIndex(i);QTest::qWait(120);
        check(d.room()["lighting"].toInt()==i,"scene mood has the expected preset");
        frame(i==0?"day":i==1?"overcast":"evening");
    }
    auto &prefs=UiPreferences::instance();
    const auto theme=prefs.theme();prefs.applyTheme("light");QTest::qWait(220);
    const auto lightPalette=qApp->palette();
    check(lightPalette.highlight().color().saturation()==0 &&
          lightPalette.highlight().color().lightness()-lightPalette.highlightedText().color().lightness()>110,
          "Light keeps neutral high-contrast controls without inheriting a blue selection");
    frame("light-ui");
    prefs.applyTheme(theme);
#include "aperture_smoke.inc"
}

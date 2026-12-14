// SPDX-License-Identifier: MIT
static void exerciseFlyCamera(Window &window,const QDir &out) {
    auto check=[](bool ok,const char *why){if(!ok)throw std::runtime_error(why);qInfo()<<"PASS"<<why;};
    auto *v=window.viewport();
    auto *action=window.findChild<QAction *>("fly-camera");
    auto *viewMenu=window.findChild<QToolButton *>("view-menu-button");
    check(action && action->isCheckable() && viewMenu && viewMenu->menu()->actions().contains(action),
          "Fly camera is a real checkable command in View");
    window.setViewMode(ViewMode::Plan);
    check(!action->isEnabled(),"Fly is disabled in the Plan view");
    window.setViewMode(ViewMode::Solid);
    v->fit();v->isometricView();v->setFocus();QTest::qWait(220);
    auto &document=window.document();
    const auto saved=document.data();
    const auto undo=document.undo.index();
    const auto selection=document.selection();
    const auto eye=v->cameraPosition();
    const auto direction=v->viewDirection();
    QTest::keyClick(v,Qt::Key_F,Qt::ShiftModifier);QTest::qWait(100);
    check(v->flyCameraActive() && action->isChecked(),"Shift+F starts flight inside the 3D canvas");
    auto *hint=v->findChild<QLabel *>("free-camera-hint");
    check(hint && hint->isVisible(),"Only flight displays the camera hint");
    QTest::keyPress(v,Qt::Key_W);QTest::qWait(260);QTest::keyRelease(v,Qt::Key_W);
    check((v->cameraPosition()-eye).length()>.14f,"steady W moves the actual eye");
    const auto forwardEye=v->cameraPosition();
    const auto holdVertically=[&](Qt::Key key,float sign){
        const auto from=v->cameraPosition();
        QTest::keyPress(v,key);
        QElapsedTimer maxWait;maxWait.start();
        while(v->flyCameraActive() && sign*(v->cameraPosition().y()-from.y())<=.12f && maxWait.elapsed()<1100)
            QTest::qWait(22);
        QTest::keyRelease(v,key);
        const auto delta=v->cameraPosition()-from;
        qInfo()<<"Fly vertical key"<<key<<"ms"<<maxWait.elapsed()<<"delta"<<delta<<"active"<<v->flyCameraActive();
        return v->flyCameraActive() && sign*delta.y()>.12f && std::abs(delta.x())<.001f && std::abs(delta.z())<.001f;
    };
    check((forwardEye-eye).length()>.14f,"released W produced forward motion");
    check(holdVertically(Qt::Key_E,1.f),"E raises only the actual eye height");
    check(holdVertically(Qt::Key_Q,-1.f),"Q lowers only the actual eye height");
    const auto position=v->rect().center();
    auto look=[v,position](QPoint delta) {
        const QPoint point=position+delta;
        QMouseEvent moved(QEvent::MouseMove,point,v->mapToGlobal(point),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(v,&moved);QTest::qWait(75);
    };
    look({0,0});const auto beforeLook=v->viewDirection();look({44,-25});
    check((v->viewDirection()-beforeLook).length()>.1f,"mouse motion turns the camera without a button held");
    const auto beforeSpeed=hint->text();const auto wheelEye=v->cameraPosition();
    QWheelEvent wheel(position,v->mapToGlobal(position),QPoint(),QPoint(0,120),
                      Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
    QApplication::sendEvent(v,&wheel);QTest::qWait(50);
    check(hint->text()!=beforeSpeed && (v->cameraPosition()-wheelEye).length()<.001f,
          "wheel changes flight speed, not the camera position");
    check(window.grab().save(out.filePath("fly-camera.png")),"actual window captured during flight");
    QTest::keyClick(v,Qt::Key_Escape);QTest::qWait(120);
    check(!v->flyCameraActive() && !action->isChecked() && hint->isHidden() &&
          (v->cameraPosition()-eye).length()<.001f && (v->viewDirection()-direction).length()<.001f,
          "Escape restores eye and direction and removes all transient flight UI");

    // Drive the real Controls editor and remap the native QAction. Do not rely
    // on changing just the hint text or a direct key handler in Viewport.
    auto *prefs=window.findChild<QAction *>("interface-preferences-action");
    if(!prefs)for(auto *candidate:window.findChildren<QAction *>())
        if(candidate->shortcut()==QKeySequence("Ctrl+,")){prefs=candidate;break;}
    check(prefs,"real Preferences action available");
    bool remapped=false;
    QTimer::singleShot(130,&window,[&]{
        auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if(!dialog)return;
        auto *field=dialog->findChild<QKeySequenceEdit *>("shortcut-fly-camera");
        auto *buttons=dialog->findChild<QDialogButtonBox *>();
        if(!field || !buttons || !buttons->button(QDialogButtonBox::Ok)){dialog->reject();return;}
        field->setKeySequence(QKeySequence("Ctrl+Alt+F"));
        if(buttons->button(QDialogButtonBox::Ok)->isEnabled()){
            remapped=true;buttons->button(QDialogButtonBox::Ok)->click();
        }else dialog->reject();
    });
    prefs->trigger();
    // The native Preferences modal parks the parent; under Xvfb without a
    // window manager, the application shortcut map can stay inactive until
    // the editor explicitly reclaims activation. Verify this before firing
    // either the retired or the newly assigned chord.
    window.raise();window.activateWindow();
    check(QTest::qWaitForWindowActive(&window,1800),"editor active again after closing Preferences");
    v->setFocus(Qt::OtherFocusReason);QTest::qWait(140);
    check(QApplication::focusWidget()==v,"3D canvas owns keyboard after closing Preferences");
    check(remapped && action->shortcut()==QKeySequence("Ctrl+Alt+F"),"Controls exposes and really remaps Fly");
    QTest::keyClick(v,Qt::Key_F,Qt::ShiftModifier);QTest::qWait(50);
    check(!v->flyCameraActive(),"old shortcut stops launching flight");
    QSignalSpy actionDispatch(action,&QAction::triggered);
    QTest::keyClick(v,Qt::Key_F,Qt::ControlModifier|Qt::AltModifier);QTest::qWait(90);
    check(actionDispatch.size()==1 && actionDispatch.first().first().toBool(),
          "the remapped key reached the actual Fly QAction shortcut map");
    check(v->flyCameraActive(),"new shortcut starts flight");
    QTest::keyPress(v,Qt::Key_D);QTest::qWait(160);QTest::keyRelease(v,Qt::Key_D);
    const auto accepted=v->cameraPosition();const auto facing=v->viewDirection();
    QTest::keyClick(v,Qt::Key_Return);QTest::qWait(120);
    check(!v->flyCameraActive() && (v->cameraPosition()-accepted).length()<.001f &&
          (v->viewDirection()-facing).length()<.001f,"Enter keeps the resulting camera exactly");
    QTest::keyClick(v,Qt::Key_F,Qt::ControlModifier|Qt::AltModifier);QTest::qWait(70);
    QTest::keyClick(v,Qt::Key_F,Qt::ControlModifier|Qt::AltModifier);QTest::qWait(70);
    check(!v->flyCameraActive(),"repeat the remapped shortcut to accept and leave");
    action->trigger();QTest::keyPress(v,Qt::Key_W);QTest::qWait(110);
    QFocusEvent lost(QEvent::FocusOut,Qt::ActiveWindowFocusReason);QApplication::sendEvent(v,&lost);
    const auto afterLoss=v->cameraPosition();QTest::qWait(200);QTest::keyRelease(v,Qt::Key_W);
    check(!v->flyCameraActive() && QWidget::mouseGrabber()!=v &&
          (v->cameraPosition()-afterLoss).length()<.001f,"focus loss frees pointer and stops held movement");
    action->trigger();
    window.setViewMode(ViewMode::Plan);
    check(!v->flyCameraActive() && !action->isEnabled(),"switching workspace leaves flight");
    check(saved==document.data() && undo==document.undo.index() && selection==document.selection(),
          "flight does not edit the scene, selection or Undo");
}

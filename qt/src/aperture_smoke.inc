// SPDX-License-Identifier: MIT
// A synthetic window study in the working viewport. No Photo or offline
// rendering: the desk, lens, light and opening keep the same geometry.
{
    d.newModel();
    QString failure;
    QJsonObject opening{{"offset",3.},{"sill",1.04},{"height",1.24},{"width",2.1},{"crossbar",true}};
    check(d.newRoom({{0,0},{6,0},{6,5},{0,5}},&failure) &&
          d.setOpening({0,-1,true},opening,&failure),"window study room");
    w.resize(1260,820);w.setViewMode(ViewMode::Rendered);
    query->clear();library->setCurrentRow(0);
    if(!policy->isChecked())policy->trigger();
    if(!light->isChecked())light->trigger();
    d.setLighting(1);
    auto top=d.candidate("desk",{3.,2.4});
    top["w"]=2.25;top["d"]=1.36;top["h"]=.76;
    check(d.plannerPlacement() && !d.room()["windowLook"].toObject().isEmpty() && d.place(top),
          "desk in the Planner with actual Window light");
    const auto desk=d.selection();
    check(d.place(d.onSurface(d.candidate("books",{2.18,2.3}),desk)) &&
          d.place(d.onSurface(d.candidate("vase",{3.85,2.14}),desk)) &&
          d.place(d.candidate("plant",{4.33,.85})) &&
          d.place(d.candidate("lamp",{1.73,.73})),
          "furnish around the reflection without covering it");
    d.select({});
    props->setCurrentIndex(2);
    check(d.setSavedCamera({{"target",QJsonArray{3.,.94,2.12}},{"eye",QJsonArray{3.,1.52,4.47}},
            {"inside",false},{"eyeLevel",false},{"orthographic",false},{"yaw",0.},{"pitch",.24},
            {"span",2.42/1.72},{"zoom",1.},{"fov",48.},{"focus",2.4},{"fStop",0.}})
          && v->recallCameraView(),"frame the window and work surface together");
    v->setFocus();QTest::qWait(180);
    const auto fixedCamera=v->cameraView();
    auto material=[&](double rough,QString name){
        check(d.setFurnitureMaterial(desk,{{"roughness",rough},{"tint","#aa826d"}}),"set surface roughness");
        QTest::qWait(150);
        check(v->cameraView()==fixedCamera,"changing a finish never moves the camera");
        QVector<qint64> samples;
        for(int n=0;n<5;++n){
            QElapsedTimer t;t.start();const auto image=v->grabFramebuffer();
            samples.append(t.nsecsElapsed());
            if(image.isNull())throw std::runtime_error("missing GL readback");
        }
        std::sort(samples.begin(),samples.end());
        qInfo()<<"Window study, roughness"<<rough<<"median render + readback ms"<<samples[2]/1.e6;
        auto fullWindow=w.grab().toImage();
        // Preserve timing alongside the original pixels even when only the
        // CI image archive is retained. Includes GPU readback; not FPS.
        fullWindow.setText("Roughness",QString::number(rough));
        fullWindow.setText("MedianRenderAndReadbackNs",QString::number(samples[2]));
        check(fullWindow.save(out.filePath("aperture-"+name+".png")),"capture the complete editor");
        return v->grabFramebuffer();
    };
    material(.8,"matte");material(.36,"satin");
    const auto polished=material(.055,"polished");
    opening["crossbar"]=false;
    check(d.setOpening({0,0,true},opening,&failure),"remove the opening crossbar");
    QTest::qWait(160);
    const auto plain=v->grabFramebuffer();
    frame("aperture-plain");
    // Ignore the window itself and test only its reflection on the desk.
    const auto a=v->project({2.48f,.76f,2.07f});
    const auto b=v->project({3.52f,.76f,2.94f});
    const qreal scale=v->devicePixelRatioF();
    const auto lens=QRectF(a*scale,b*scale).normalized().toAlignedRect().intersected(plain.rect());
    int changed=0;
    for(int y=lens.top();y<=lens.bottom();++y)for(int x=lens.left();x<=lens.right();++x)
        if(qBlue(plain.pixel(x,y))-qBlue(polished.pixel(x,y))>8)++changed;
    qInfo()<<"Crossbar reflected pixels"<<changed<<lens;
    check(changed>20 && v->cameraView()==fixedCamera,"polished desk resolves the real crossbar");
    d.undo.undo();QTest::qWait(150);
    const auto original=d.data();const int index=d.undo.index();
    const auto pos=v->rect().center();
    QTest::mousePress(v,Qt::MiddleButton,{},pos);
    for(int i=0;i<=16;++i){
        const auto at=pos+QPoint(i-8,0);
        QMouseEvent movement(QEvent::MouseMove,at,v->mapToGlobal(at),Qt::NoButton,Qt::MiddleButton,{});
        QApplication::sendEvent(v,&movement);
        frame(QString("aperture-orbit-%1").arg(i,2,10,QChar('0')));
    }
    QTest::mouseRelease(v,Qt::MiddleButton,{},pos+QPoint(8,0));
    QTest::qWait(130);
    check(v->cameraView()!=fixedCamera && d.data()==original && d.undo.index()==index,
          "middle-button orbit updates the view without editing the room");
}

// SPDX-License-Identifier: MIT
static void exerciseDecor(Window &w,const QDir &out) {
    auto check=[](bool ok,const char *why){if(!ok)throw std::runtime_error(why);qInfo()<<"PASS"<<why;};
    auto &d=w.document();auto *v=w.viewport();QString error;
    auto press=[&](const char *key){
        auto *b=w.findChild<QPushButton *>(key);check(b && b->isVisible() && b->isEnabled(),key);
        QTest::mouseClick(b,Qt::LeftButton);QTest::qWait(80);
    };
    check(d.newRectangle(6,5,2.8,.2,&error),"clean room for textile and prints");
    w.setViewMode(ViewMode::MaterialPreview);v->fit();v->isometricView();
    w.findChild<QAction *>("placement-policy")->setChecked(true);
    check(d.place(d.candidate("rug",{0,1})),"rug placed on floor");
    const auto rug=d.selectedObject();
    press("hang-item");
    const auto hung=d.selectedObject();
    check(hung["hung"].toBool() && hung["id"]==rug["id"] && hung["d"]==rug["h"] && hung["h"]==rug["d"]
       && hung["z"].toDouble()<-2.4 && hung["y"].toDouble()>.5,"upright rug placed on finished wall with identical ID");
    auto *rotate=w.findChild<QAction *>("tool-turn-object");
    check(rotate && rotate->isEnabled(),"mounted rug exposes Rotate");
    rotate->trigger();QTest::qWait(80);
    const auto pivot=v->project({float(hung["x"].toDouble()),float(hung["y"].toDouble()+hung["h"].toDouble()*.5),
                                 float(hung["z"].toDouble())}).toPoint();
    auto turn=[&](int degrees) {
        const auto end=pivot+QLineF::fromPolar(72.,90.+degrees).p2().toPoint();
        QTest::mousePress(v,Qt::LeftButton,Qt::ShiftModifier,pivot+QPoint(0,-72));
        QTest::mouseMove(v,end,20);
        QTest::mouseRelease(v,Qt::LeftButton,Qt::ShiftModifier,end);
    };
    const auto old=d.data();const int history=d.undo.index();
    turn(45);
    check(d.data()==old && d.undo.index()==history,"2.90 m rotated span cannot cross a 2.8 m room");
    const auto warning=w.statusBar()->currentMessage();
    turn(90);
    check(!warning.isEmpty() && w.statusBar()->currentMessage()!=warning,"valid turn retires the previous wall warning");
    auto turned=hung;auto mount=hung["wallAnchor"].toObject();mount["roll"]=90.;turned["wallAnchor"]=mount;
    check(d.selectedObject()==turned && d.undo.index()==history+1,"quarter turn changes only the in-plane wall angle");
    d.undo.undo();check(d.data()==old,"Undo restores mounted pose");d.undo.redo();
    check(d.selectedObject()==turned,"Redo restores wall angle");
    QTest::keyClick(v,Qt::Key_Escape);
    press("lay-rug");check(d.selectedObject()==rug,"floor placement exactly restored");
    d.undo.undo();check(d.selectedObject()==turned,"Undo restores wall rug with its angle");
    auto desk=d.candidate("desk",{.2,.65});desk["angle"]=21;
    check(d.place(desk),"rotated desk placed");
    const auto table=d.selectedObject();const auto snapshot=d.data();
    press("add-tablecloth");
    const auto cloth=d.selectedObject();
    check(cloth["textile"]=="tablecloth" && cloth["angle"]==table["angle"] && cloth["y"]==table["h"] &&
        d.objects().at(1).toObject()==table && d.objects().size()==3,"tablecloth is separate, table surface and material unchanged");
    d.undo.undo();check(d.data()==snapshot,"cloth removal by Undo leaves desk intact");d.undo.redo();
    check(d.place(d.candidate("picture",{1.2,0})),"frame placed");
    auto *wall=w.findChild<QComboBox *>("hang-wall");wall->setCurrentIndex(3);press("hang-item");
    check(d.selectedObject()["hung"].toBool() && d.selectedObject()["x"].toDouble()<-2.9,"frame faces inward on perpendicular wall");
    auto *fit=w.findChild<QComboBox *>("picture-fit");
    QTemporaryDir dir;check(dir.isValid(),"temporary image fixture");
    QImage source(480,180,QImage::Format_RGB32);source.fill(QColor("#304e58"));
    {QPainter p(&source);p.setBrush(QColor("#f3b94e"));p.setPen(Qt::NoPen);p.drawEllipse(QPoint(240,90),66,66);
        p.fillRect(0,142,480,38,QColor("#d48769"));p.fillRect(0,0,72,180,QColor("#ecede0"));}
    for(auto ext:{"jpg","png"}) {
        const auto path=dir.filePath(QString("private-example.")+ext);
        check(source.save(path),"local raster available");
        const auto previous=d.data();
        QTimer::singleShot(200,&w,[path]{
            for(auto *top:QApplication::topLevelWidgets())if(auto *fd=qobject_cast<QFileDialog *>(top);fd && fd->isVisible()){
                if(auto *edit=fd->findChild<QLineEdit *>("fileNameEdit")){edit->setText(path);QTest::keyClick(edit,Qt::Key_Return);}
                else fd->reject();
            }
        });
        QTimer timeout;timeout.setSingleShot(true);
        QObject::connect(&timeout,&QTimer::timeout,&w,[]{if(auto *fd=qobject_cast<QFileDialog *>(QApplication::activeModalWidget()))fd->reject();});
        timeout.start(5000);press("load-frame-picture");timeout.stop();
        check(d.data()!=previous && fit->isVisible() && !d.selectedObject()["artwork"].toObject()["png"].toString().isEmpty(),
              "image loaded from Properties through the file dialog");
        check(QFile::remove(path),"remove independent source before reload");
    }
    v->frameSelection();QTest::qWait(220);
    // Look directly at the front of the frame on the left wall.
    check(v->placeCamera({-1.5,0},{-3,0},1.4),"camera looks at frame");
    QTest::qWait(180);const auto uncropped=v->grabFramebuffer();
    check(w.grab().save(out.filePath("print-fit.png")),"fit captured");
    QTest::keyClick(fit,Qt::Key_Down);QTest::qWait(180);
    check(d.selectedObject()["artwork"].toObject()["crop"].toBool() && v->grabFramebuffer()!=uncropped,
          "Crop changes the actual pixels");
    check(w.grab().save(out.filePath("print-crop.png")),"crop captured");
    const auto saved=d.data();const auto id=d.selection();
    check(!d.attachPicture("invalid file",false,&error) && d.data()==saved,"bad image leaves the project unchanged");
    d.undo.undo();check(!d.selectedObject()["artwork"].toObject()["crop"].toBool(),"Undo returns to Fit");d.undo.redo();
    const auto project=out.filePath("textiles.kriv");
    check(w.savePath(project) && w.openPath(project) && d.data()==saved &&
          !QJsonDocument(saved).toJson().contains("private-example"),"artwork, textile and crop survive without the files or their paths");
    d.select(id);
    check(v->placeCamera({-1.5,0},{-3,0},1.4),"camera restored");
    const auto path=out.filePath("print.glb");check(v->exportBlender(path,&error),"export picture GLB");
    QFile file(path);check(file.open(QIODevice::ReadOnly),"read exported GLB");
    bool correct=false;
    for(const auto &root:readGlb(file.readAll(),&error))for(const auto &m:root.materials){
        const auto &im=m.texture.pixels;
        if(im.height()==1024 && im.width()>770 && im.width()<805) {
            const auto c=im.pixelColor(im.width()/2,im.height()/2);
            if(c.red()>190 && c.blue()<130)correct=true;
        }
    }
    check(correct,"frame texture in GLB has print aspect ratio and expected centre colour");
}

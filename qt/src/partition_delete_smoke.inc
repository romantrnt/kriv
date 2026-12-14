// SPDX-License-Identifier: MIT
// Exercise the real application Delete action, not just the model API.
static void exercisePartitionDelete(Window &w,const QDir &out) {
    auto check=[](bool ok,const char *what){if (!ok) throw std::runtime_error(what);qInfo()<<"PASS"<<what;};
    auto &d=w.document();auto *plan=w.plan();auto *v=w.viewport();
    QString error;
    check(d.load(":/assets/demo.kriv",&error),"load public Living room for partition deletion");
    const auto initial=d.data();
    const int wall=int(outline(d.room()).size());
    auto click=[&](double x,double z){QTest::mouseClick(plan,Qt::LeftButton,{},plan->fromWorld({x,z}).toPoint());};
    w.partitionAction()->trigger();
    plan->fit();QTest::qWait(120);
    click(.4,.2);click(2.1,.2);
    check(d.room()["partitions"].toArray().size()==1 && d.selectedPartitionWall()==wall,
          "drawing selects the new partition, not previous furniture");
    const auto drawn=d.data();
    QTest::keyClick(plan,Qt::Key_Escape);
    click(1.25,.2);
    check(d.selectedPartitionWall()==wall && plan->selectedWall()==wall && d.selection().isEmpty(),
          "clicking the partition selects it in the shared document");
    QTest::keyClick(plan,Qt::Key_Delete);
    check(d.data()==initial && plan->selectedWall()==-1,"Delete restores the complete original Living room");
    QTest::keySequence(plan,QKeySequence::Undo);
    check(d.data()==drawn && d.selectedPartitionWall()==wall,"Undo restores the exact partition and selection");
    QTest::keyClick(plan,Qt::Key_Escape);
    click(0,2.4);
    QTest::keyClick(plan,Qt::Key_Delete);
    check(d.data()==drawn && d.selectedPartitionWall()==-1,"clicking an exterior wall disarms partition deletion");

    w.setViewMode(ViewMode::Solid);v->fit();QTest::qWait(240);
    const auto at=v->project({1.25f,1.4f,.32f}).toPoint();
    const auto plain=v->grabFramebuffer();
    QTest::mouseClick(v,Qt::LeftButton,{},at);QTest::qWait(100);
    check(d.selectedPartitionWall()==wall && !plain.isNull() && plain!=v->grabFramebuffer(),
          "visible partition face selects and highlights in 3D");
    check(w.grab().save(out.filePath("partition-selected.png")),"capture 3D partition selection");
    QTest::keyClick(v,Qt::Key_Delete);
    check(d.data()==initial,"3D Delete removes just that partition");
    QTest::keySequence(v,QKeySequence::Undo);
    check(d.data()==drawn,"3D Undo");
    QTest::mouseClick(v,Qt::RightButton,{},at);QTest::qWait(80);
    auto *menu=qobject_cast<QMenu *>(QApplication::activePopupWidget());
    auto *remove=menu?menu->findChild<QAction *>("delete-partition"):nullptr;
    check(remove,"partition face has an explicit Delete command");
    menu->setActiveAction(remove);QTest::keyClick(menu,Qt::Key_Return);
    check(d.data()==initial,"context command removes the picked partition");
    Document reopened;
    const auto path=out.filePath("after-partition.kriv");
    check(d.save(path,&error) && reopened.load(path,&error) && reopened.data()==initial,
          "saved deletion reopens without touching furniture or perimeter");
}

static void exercisePartitionBindings() {
    auto check=[](bool ok,const char *what){if (!ok) throw std::runtime_error(what);qInfo()<<"PASS"<<what;};
    Document d;
    QString error;
    check(d.newRoom({{0,0},{8,0},{8,6},{0,6}},&error) &&
          d.addPartition({2,1},{2,5},&error) && d.addPartition({4,1},{4,5},&error) &&
          d.addPartition({6,1},{6,5},&error),"three internal walls");
    const QJsonObject material{{"name","Plaster"},{"color","#bababa"},{"roughness",.9}};
    for (int wall:{5,6}) {
        const QJsonObject layer{{"id",QString::number(wall)},{"name","Plaster"},{"thickness",.01},{"material",material}};
        check(d.setWallLayers(wall,true,{layer},&error) &&
              d.setWallFill({wall,1},wall==5?Qt::red:Qt::green,&error) &&
              d.setOpening({wall,0,false},{{"offset",1.},{"width",.9},{"height",2.1}},&error) &&
              d.place(d.wallPlacement(d.candidate("picture",{}),wall,false,&error,QPointF(3.,1.4))),
              "layered partition with a door, paint and a mounted picture");
    }
    const auto before=d.data();
    const auto parts=d.room()["partitions"].toArray();
    auto loose=d.objects()[0].toObject(),mounted=d.objects()[1].toObject();
    loose.remove("wallAnchor");
    auto anchor=mounted["wallAnchor"].toObject();anchor["wall"]=5;mounted["wallAnchor"]=anchor;
    check(d.selectPartitionWall(5),"select the middle host");
    d.removeSelection();
    const auto layers=d.room()["wallLayers"].toArray();
    check(d.room()["partitions"].toArray()==QJsonArray{parts[0],parts[2]} &&
          d.objects()==QJsonArray{loose,mounted} && layers.size()==1 && layers[0].toObject()["wall"]==5 &&
          wallFinish(d.room(),{5,1})["fill"]=="#00ff00","keep adjacent door, finish, layers and world poses");
    d.undo.undo();
    check(d.data()==before && d.selectedPartitionWall()==5,"Undo restores all linked wall records in one step");
}

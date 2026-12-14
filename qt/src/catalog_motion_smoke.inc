// SPDX-License-Identifier: MIT
// Shares the real X11 source/target drag fixture with the small-catalog check.
const auto manifestPath=qEnvironmentVariable("KRIV_TABLE_PACK");
QTimer::singleShot(250,&guard,[manifestPath]{
    for(auto *top:QApplication::topLevelWidgets())if(auto *dialog=qobject_cast<QFileDialog *>(top);dialog && dialog->isVisible()){
        if(auto *name=dialog->findChild<QLineEdit *>("fileNameEdit")){
            name->setText(manifestPath);QTest::keyClick(name,Qt::Key_Return);
        }else dialog->reject();
    }
});
guard.start();window.findChild<QAction *>("open-furniture-library")->trigger();
require(catalog->count()==available+123,"120 unillustrated tables and 3 wall samples registered");
auto findRow=[&](QString title){
    const auto all=catalog->findItems(title,Qt::MatchExactly);
    require(all.size()==1,"synthetic catalog ID visible once");
    return catalog->row(all.first());
};
auto *query=window.findChild<QLineEdit *>("catalog-search");
auto *group=window.findChild<QComboBox *>("catalog-category");
group->setCurrentIndex(group->findData("Tables"));query->setText("Table");
auto *scroll=catalog->verticalScrollBar();
const int index=findRow("Table 061");
catalog->scrollToItem(catalog->item(index),QAbstractItemView::PositionAtCenter);QTest::qWait(200);
chooseRow(index);
const int origin=scroll->value();
const auto first=catalog->indexAt({5,6});
require(origin>0 && origin<scroll->maximum(),"start in the middle of a filtered pack");
for(int i:{index-1,index,index+1,index}) {
    auto *row=catalog->item(i);
    const auto at=catalog->visualItemRect(row).center();
    require(catalog->itemAt(at)==row,"visible table under pointer");
    QTest::mouseClick(catalog->viewport(),Qt::LeftButton,{},at);
    QTest::qWait(415);
    qInfo()<<"Table preview"<<row->text()<<origin<<scroll->value()<<first.data()<<catalog->indexAt({5,6}).data();
    require(scroll->value()==origin && first==catalog->indexAt({5,6}) && catalog->currentItem()==row &&
            group->currentData()=="Tables" && query->text()=="Table" && model->isVisible(),"model arrival retains selected row, filter and scroll");
}
frame("middle.png");
QTest::mouseClick(catalog->viewport(),Qt::LeftButton,{},catalog->visualItemRect(catalog->item(index+1)).center());
scroll->setValue(scroll->maximum()*4/5);
const auto afterScroll=scroll->value();
const auto topRow=catalog->indexAt({5,6});
QTest::qWait(550);
require(catalog->currentRow()==index+1 && topRow==catalog->indexAt({5,6}) && scroll->value()==afterScroll &&
        doc.data()==savedLight,"late GLB preview does not pull user back");
frame("scrolled.png");
require(window.openPath(out.filePath("new-room.kriv")),"open clean room for dragging");
window.setViewMode(ViewMode::Plan);
window.findChild<QAction *>("placement-policy")->setChecked(true);QTest::qWait(160);
dropRow(index);
require(doc.selectedObject()["catalogId"]=="desk-061","native drag uses the correct table from the middle");
doc.undo.undo();require(doc.data()==rectangle,"table undo restores empty room");
// The compact and visual catalogues share the same items, including
// filtered, manually scrolled and previously unseen GLBs.
QTest::mouseClick(tiles,Qt::LeftButton);QTest::qWait(160);
require(catalog->viewMode()==QListView::IconMode && catalog->currentRow()==index &&
        group->currentData()=="Tables" && query->text()=="Table","grid preserves filter and identity");
const int fresh=findRow("Table 088");
catalog->scrollToItem(catalog->item(fresh),QAbstractItemView::PositionAtCenter);QTest::qWait(150);
const auto thumb=catalog->visualItemRect(catalog->item(fresh)).center();
require(catalog->itemAt(thumb)==catalog->item(fresh),"filtered thumbnail under mouse");
QTest::mouseClick(catalog->viewport(),Qt::LeftButton,{},thumb);
scroll->setValue(scroll->maximum()/3);
const int gridScroll=scroll->value();
QTest::qWait(550);
require(catalog->currentRow()==fresh && scroll->value()==gridScroll && doc.data()==rectangle,
        "thumbnail completion respects manual scrolling in the grid");
dropRow(fresh);
require(doc.selectedObject()["catalogId"]=="desk-088","grid drag places the intended GLB");
frame("grid-drag.png");
doc.undo.undo();require(doc.data()==rectangle,"one Undo clears grid placement");
QTest::mouseClick(tiles,Qt::LeftButton);QTest::qWait(120);
query->clear();group->setCurrentIndex(0);QTest::qWait(150);
auto *cameraView=window.viewport();
for(int face=0;face<2;face++){
    window.setViewMode(ViewMode::Rendered);cameraView->fit();
    const auto axis=wallAxis(doc.room(),face);
    require(cameraView->placeCamera(outline(doc.room()).boundingRect().center(),axis.center(),1.42),"aim at visible wall");
    QTest::qWait(260);
    dropRow(findRow(face?"Reading light":"Sunset print"),true,true);
    const auto placed=doc.selectedObject();
    const auto inward=inwardNormal(doc.room(),face);
    const double a=placed["angle"].toDouble()*std::acos(-1.)/180.;
    qInfo()<<"Placed"<<placed["catalogId"]<<placed["hung"]<<placed["angle"]<<placed["y"]<<inward;
    require(placed.value("hung").toBool() && placed["y"].toDouble()>.75 &&
            std::abs(std::sin(a)-inward.x())<.001 && std::abs(std::cos(a)-inward.y())<.001,
            "3D wall drop matches the targeted wall normal and height");
    if(face)require(doc.lightState(doc.selection())==true,"sconce emitter remains active");
    const auto wallData=doc.data();
    frame(face?"lit-wall.png":"wall-print.png");
    if(face){
        const auto lampId=doc.selection();
        doc.undo.undo();require(doc.data()==rectangle,"undo mounted fixture");
        doc.undo.redo();doc.select(lampId);QTest::qWait(180);
        require(doc.data()==wallData,"redo mounted fixture with light behavior");
        auto *profile=window.findChild<QComboBox *>("fixture-beam");
        auto *on=window.findChild<QCheckBox *>("item-light-switch");
        require(profile && profile->isVisible() && on && on->isChecked(),"selected wall light exposes beam and switch");
        auto emitted=[&]{
            const auto lights=lightInstances(QJsonArray{doc.selectedObject()},{});
            return lights.isEmpty()?QJsonObject{}:lights.at(0).toObject();
        };
        require(emitterBeam(emitted()).axis.y()<-.99 && emitted()["sourceTint"]=="#ffffff","red metal does not tint its white downward beam");
        on->click();QTest::qWait(180);
        require(emitted().isEmpty() && doc.lightState(lampId)==false,"turning off removes the actual source");
        frame("sconce-off.png");
        doc.undo.undo();QTest::qWait(120);
        require(doc.data()==wallData,"undo restores the lamp and housing");
        profile->setFocus();QTest::keyClick(profile,Qt::Key_End);QTest::qWait(160);
        require(doc.selectedObject()["lightProfile"]=="ember" && emitterBeam(emitted()).radians==0,"instance-only ember diffuser selected");
        frame("sconce-ember.png");
        const auto changed=doc.data();
        const auto savedProfile=out.filePath("diffuse.kriv");
        require(window.savePath(savedProfile) && window.openPath(savedProfile) && doc.data()==changed,"lamp profile survives save and reopen");
        doc.select(lampId);QTest::qWait(120);
        require(doc.setLightProfile("forward") && QVector3D::dotProduct(emitterBeam(emitted()).axis,
            QVector3D(float(inward.x()),0,float(inward.y())))>.99,"forward beam follows the rotated wall fixture");
        require(doc.setLightProfile({}) && doc.data()==wallData,"Original light restores the exact per-asset description");
        const auto restored=out.filePath("sconce.kriv");
        require(window.savePath(restored) && window.openPath(restored) && doc.data()==wallData,"wall placement round trip");
        require(window.openPath(out.filePath("new-room.kriv")),"clean room after saved lamp test");
        continue;
    }
    doc.undo.undo();require(doc.data()==rectangle,"undo wall drop");doc.undo.redo();
    const auto saved=out.filePath(face?"sconce.kriv":"print.kriv");
    require(window.savePath(saved) && window.openPath(saved) && doc.data()==wallData,"wall placement round trip");
    require(window.openPath(out.filePath("new-room.kriv")),"return to clean room");
}
window.setViewMode(ViewMode::Plan);QTest::qWait(180);
dropRow(findRow("Unmarked print"));
const auto floorData=doc.data();
auto *mount=window.findChild<QPushButton *>("hang-item");
require(mount && !mount->isHidden() && !doc.selectedObject().value("hung").toBool(),"unmarked GLB has explicit attachment only");
mount->click();require(doc.selectedObject().value("hung").toBool(),"explicit wall attachment succeeds");
doc.undo.undo();require(doc.data()==floorData,"undo restores unmarked import");
guard.stop();

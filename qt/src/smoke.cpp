#include "window.hpp"
#include "plan.hpp"
#include "light_graph.hpp"
#include "viewport.hpp"
#include <QApplication>
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QInputDialog>
#include <QPushButton>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QFile>
#include <QCheckBox>
#include <QJsonDocument>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QScreen>
#include <QStatusBar>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <cmath>

namespace kriv {
namespace {
QJsonObject fileObject(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}
QToolButton *buttonFor(Window &window,QAction *action) {
    for (auto *button : window.findChildren<QToolButton *>())
        if (button->defaultAction()==action) return button;
    return nullptr;
}
void clickTool(Window &window,QAction *action) {
    if (auto *button=buttonFor(window,action)) QTest::mouseClick(button,Qt::LeftButton);
}
void chooseView(Window &window,int index) {
    auto *control=window.viewSwitch();
    control->setFocus();
    QTest::keyClick(control,Qt::Key_Home);
    for (int i=0;i<index;++i) QTest::keyClick(control,Qt::Key_Down);
    QTest::qWait(160);
}
int activateDialogButton(QMessageBox::StandardButton button) {
    auto *dialog=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
    if (!dialog) return 0;
    auto *control=dialog->button(button);
    if (!control) return 0;
    QTest::mouseClick(control,Qt::LeftButton);
    return 1;
}
}

int runSmoke(Window &window,const QString &evidence) {
    if (!QDir().mkpath(evidence)) return 2;
    const QDir out(evidence);
    auto *plan=window.plan();
    auto *view=window.viewport();
    auto &document=window.document();
    int passed=0,failed=0;
    auto check=[&](bool result,const char *name) {
        qInfo().noquote()<< (result?"PASS":"FAIL") << name;
        result ? ++passed : ++failed;
    };
    auto frame=[&](const QString &name) {
        QTest::qWait(360);
        return window.grab().save(out.filePath(name+".png"));
    };
    const auto available=window.screen()->availableGeometry().size();
    QTest::qWait(300);
    check(window.frameGeometry().size().boundedTo(available)==window.frameGeometry().size(),
          "normal startup including frame fits the logical desktop without test resizing");
    qInfo()<<"platform"<<QApplication::platformName()<<"DPR"<<window.devicePixelRatioF()<<"logical size"<<window.size();
    const auto sample=document.data();
    check(sample.value("version")==1 && !sample.value("objects").toArray().isEmpty(),"startup opens version 1 example");
    check(frame("01-plan"),"capture live plan");
    const auto selectorX=window.viewSwitch()->mapTo(&window,QPoint()).x();
    clickTool(window,window.propertiesDock()->toggleViewAction());
    QTest::qWait(230);
    check(window.propertiesDock()->isVisible() && selectorX==window.viewSwitch()->mapTo(&window,QPoint()).x(),
          "real Properties toggle keeps view selector anchored");
    const auto first=document.objects().at(0).toObject();
    const QPointF centre(first.value("x").toDouble(),first.value("z").toDouble());
    QTest::mouseClick(plan,Qt::LeftButton,{},plan->fromWorld(centre).toPoint());
    const auto selected=document.selection();
    check(!selected.isEmpty(),"real plan hit selects furniture");
    check(frame("02-properties"),"capture contextual inspector");
    clickTool(window,window.propertiesDock()->toggleViewAction());

    chooseView(window,1);
    QTest::qWait(450);
    check(window.viewMode()==ViewMode::Solid && view->ready() && view->vertexCount()>10000,"view selector opens live Solid OpenGL");
    const auto solid=view->grabFramebuffer();
    const auto camera=view->cameraPosition();
    check(frame("03-solid"),"capture Solid");
    chooseView(window,2);
    const auto rendered=view->grabFramebuffer();
    check(window.viewMode()==ViewMode::Rendered && !rendered.isNull() && solid!=rendered,
          "same viewport switches to independently shaded Rendered view");
    check(document.selection()==selected && view->cameraPosition()==camera,"selection and camera survive Solid to Rendered");
    check(frame("04-rendered"),"capture Rendered");
    qInfo()<<"renderer"<<view->gpu()<<"vertices"<<view->vertexCount()<<"CPU submit ms"<<view->cpuPaintMs();
    check(view->exportBlender(out.filePath("living-room.glb"),nullptr),"export actual rendered room to standard Blender GLB");
    chooseView(window,0);
    check(window.viewMode()==ViewMode::Plan && document.selection()==selected,"returning to Plan keeps selection");

    const auto copy=out.filePath("unchanged-example.kriv");
    check(window.savePath(copy) && fileObject(copy)==sample,"example round-trip preserves every JSON field");
    qInfo()<<"example save ms"<<window.lastSaveMs();

    chooseView(window,2);
    clickTool(window,window.propertiesDock()->toggleViewAction());
    auto *lighting=window.findChild<QComboBox *>("light-preset");
    if (lighting) {
        lighting->setFocus();
        QTest::keyClick(lighting,Qt::Key_End);
    }
    check(document.room().value("lighting")==2 && view->grabFramebuffer()!=rendered,
          "native light preset changes the document and live rendered lighting");
    check(frame("08-after-dark"),"capture After dark");
    document.undo.undo();
    clickTool(window,window.propertiesDock()->toggleViewAction());
    chooseView(window,0);

    clickTool(window,window.drawAction());
    const auto clickWorld=[&](QPointF point) {
        QTest::mouseClick(plan,Qt::LeftButton,{},plan->fromWorld(point).toPoint());
    };
    for (QPointF point : {QPointF(0,0),QPointF(4,0),QPointF(4,3),QPointF(0,3)}) clickWorld(point);
    QTest::keyClick(plan,Qt::Key_Return);
    QTest::qWait(200);
    check(document.objects().isEmpty() && outline(document.room()).size()==4 &&
          std::abs(finishedArea(document.room())-10.64)<.0001,"draw 4 × 3 m axes and obtain 10.64 m² at 200 mm");
    const auto axes=outline(document.room());
    clickTool(window,window.propertiesDock()->toggleViewAction());
    if (auto *thickness=window.findChild<QDoubleSpinBox *>("wall-thickness")) {
        auto *line=thickness->findChild<QLineEdit *>();
        line->setFocus();
        QTest::keyClick(line,Qt::Key_A,Qt::ControlModifier);
        QTest::keyClicks(line,"300");
        QTest::keyClick(line,Qt::Key_Return);
    }
    check(outline(document.room())==axes && std::abs(finishedArea(document.room())-9.99)<.0001,
          "native thickness field preserves axes and yields 9.99 m² at 300 mm");
    document.undo.undo();
    clickTool(window,window.propertiesDock()->toggleViewAction());
    QTest::qWait(260);
    const auto dimension=plan->dimensionRect(0);
    if (!dimension.isNull()) QTest::mouseClick(plan,Qt::LeftButton,{},dimension.center().toPoint());
    if (auto *editor=plan->editor()) {
        if (auto *line=editor->findChild<QLineEdit *>()) {
            QTest::keyClick(line,Qt::Key_A,Qt::ControlModifier);
            QTest::keyClicks(line,"3950");
            check(frame("05-inline-dimension"),"capture native in-plan mm field");
            QTest::keyClick(line,Qt::Key_Return);
        }
    }
    QTest::qWait(180);
    check(std::abs(insideEdge(document.room(),0).length()-3.95)<.0001,
          "click dimension and commit typed 3950 mm through the editor");

    clickTool(window,window.libraryDock()->toggleViewAction());
    QTest::qWait(260);
    auto *catalog=window.libraryList();
    check(window.libraryDock()->isVisible() && catalog->count()>=12,"contextual catalog opens with original item families");
    if (catalog->count()) {
        const auto icon=catalog->visualItemRect(catalog->item(0)).center();
        QTest::mouseClick(catalog->viewport(),Qt::LeftButton,{},icon);
    }
    QMimeData mime;
    mime.setData(FurnitureMime,QByteArray("sofa"));
    const auto dropPoint=plan->fromWorld({1.6,1.4}).toPoint();
    QDragEnterEvent enter(dropPoint,Qt::CopyAction,&mime,Qt::LeftButton,{});
    QApplication::sendEvent(plan,&enter);
    QDragMoveEvent move(dropPoint,Qt::CopyAction,&mime,Qt::LeftButton,{});
    QApplication::sendEvent(plan,&move);
    check(frame("06-catalog-placement"),"capture catalog and placement preview");
    QDropEvent drop(dropPoint,Qt::CopyAction,&mime,Qt::LeftButton,{});
    QApplication::sendEvent(plan,&drop);
    check(enter.isAccepted() && drop.isAccepted() && document.objects().size()==1 &&
          document.selectedObject().value("kind")=="sofa","catalog MIME through real canvas drag enter/move/drop places snapped sofa");
    clickTool(window,window.libraryDock()->toggleViewAction());
    QTest::qWait(280);
    const auto safeRoom=document.data();
    QTest::mouseClick(plan,Qt::LeftButton,{},plan->dimensionRect(0).center().toPoint());
    if (auto *entry=plan->editor()) {
        auto *line=entry->findChild<QLineEdit *>();
        QTest::keyClick(line,Qt::Key_A,Qt::ControlModifier);
        QTest::keyClicks(line,"2350");
        QTest::keyClick(line,Qt::Key_Return);
    }
    check(document.data()==safeRoom && window.statusBar()->currentMessage().contains("Sofa"),
          "typed shrink that would put the sofa outside is rejected");
    if (auto *entry=plan->editor()) QTest::keyClick(entry,Qt::Key_Escape);

    const auto saved=out.filePath("measured-room.kriv");
    check(window.savePath(saved),"atomic save through window file action handler");
    const auto previous=document.data();
    const auto undoIndex=document.undo.index();
    clickTool(window,window.partitionAction());
    clickWorld({0,1.4}); clickWorld({4.15,1.4});
    check(document.data()==previous && document.undo.index()==undoIndex && fileObject(saved)==previous &&
          window.statusBar()->currentMessage().contains("Sofa"),
          "partition crossing a sofa is rejected before undo and disk state");
    QTest::keyClick(plan,Qt::Key_Escape);
    clickTool(window,window.partitionAction());
    clickWorld({0,.35}); clickWorld({4.15,.35});
    check(document.room().value("partitions").toArray().size()==1 && document.undo.index()==undoIndex+1,
          "clear partition is committed once through the tool");
    int dialogUsed=0;
    QTimer::singleShot(120,&window,[&]{dialogUsed=activateDialogButton(QMessageBox::Cancel);});
    const bool closed=window.close();
    check(!closed && dialogUsed && window.isVisible() && document.dirty(),"Cancel in unsaved close keeps room and edit");
    const auto expected=document.data();
    auto *example=window.findChild<QAction *>("open-example");
    dialogUsed=0;
    QTimer::singleShot(120,&window,[&]{dialogUsed=activateDialogButton(QMessageBox::Cancel);});
    if (example) example->trigger();
    check(dialogUsed && document.data()==expected && fileObject(saved)==previous,
          "Cancel opening a different document preserves the change and saved snapshot");
    dialogUsed=0;
    QTimer::singleShot(120,&window,[&]{dialogUsed=activateDialogButton(QMessageBox::Cancel);});
    clickTool(window,window.drawAction());
    check(dialogUsed && document.data()==expected && document.dirty(),
          "Cancel starting a new room preserves the old document");
    dialogUsed=0;
    QTimer::singleShot(120,&window,[&]{dialogUsed=activateDialogButton(QMessageBox::Save);});
    if (example) example->trigger();
    check(dialogUsed && document.data()==sample && fileObject(saved)==expected,
          "Save on replacement writes sofa and partition before opening example");
    check(window.openPath(saved) && document.data()==expected && !document.dirty(),"reopen saved document through startup loader");
    qInfo()<<"reopen ms"<<window.lastOpenMs()<<"save ms"<<window.lastSaveMs();
    check(frame("07-reopened-room"),"capture reopened measured room");
    auto typeNumber=[](QDoubleSpinBox *box,const QString &number) {
        auto *field=box->findChild<QLineEdit *>();
        field->setFocus();
        QTest::keyClick(field,Qt::Key_A,Qt::ControlModifier);
        QTest::keyClicks(field,number);
    };
    auto action=[&](const char *name) {
        if (auto *control=window.findChild<QAction *>(name)) control->trigger();
    };
    const auto joinedBefore=document.data();
    const auto editIndex=document.undo.index();
    QTest::mouseClick(plan,Qt::LeftButton,{},plan->dimensionRect(0).center().toPoint());
    if (auto *editor=plan->editor()) {
        typeNumber(editor,"4200");
        QTest::keyClick(editor,Qt::Key_Return);
    }
    QTest::qWait(210);
    const auto stretch=document.room().value("partitions").toArray().at(0).toObject();
    check(std::abs(point(stretch.value("b")).x()-4.40)<.0001 && std::abs(point(stretch.value("a")).x())<.0001 &&
          std::abs(insideEdge(document.room(),0).length()-4.20)<.0001 && document.undo.index()==editIndex+1,
          "3950 → 4200 through the real dimension editor carries right join and keeps the opposite join");
    action("edit-undo");
    check(document.data()==joinedBefore,"one Undo restores outline and joined partition together");
    action("edit-redo");
    const auto joined=out.filePath("joined-room.kriv");
    check(window.savePath(joined) && window.openPath(joined) &&
          std::abs(point(document.room().value("partitions").toArray().at(0).toObject().value("b")).x()-4.40)<.0001,
          "join persists after atomic save and normal reopen");
    check(frame("09-joined-partition"),"capture reopened joined wall");

    bool addedDoor=false;
    QTimer::singleShot(150,&window,[&] {
        auto *editor=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!editor || editor->objectName()!="opening-editor") return;
        auto *controls=editor->findChild<QDialogButtonBox *>();
        if (!controls) { editor->reject(); return; }
        QTest::mouseClick(controls->button(QDialogButtonBox::Apply),Qt::LeftButton);
        addedDoor=true;
        if (editor->isVisible()) editor->reject();
    });
    action("insert-door");
    clickWorld({1.0,0.0});
    auto doors=roomOpenings(document.room(),0);
    check(addedDoor && doors.size()==1 && !doors[0].ref.window,"real Insert tool adds a door to the wall clicked in Plan");
    bool changedDoor=false;
    QTimer::singleShot(150,&window,[&] {
        auto *editor=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!editor || editor->objectName()!="opening-editor") return;
        auto *width=editor->findChild<QDoubleSpinBox *>("opening-width");
        auto *controls=editor->findChild<QDialogButtonBox *>();
        typeNumber(width,"1000");
        QTest::mouseClick(controls->button(QDialogButtonBox::Apply),Qt::LeftButton);
        changedDoor=true;
        if (editor->isVisible()) editor->reject();
    });
    QTest::mouseDClick(plan,Qt::LeftButton,{},plan->fromWorld({1.0,0}).toPoint());
    doors=roomOpenings(document.room(),0);
    check(changedDoor && doors.size()==1 && std::abs(doors[0].data.value("width").toDouble()-1)<.0001,
          "double-click the opening and edit its width with native controls");
    QTest::qWait(160);
    if (auto *action=window.findChild<QAction *>("check-door-sweep")) action->trigger();
    const auto sweep=doors.isEmpty()?DoorCheck{}:checkDoor(document.room(),document.objects(),doors[0]);
    qInfo().noquote()<<window.statusBar()->currentMessage();
    check(sweep.degrees>0 && sweep.degrees<90 && window.statusBar()->currentMessage().contains("Partition"),
          "door sweep reports first contact with the partition before 90°");
    check(frame("10-door-contact"),"capture door diagnostic");
    QTimer::singleShot(140,&window,[&] {
        if (auto *editor=qobject_cast<QInputDialog *>(QApplication::activeModalWidget())) editor->accept();
    });
    action("check-passage");
    check(window.statusBar()->currentMessage().contains("passage") || window.statusBar()->currentMessage().contains("reachable"),
          "passage width dialog runs the doorway-connected analysis");
    check(frame("11-passage"),"capture passage diagnostic");

    clickWorld({2.6,0});
    bool previewed=false,invalidated=false;
    QTimer::singleShot(150,&window,[&] {
        auto *editor=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!editor || editor->objectName()!="measurement-editor") return;
        auto *reading=editor->findChild<QDoubleSpinBox *>("measurement-reading");
        auto *controls=editor->findChild<QDialogButtonBox *>();
        auto *apply=controls->button(QDialogButtonBox::Apply);
        QPushButton *preview=nullptr;
        for (auto *button : controls->buttons())
            if (button->text()=="Preview") preview=qobject_cast<QPushButton *>(button);
        if (!preview) { editor->reject(); return; }
        typeNumber(reading,"4300");
        QTest::mouseClick(preview,Qt::LeftButton);
        previewed=apply->isEnabled();
        typeNumber(reading,"4450");
        QTest::keyClick(reading->findChild<QLineEdit *>(),Qt::Key_Tab);
        invalidated=!apply->isEnabled();
        QTest::mouseClick(preview,Qt::LeftButton);
        QTest::mouseClick(apply,Qt::LeftButton);
        if (editor->isVisible()) editor->reject();
    });
    action("assign-measurement");
    check(previewed && invalidated && std::abs(insideEdge(document.room(),0).length()-4.45)<.0001,
          "measurement stays assigned to the wall and stale preview cannot apply after Tab");

    QFile fixture(":/assets/furniture-cm.glb");
    const auto importedFixture=fixture.open(QIODevice::ReadOnly)?fixture.readAll():QByteArray{};
    QString glbError;
    const auto importedRoots=readGlb(importedFixture,&glbError);
    check(importedRoots.size()==2 && !importedRoots.first().mesh.isEmpty(),"decode prior-version synthetic furniture GLB");
    auto count=document.objects().size();
    auto imported=document.addImported(importedFixture,1,.01,&glbError);
    check(imported && document.objects().size()==count+1 && document.selectedObject().value("kind")=="import",
          "import furniture in source centimetres into clear floor space");
    const auto includingAsset=out.filePath("embedded-room.kriv");
    check(window.savePath(includingAsset) && window.openPath(includingAsset) &&
          !document.data().value("assets").toObject().isEmpty(),"embedded asset reopens with no external source file");
    chooseView(window,2);
    check(view->ready() && frame("12-embedded-glb"),"capture rendered embedded GLB after reopen");

    check(window.openPath(":/assets/demo.kriv"),"return to furnished room for 3D picking");
    chooseView(window,2);
    QJsonObject arm;
    for (const auto &value : document.objects())
        if (value.toObject().value("kind")=="chair") { arm=value.toObject(); break; }
    const QVector3D armCenter(arm.value("x").toDouble(),0,arm.value("z").toDouble());
    const auto upper=view->project(armCenter+QVector3D(0,.66f,0));
    QPoint back;
    bool picked=false;
    for (int y=-24;!picked && y<=10;y+=4) for (int x=-30;!picked && x<=30;x+=4) {
        const auto pixel=(upper+QPointF(x,y)).toPoint();
        QTest::mouseClick(view,Qt::LeftButton,{},pixel);
        if (document.selection()==arm.value("id").toString()) { picked=true; back=pixel; }
    }
    check(picked,"click chair geometry above its footprint in Rendered");
    if (picked) {
        const auto cameraBefore=view->cameraPosition();
        const auto state=document.data();
        QTest::mousePress(view,Qt::LeftButton,{},back);
        const auto end=back+(view->project(armCenter+QVector3D(.65f,0,.35f))-view->project(armCenter)).toPoint();
        QMouseEvent move(QEvent::MouseMove,end,view->mapToGlobal(end),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(view,&move);
        QTest::mouseRelease(view,Qt::LeftButton,{},end);
        check(document.data()!=state && view->cameraPosition()==cameraBefore && document.fits(document.selectedObject()),
              "left drag moves the chair with snap and collision while the camera stays put");
        check(frame("13-picked-and-moved"),"capture chair selected after moving in Rendered");
        document.undo.undo();
    }

    const auto beforeNodes=view->grabFramebuffer();
    auto graph=defaultLightGraph();
    auto graphNodes=graph.value("nodes").toArray();
    for (int i=0;i<graphNodes.size();++i) {
        auto node=graphNodes[i].toObject();
        if (node.value("kind")=="gain") { node.insert("gain",.25); node.insert("x",256); }
        if (node.value("kind")=="temperature") node.insert("kelvin",3150);
        graphNodes.replace(i,node);
    }
    graph.insert("nodes",graphNodes);
    const int graphEdit=document.undo.index();
    check(document.setLightGraph(graph) && std::abs(evaluateLightGraph(document.room()).gain-.25)<.0001 &&
          evaluateLightGraph(document.room()).kelvin==3150, "graph data driving Blender exchanges evaluates to the intended light");
    QTest::qWait(220);
    check(view->grabFramebuffer()!=beforeNodes && document.undo.index()==graphEdit+1,
          "applied light graph changes the live frame in one history step");
    check(frame("14-applied-blender-light"),"capture the room after the Blender light graph values apply");
    auto cyclic=graph;
    auto links=cyclic.value("links").toObject();
    links.insert("gain","gain");
    cyclic.insert("links",links);
    check(!document.setLightGraph(cyclic),"graph bridge rejects loops without making an edit");
    action("edit-undo");
    check(!document.room().contains("lightGraph") && std::abs(evaluateLightGraph(document.room()).gain-1)<.0001,
          "Undo restores the previous key light");
    action("edit-redo");
    const auto graphRoom=out.filePath("light-graph-room.kriv");
    check(window.savePath(graphRoom) && window.openPath(graphRoom) && document.room().value("lightGraph")==graph,
          "graph values, links, and positions survive save and reopen");
    check(view->exportBlender(out.filePath("light-graph-room.glb"),nullptr),
          "export scene with connected light graph metadata");
    const auto beforeCut=view->grabFramebuffer();
    QTimer::singleShot(140,&window,[&] {
        auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        if (auto *toggle=dialog->findChild<QCheckBox *>()) QTest::mouseClick(toggle,Qt::LeftButton,{},QPoint(7,toggle->height()/2));
        if (auto *buttons=dialog->findChild<QDialogButtonBox *>()) QTest::mouseClick(buttons->button(QDialogButtonBox::Ok),Qt::LeftButton);
    });
    action("section-plane");
    QTest::qWait(150);
    check(document.room().value("section").toObject().value("enabled").toBool() &&
          view->grabFramebuffer()!=beforeCut,"exact section plane clips the same live 3D room");
    check(frame("15-section"),"capture real 3D clipping section");

    Document geometry;
    QString issue;
    const QPolygonF axis{{0,0},{4,0},{4,3},{0,3}};
    const bool prepared=geometry.newRoom(axis,&issue) &&
        geometry.addPartition({0,1.0},{4,1.0},&issue) &&
        geometry.addPartition({4,3},{3,2.0},&issue);
    bool movedRight=prepared && geometry.resizeWall(0,4.05,&issue);
    auto partitions=geometry.room().value("partitions").toArray();
    auto join=[&](int index,const char *key) {return point(partitions.at(index).toObject().value(key));};
    auto near=[](QPointF first,QPointF second){return QLineF(first,second).length()<.0001;};
    check(movedRight && near(join(0,"a"),{0,1}) && near(join(0,"b"),{4.25,1}) &&
          near(join(1,"a"),{4.25,3}) && near(join(1,"b"),{3,2}),
          "right edge and corner follow while wall on opposite side and free end stay put");
    geometry.undo.undo();
    const bool movedLeft=geometry.resizeWall(2,4.05,&issue);
    partitions=geometry.room().value("partitions").toArray();
    check(movedLeft && near(join(0,"a"),{-.25,1}) && near(join(0,"b"),{4,1}) && near(join(1,"a"),{4,3}),
          "opposite resize carries only the join on the moved left edge");

    Document collision;
    const bool collisionReady=collision.newRoom(axis,&issue) &&
        collision.addPartition({4,3},{.5,2.0},&issue) &&
        collision.place(collision.candidate("stool",{1.2,2.6}));
    const auto collisionBefore=collision.data();
    const int collisionIndex=collision.undo.index();
    const auto collisionChange=collision.resizeWall(0,1.85,&issue);
    if (!collisionReady || collisionChange) qInfo()<<"collision fixture"<<collisionReady<<"resize"<<collisionChange<<issue;
    check(collisionReady && !collisionChange && issue.contains("Stool") && collisionBefore==collision.data() && collision.undo.index()==collisionIndex,
          "wall resize that carries the partition into furniture is rejected before history");

    qInfo()<<"RESULT"<<passed<<"passed"<<failed<<"failed";
    return failed?1:0;
}
}

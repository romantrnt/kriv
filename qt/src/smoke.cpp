#include "user_settings.hpp"
#include <QLocale>
#include <QAction>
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
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QScreen>
#include <QStatusBar>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QTabBar>
#include <QTabWidget>
#include <QTreeWidget>
#include <QtEndian>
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
        if (button->defaultAction()==action && button->isVisible()) return button;
    return nullptr;
}
void clickTool(Window &window,QAction *action) {
    if (!action) return;
    if (auto *button=buttonFor(window,action)) QTest::mouseClick(button,Qt::LeftButton);
    else if (action->objectName()=="swap-plan-3d") {
        const bool plan=window.viewMode()==ViewMode::Plan;
        QWidget *canvas=plan?static_cast<QWidget *>(window.plan()):static_cast<QWidget *>(window.viewport());
        canvas->setFocus();QTest::qWait(40);
        QTest::keyClick(canvas,Qt::Key_1,plan?Qt::ControlModifier:Qt::NoModifier);
    } else if (action==window.drawAction() || action==window.partitionAction()) {
        window.plan()->setFocus();QTest::qWait(40);
        QTest::keyClick(window.plan(),action==window.drawAction()?Qt::Key_D:Qt::Key_P);
    } else action->trigger(); // Current View menu dock toggles.
}
void chooseView(Window &window,int index) {
    const auto swap=window.findChild<QAction *>("swap-plan-3d");
    if ((index==0)!=(window.viewMode()==ViewMode::Plan)) {
        clickTool(window,swap);
        QTest::qWait(110);
    }
    if (index!=0) {
        const char *ids[]={"","view-solid","view-rendered","view-wireframe","view-material"};
        const auto action=window.findChild<QAction *>(ids[index]);
        if (auto *button=buttonFor(window,action)) QTest::mouseClick(button,Qt::LeftButton);
    }
    QTest::qWait(150);
}
void chooseProperties(Window &window,int tab) {
    auto *tabs=window.findChild<QTabWidget *>("properties-tabs");
    if (tabs && tabs->tabBar()->isVisible()) QTest::mouseClick(tabs->tabBar(),Qt::LeftButton,{},tabs->tabBar()->tabRect(tab).center());
}
QJsonObject glbMetadata(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const auto header=file.read(20);
    if (header.size()!=20 || header.first(4)!="glTF") return {};
    return QJsonDocument::fromJson(file.read(qFromLittleEndian<quint32>(header.constData()+12))).object();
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
    window.raise();window.activateWindow();
    if(!QTest::qWaitForWindowActive(&window,1500))return 1;
    auto *plan=window.plan();
    auto *view=window.viewport();
    auto &document=window.document();
    // This fixture exercises snapping, collisions and room bounds explicitly.
    auto *policy=window.findChild<QAction *>("placement-policy");
    if (!policy) return 1;
    policy->setChecked(true);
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
    auto *entry=window.findChild<QComboBox *>("editor-kind");
    if (!entry || !entry->isVisible()) { qCritical()<<"Missing editor selector"; return 1; }
    const auto switchX=entry->mapTo(&window,QPoint()).x();
    clickTool(window,window.propertiesDock()->toggleViewAction());
    QTest::qWait(230);
    check(window.propertiesDock()->isVisible() && !window.shadingControls()->isVisible() &&
          switchX==entry->mapTo(&window,QPoint()).x(),
          "Properties leaves the Plan entry anchored and shading off the drawing canvas");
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
    chooseView(window,3);
    const auto wireframe=view->grabFramebuffer();
    check(window.viewMode()==ViewMode::Wireframe && wireframe!=solid,"the Wireframe button draws actual mesh edges");
    check(frame("03a-wireframe"),"capture Wireframe and the viewport shading row");
    chooseView(window,4);
    const auto material=view->grabFramebuffer();
    check(window.viewMode()==ViewMode::MaterialPreview && material!=solid && material!=wireframe,
          "Material Preview uses an independent studio rig");
    clickTool(window,window.propertiesDock()->toggleViewAction());
    QTest::qWait(230);
    const auto *shading=window.shadingControls();
    check(shading->isVisible() && shading->mapTo(&window,shading->rect().topRight()).x()==view->mapTo(&window,view->rect().topRight()).x(),
          "shading buttons remain anchored to the viewport with Properties open");
    clickTool(window,window.propertiesDock()->toggleViewAction());
    chooseView(window,2);
    const auto rendered=view->grabFramebuffer();
    check(window.viewMode()==ViewMode::Rendered && !rendered.isNull() && solid!=rendered,
          "same viewport switches to independently shaded Rendered view");
    check(document.selection()==selected && view->cameraPosition()==camera,"selection and camera survive Solid to Rendered");
    check(frame("04-rendered"),"capture Rendered");
    qInfo()<<"renderer"<<view->gpu()<<"vertices"<<view->vertexCount()<<"CPU submit ms"<<view->cpuPaintMs();
    check(view->exportBlender(out.filePath("living-room.glb"),nullptr),"export actual rendered room to standard Blender GLB");
    QFile exported(out.filePath("living-room.glb"));
    const auto roots=exported.open(QIODevice::ReadOnly)?readGlb(exported.readAll()):QVector<GlbRoot>{};
    int backwards=0;
    double wallCapArea=0.0;
    const auto ceiling=document.room().value("height").toDouble();
    for (const auto &root : roots) for (int i=0;i+2<root.mesh.size();i+=3) {
        const auto &a=root.mesh[i], &b=root.mesh[i+1], &c=root.mesh[i+2];
        const auto edge=QVector3D(b.x-a.x,b.y-a.y,b.z-a.z), side=QVector3D(c.x-a.x,c.y-a.y,c.z-a.z);
        const auto normal=QVector3D(a.nx+b.nx+c.nx,a.ny+b.ny+c.ny,a.nz+b.nz+c.nz);
        const auto face=QVector3D::crossProduct(edge,side);
        if (QVector3D::dotProduct(face,normal)<-1e-8) ++backwards;
        if (root.architecture && normal.y()>2.999f &&
            std::abs(a.y-ceiling)<1e-5 && std::abs(b.y-ceiling)<1e-5 && std::abs(c.y-ceiling)<1e-5)
            wallCapArea+=std::abs(face.y())*.5;
    }
    check(roots.size()>=30 && backwards==0,"exported furniture front faces agree with their lighting normals");
    // The startup example has 22 m of 240 mm outer walls and six right-angle joints.
    check(std::abs(wallCapArea-(22.0*.24-6*.12*.12))<1e-5,
          "exported concave room keeps one layer of top coverage, including the cutaway walls");
    chooseView(window,0);
    check(window.viewMode()==ViewMode::Plan && document.selection()==selected,"returning to Plan keeps selection");
    clickTool(window,window.findChild<QAction *>("swap-plan-3d"));
    check(window.viewMode()==ViewMode::Rendered && document.selection()==selected && view->cameraPosition()==camera,
          "Ctrl+1 restores the last shading, camera and selection");
    chooseView(window,0);

    auto *outliner=window.findChild<QDockWidget *>("outliner");
    auto *tree=window.findChild<QTreeWidget *>("scene-tree");
    outliner->toggleViewAction()->trigger();
    clickTool(window,window.propertiesDock()->toggleViewAction());
    QTest::qWait(230);
    auto *furniture=tree->topLevelItem(0)->child(1);
    check(tree->currentItem()==furniture->child(0),"scene selection is reflected in the Outliner");
    auto *chair=furniture->child(2);
    QTest::mouseClick(tree->viewport(),Qt::LeftButton,{},tree->visualItemRect(chair).center());
    check(document.selection()==chair->data(0,Qt::UserRole).toString(),"tree selection activates the same object and Item properties");
    auto *heading=window.findChild<QToolButton *>("item-transform-section");
    auto *itemX=window.findChild<QDoubleSpinBox *>("item-transform-x");
    QTest::mouseClick(heading,Qt::LeftButton);
    const auto collapsed=!itemX->isVisible();
    QTest::mouseClick(heading,Qt::LeftButton);
    auto *itemInput=itemX->findChild<QLineEdit *>();
    itemInput->setFocus();
    QTest::keyClick(itemInput,Qt::Key_A,Qt::ControlModifier);
    QTest::keyClicks(itemInput,itemX->locale().toString(-.11*displayUnitScale(),'f',2));
    QTest::keyClick(itemInput,Qt::Key_Return);
    const auto transformApplied=std::abs(document.selectedObject().value("x").toDouble()+.11)<.0001;
    document.undo.undo();
    check(collapsed && itemX->isVisible() && transformApplied && document.data()==sample,
          "nested Transform panel collapses, edits exact position, and supports one Undo");
    check(frame("04a-outliner-properties"),"capture synchronized Outliner and contextual properties");
    clickTool(window,window.propertiesDock()->toggleViewAction());
    outliner->toggleViewAction()->trigger();
    const auto copy=out.filePath("unchanged-example.kriv");
    check(window.savePath(copy) && fileObject(copy)==sample,"example round-trip preserves every JSON field");
    qInfo()<<"example save ms"<<window.lastSaveMs();

    chooseView(window,2);
    clickTool(window,window.propertiesDock()->toggleViewAction());
    chooseProperties(window,2);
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
    const auto areaBase=document.room();
    const auto stripBetween=[](QPointF a,QPointF b) {
        return QJsonObject{{"a",jsonPoint(a)},{"b",jsonPoint(b)}};
    };
    const auto withPartitions=[](QJsonObject room,const QJsonArray &parts) {
        room.insert("partitions",parts);
        return room;
    };
    const auto areaIs=[](const QJsonObject &room,double value) {
        return std::abs(finishedArea(room)-value)<.000001;
    };
    check(areaIs(withPartitions(areaBase,{stripBetween({1.2,.3},{1.2,1.1})}),10.48),
          "an interior partition subtracts 0.16 m² from 10.64 m²");
    check(areaIs(withPartitions(areaBase,{stripBetween({1,1},{1.6,1.8})}),10.44),
          "a diagonal one-metre partition subtracts exactly 0.20 m²");
    const auto horizontal=stripBetween({1,1.5},{3,1.5});
    const auto vertical=stripBetween({2,.7},{2,2.3});
    check(areaIs(withPartitions(areaBase,{horizontal,vertical}),9.96) &&
          areaIs(withPartitions(areaBase,{vertical,horizontal,stripBetween({3,1.5},{1,1.5})}),9.96),
          "intersecting and coincident walls deduct their union in either ordering");
    check(areaIs(withPartitions(areaBase,{stripBetween({0,1.5},{2,1.5})}),10.26),
          "a wall joined to the outer centre line subtracts only its finished-floor overlap");
    check(areaIs(withPartitions(areaBase,{stripBetween({0,1.5},{4,1.5})}),9.88),
          "a wall dividing the room preserves both disjoint finished-floor components");
    auto throughDoor=horizontal;
    throughDoor.insert("door",QJsonObject{{"width",.9},{"offset",1},{"height",2.05},{"angle",65}});
    auto atEntry=areaBase;
    atEntry.insert("doors",QJsonArray{QJsonObject{{"wall",0},{"width",.9},{"offset",2},{"height",2.05}}});
    check(areaIs(atEntry,10.64) && areaIs(withPartitions(atEntry,{throughDoor}),10.42),
          "area includes interior door thresholds and respects the exterior finished boundary");

    const QJsonArray niche{jsonPoint({0,0}),jsonPoint({4,0}),jsonPoint({4,1.6}),
                            jsonPoint({2.5,1.6}),jsonPoint({2.5,3}),jsonPoint({0,3})};
    QJsonArray reverseNiche;
    for (qsizetype i=niche.size();i>0;--i) reverseNiche.append(niche[i-1]);
    auto concave=withPartitions(areaBase,{stripBetween({2,.7},{2,2.1})});
    concave.insert("points",niche);
    auto reversed=concave;
    reversed.insert("points",reverseNiche);
    check(areaIs(concave,8.26) && areaIs(reversed,8.26),
          "a recessed room and interior partition measure the same clockwise and counterclockwise");
    auto angled=withPartitions(areaBase,{stripBetween({.7,.5},{1.3,1.3})});
    angled.insert("points",QJsonArray{jsonPoint({0,0}),jsonPoint({4,0}),jsonPoint({0,3})});
    check(areaIs(angled,4.66),"an oblique perimeter preserves the exact inward offset and diagonal partition area");
    const auto axes=outline(document.room());
    clickTool(window,window.propertiesDock()->toggleViewAction());
    chooseProperties(window,0);
    if (auto *thickness=window.findChild<QDoubleSpinBox *>("wall-thickness")) {
        auto *line=thickness->findChild<QLineEdit *>();
        line->setFocus();
        QTest::keyClick(line,Qt::Key_A,Qt::ControlModifier);
        QTest::keyClicks(line,thickness->locale().toString(.30*displayUnitScale(),'f',thickness->decimals()));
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
    const auto *areaSummary=window.findChild<QLabel *>("finished-area-summary");
    const auto *areaMetrics=window.findChild<QLabel *>("finished-area-metrics");
    check(areaSummary && areaMetrics && areaSummary->text().contains("10.27 m²") &&
          areaMetrics->text().contains("10.27 m²"),"status bar and Room properties report the same reduced area");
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
    window.raise();window.activateWindow();
    check(QTest::qWaitForWindowActive(&window,1500),"D has focus after cancelling replacement");
    dialogUsed=0;
    QTimer cancelDraw;
    cancelDraw.setSingleShot(true);
    QObject::connect(&cancelDraw,&QTimer::timeout,&window,[&]{dialogUsed=activateDialogButton(QMessageBox::Cancel);});
    cancelDraw.start(250);
    clickTool(window,window.drawAction());
    cancelDraw.stop();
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
    bool previewed=false,invalidated=false,measurementAnchored=false;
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
        auto pos=[&] {return QPair(preview->mapToGlobal(QPoint()),apply->mapToGlobal(QPoint()));};
        const auto original=pos();
        editor->grab().save(out.filePath("measurement-prompt.png"));
        typeNumber(reading,"250");
        QTest::mouseClick(preview,Qt::LeftButton);
        QTest::qWait(60);
        const auto rejected=!apply->isEnabled() && original==pos();
        editor->grab().save(out.filePath("measurement-error.png"));
        typeNumber(reading,"4300");
        QTest::mouseClick(preview,Qt::LeftButton);
        QTest::qWait(60);
        previewed=apply->isEnabled();
        measurementAnchored=rejected && original==pos();
        editor->grab().save(out.filePath("measurement-preview.png"));
        typeNumber(reading,"4450");
        QTest::keyClick(reading->findChild<QLineEdit *>(),Qt::Key_Tab);
        invalidated=!apply->isEnabled() && original==pos();
        QTest::mouseClick(preview,Qt::LeftButton);
        QTest::mouseClick(apply,Qt::LeftButton);
        if (editor->isVisible()) editor->reject();
    });
    action("assign-measurement");
    check(previewed && invalidated && std::abs(insideEdge(document.room(),0).length()-4.45)<.0001,
          "measurement stays assigned to the wall and stale preview cannot apply after Tab");
    check(measurementAnchored,"Preview and Apply stay fixed across prompt, error and accepted measurement");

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
        // Planner resolves the actual surface under the cursor. Aim at bare floor,
        // not a screen delta measured at the height of the chair back.
        const auto end=view->project({1.f,0,.35f}).toPoint();
        QMouseEvent move(QEvent::MouseMove,end,view->mapToGlobal(end),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(view,&move);
        const auto preview=view->placementPreview();
        check(!preview.isEmpty() && document.canPlace(preview,&glbError) && preview.value("y").toDouble()==0,
              "Planner previews a clear floor drop from the chair back");
        QTest::mouseRelease(view,Qt::LeftButton,{},end);
        check(document.selectedObject()==preview && document.data()!=state && view->cameraPosition()==cameraBefore && document.fits(document.selectedObject()),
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
    auto clampGraph=graph;
    auto guarded=graphNodes;
    auto gainNode=guarded[1].toObject();
    gainNode.insert("gain",2.5);
    gainNode.insert("clamp",true);
    guarded.replace(1,gainNode);
    clampGraph.insert("nodes",guarded);
    const auto clampPath=out.filePath("clamp-room.kriv");
    const auto clampedExport=out.filePath("clamp-room.glb");
    check(document.setLightGraph(clampGraph) && evaluateLightGraph(document.room()).gain==1 &&
          window.savePath(clampPath) && window.openPath(clampPath) && document.room().value("lightGraph")==clampGraph,
          "Blender 1 × 2.5 with Clamp evaluates to 1 and preserves its flag after reopen");
    view->exportBlender(clampedExport,nullptr);
    const auto standard=glbMetadata(clampedExport).value("extensions").toObject().value("KHR_lights_punctual").toObject()
        .value("lights").toArray().at(0).toObject();
    check(standard.value("intensity")==1944 && standard.value("extras").toObject().value("krivNominalLux")==1944,
          "flattened glTF has 1944 lux for clamped daylight and retains nominal intensity");
    auto downstream=clampGraph;
    auto following=guarded;
    following.append(QJsonObject{{"id","after-clamp"},{"kind","gain"},{"gain",.5},{"kelvin",4700}});
    downstream.insert("nodes",following);
    auto routing=downstream.value("links").toObject();
    routing.insert("after-clamp","gain");
    routing.insert("output","after-clamp");
    downstream.insert("links",routing);
    check(evaluateLightGraph({{"lightGraph",downstream}}).gain==.5,
          "Clamp applies at the native node before a downstream Multiply");
    gainNode.insert("clamp",false);
    guarded.replace(1,gainNode);
    auto unrestricted=clampGraph;
    unrestricted.insert("nodes",guarded);
    check(document.setLightGraph(unrestricted) && evaluateLightGraph(document.room()).gain==2.5,
          "unchecking Clamp restores normal multiplication");
    auto invalid=unrestricted;
    gainNode.insert("clamp","true");
    guarded.replace(1,gainNode);
    invalid.insert("nodes",guarded);
    const auto indexBeforeInvalid=document.undo.index();
    check(!document.setLightGraph(invalid) && document.undo.index()==indexBeforeInvalid &&
          document.room().value("lightGraph")==unrestricted,"invalid Clamp type leaves graph and undo stack intact");
    action("edit-undo");
    check(document.room().value("lightGraph")==clampGraph && evaluateLightGraph(document.room()).gain==1,
          "one Undo restores both the Clamp flag and clamped output");

    const auto beforeCut=view->grabFramebuffer();
    const auto uncutData=document.data();
    const auto uncutIndex=document.undo.index();
    action("section-plane");
    QTest::qWait(150);
    auto *distance=window.findChild<QDoubleSpinBox *>("section-offset");
    if(distance)distance->setValue(.12*displayUnitScale());
    QTest::qWait(150);
    check(distance && distance->suffix()==displayUnitSuffix() && view->wallMode()==Viewport::Section && std::abs(view->sectionOffset()-.12)<.00001 &&
          document.data()==uncutData && document.undo.index()==uncutIndex &&
          view->grabFramebuffer()!=beforeCut,"120 mm section clips only the live 3D room, with no document edit");
    check(frame("15-section"),"capture real 3D clipping section");
    view->setWallMode(Viewport::ByAngle);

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

    QFile texturedFixture(":/assets/woven-chair.glb");
    const auto source=texturedFixture.open(QIODevice::ReadOnly)?texturedFixture.readAll():QByteArray{};
    const auto sourceRoots=readGlb(source);
    auto texturedMaterial=[](const GlbRoot &root) {
        for (const auto &v : root.mesh) {
            if (v.appearance>=0 && !root.materials[v.appearance].texture.bytes.isEmpty())
                return root.materials[v.appearance].texture.bytes;
        }
        return QByteArray{};
    };
    const auto fabric=sourceRoots.isEmpty()?QByteArray{}:texturedMaterial(sourceRoots.first());
    check(!fabric.isEmpty(),"Blender fixture decodes its embedded base-colour image and UV mesh");
    QVector<GlbRoot> noUv;
    if (!sourceRoots.isEmpty()) {
        const auto jsonSize=qFromLittleEndian<quint32>(source.constData()+12);
        auto unmapped=source;
        const auto json=source.mid(20,jsonSize).replace("TEXCOORD_0","TEXCOORD_1");
        unmapped.replace(20,jsonSize,json);
        noUv=readGlb(unmapped);
    }
    check(!noUv.isEmpty() && texturedMaterial(noUv.first()).isEmpty() && !noUv.first().materialNotices.isEmpty() &&
          noUv.first().mesh.size()==sourceRoots.first().mesh.size(),
          "missing UV0 keeps geometry and material colours and reports the texture fallback");
    document.newModel();
    const bool upholstered=document.newRoom(axis,&issue) && document.addImported(source,0,1,&issue);
    check(upholstered && document.selectedObject().value("kind")=="import","embed the textured chair in the current room");
    const auto texturedRoom=out.filePath("woven-chair-room.kriv");
    const auto beforeReopen=document.objects();
    check(upholstered && window.savePath(texturedRoom) && window.openPath(texturedRoom) && document.objects()==beforeReopen,
          "reopen the original embedded asset with its placement");
    window.setViewMode(ViewMode::MaterialPreview);
    QTest::qWait(180);
    check(view->ready() && frame("16-material-preview"),"capture Material Preview with textured furniture and parquet");
    window.setViewMode(ViewMode::Rendered);
    QTest::qWait(170);
    check(view->ready() && frame("17-textured-rendered"),"capture Rendered with the same textured furniture");
    const auto sceneFile=out.filePath("textured-room.glb");
    check(view->exportBlender(sceneFile,&issue),"export the current textured room to GLB");
    QFile exportedTextures(sceneFile);
    const auto transferred=exportedTextures.open(QIODevice::ReadOnly)?readGlb(exportedTextures.readAll()):QVector<GlbRoot>{};
    bool keptFabric=false,keptParquet=false;
    for (const auto &root : transferred) {
        if (root.name=="Woven lounge chair") keptFabric=!fabric.isEmpty() && texturedMaterial(root)==fabric;
        if (root.architecture && !texturedMaterial(root).isEmpty()) keptParquet=true;
    }
    check(keptFabric && keptParquet,"export embeds byte-identical chair fabric and textured parquet");

    const auto original=document.objects().first().toObject();
    const auto assetBefore=document.data().value("assets");
    const auto importedId=original.value("id").toString();
    auto enterMaterial=[&](const QString &colour,const QString &roughness) {
        window.propertiesDock()->show();
        auto *tint=window.findChild<QLineEdit *>("furniture-tint");
        auto *field=window.findChild<QDoubleSpinBox *>("furniture-roughness");
        if (!tint || !field || !tint->isVisible() || !field->isVisible()) return false;
        auto enter=[](QLineEdit *entry,const QString &value) {
            entry->setFocus();
            QTest::keyClick(entry,Qt::Key_A,Qt::ControlModifier);
            QTest::keyClicks(entry,value);
            QTest::keyClick(entry,Qt::Key_Return);
        };
        enter(tint,colour);
        auto *value=field->findChild<QLineEdit *>();
        if (!value) return false;
        enter(value,roughness);
        return true;
    };
    document.select(importedId);
    window.propertiesDock()->show();
    QTest::qWait(140);
    const auto initialFrame=view->grabFramebuffer();
    const auto startIndex=document.undo.index();
    const bool changed=enterMaterial("#c7a8ff","0.24");
    const QJsonObject expectedFinish{{"tint","#c7a8ff"},{"roughness",.24}};
    auto changedObject=document.selectedObject();
    const bool usesFinish=changedObject.take("furnitureFinish").toObject()==expectedFinish;
    check(changed && usesFinish && changedObject==original && document.data().value("assets")==assetBefore &&
          document.undo.index()==startIndex+2,"Item controls add two undoable edits without changing mesh, source GLB or placement");
    QTest::qWait(170);
    check(view->grabFramebuffer()!=initialFrame && frame("18-material-edited"),"material changes the live Rendered frame");
    action("edit-undo");
    check(document.selectedObject().value("furnitureFinish").toObject()==QJsonObject{{"tint","#c7a8ff"}},
          "Undo restores original slot roughness while keeping the tint");
    action("edit-redo");
    check(document.selectedObject().value("furnitureFinish").toObject()==expectedFinish,"Redo restores the roughness override");

    const auto savedFinish=out.filePath("furniture-material.kriv");
    check(window.savePath(savedFinish) && window.openPath(savedFinish),"save and reopen the edited furniture material");
    document.select(importedId);
    check(document.selectedObject().value("furnitureFinish").toObject()==expectedFinish &&
          document.data().value("assets")==assetBefore,"reopened item keeps the overlay and the original asset bytes");

    auto *reset=window.findChild<QPushButton *>("furniture-reset-material");
    const auto resetIndex=document.undo.index();
    if (reset) QTest::mouseClick(reset,Qt::LeftButton);
    check(reset && document.selectedObject()==original && document.undo.index()==resetIndex+1,
          "Reset material removes only the overlay in one history entry");
    action("edit-undo");
    check(document.selectedObject().value("furnitureFinish").toObject()==expectedFinish,"one Undo restores both material controls after Reset");
    action("edit-redo");
    check(document.selectedObject()==original,"Redo restores the original material again");
    action("edit-undo");

    const bool placedChair=document.place(document.candidate("chair",{.65,.6}));
    check(placedChair && enterMaterial("#ffb2ab","0.36") &&
          document.selectedObject().value("furnitureFinish").toObject()==QJsonObject{{"tint","#ffb2ab"},{"roughness",.36}},
          "the same Item controls edit built-in furniture");
    const auto mixedMaterials=out.filePath("furniture-materials.glb");
    check(view->exportBlender(mixedMaterials,&issue),"export the imported and catalog materials in one GLB");
    QFile mixedExport(mixedMaterials);
    const auto exportedRoots=mixedExport.open(QIODevice::ReadOnly)?readGlb(mixedExport.readAll()):QVector<GlbRoot>{};
    bool importedRoughness=false,catalogRoughness=false;
    for (const auto &root : exportedRoots) {
        for (const auto &v : root.mesh) {
            if (v.appearance<0) continue;
            const auto &look=root.materials[v.appearance];
            if (root.name=="Woven lounge chair" && look.texture.bytes==fabric)
                importedRoughness=std::abs(look.roughness-.24f)<1e-6 && look.baseColor.y()<.5f;
            if (root.name=="Armchair")
                catalogRoughness=std::abs(look.roughness-.36f)<1e-6 && look.baseColor.y()<.5f;
        }
    }
    check(importedRoughness && catalogRoughness,"GLB carries both effective finishes and the original chair texture");


    qInfo()<<"RESULT"<<passed<<"passed"<<failed<<"failed";
    return failed?1:0;
}
}

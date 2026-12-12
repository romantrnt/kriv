#include "window.hpp"
#include "plan.hpp"
#include "viewport.hpp"
#include <QApplication>
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QFile>
#include <QJsonDocument>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeData>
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
    window.resize(available.boundedTo(QSize(1260,820))-QSize(available.width()<1000?24:0,available.height()<820?35:0));
    QTest::qWait(300);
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
    qInfo()<<"RESULT"<<passed<<"passed"<<failed<<"failed";
    return failed?1:0;
}
}

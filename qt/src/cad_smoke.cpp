#include "user_settings.hpp"
#include <QLocale>
#include <QAction>
#include "window.hpp"
#include "cad.hpp"
#include "plan.hpp"
#include "viewport.hpp"
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QDockWidget>
#include <QFile>
#include <QHeaderView>
#include <QLineEdit>
#include <QPushButton>
#include <QStatusBar>
#include <QTest>
#include <QTimer>
#include <QTreeWidget>
#include <numbers>

namespace kriv {
int runCadSmoke(Window &window,const QString &evidence) {
    QDir out(evidence);
    if (!out.mkpath(".")) return 1;
    auto &document=window.document();
    // This fixture exercises snapping, collisions and room bounds explicitly.
    auto *policy=window.findChild<QAction *>("placement-policy");
    if (!policy) return 1;
    policy->setChecked(true);
    int good=0,bad=0;
    auto check=[&](bool pass,const char *label) {
        qInfo().noquote()<<(pass?"PASS":"FAIL")<<label;
        pass?++good:++bad;
    };
    auto action=[&](const char *name) {
        if (auto *a=window.findChild<QAction *>(name);a && a->isEnabled()) { a->trigger();return true; }
        return false;
    };
    auto shot=[&](const char *name){
        QTest::qWait(180);
        return window.grab().save(out.filePath(name));
    };
    auto cad=[&]{return document.selectedObject().value("cad").toObject();};
    auto close=[](double a,double b){return std::abs(a-b)<.002;};
    auto performDialog=[&](const char *name,const char *field,double value) {
        bool ran=false;
        QTimer timer;
        timer.setSingleShot(true);
        QObject::connect(&timer,&QTimer::timeout,&timer,[&]{
            auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (dialog) {
                auto *spin=dialog->findChild<QDoubleSpinBox *>(field);
                auto *ok=dialog->findChild<QDialogButtonBox *>();
                if (spin && ok) {
                    spin->setValue(value);
                    QTest::mouseClick(ok->button(QDialogButtonBox::Ok),Qt::LeftButton);
                    ran=!dialog->isVisible();
                }
                if (!ran) dialog->reject();
            }
        });
        timer.start(90);
        return action(name) && ran;
    };
    check(action("new-empty-model") && outline(document.room()).isEmpty(),"new empty model in the same Plan");
    auto *plan=window.plan();
    check(action("draw-profile"),"arm the native profile tool");
    for (const auto pos : {QPointF(0,0),QPointF(.08,0),QPointF(.08,.04),QPointF(0,.04)})
        QTest::mouseClick(plan,Qt::LeftButton,Qt::NoModifier,plan->fromWorld(pos).toPoint());
    QTest::keyClick(plan,Qt::Key_Return);
    const QString id=document.selection();
    check(!id.isEmpty() && isCad(document.selectedObject()) && close(cad().value("width").toDouble(),80) &&
          close(cad().value("depth").toDouble(),40),"80 × 40 mm closed sketch in the document");
    check(shot("01-sketch.png"),"capture native annotated sketch");
    check(performDialog("extrude-profile","extrusion-height",8),"extrude profile with the native depth control");
    check(performDialog("create-hole","hole-diameter",10),"cut a centred through hole in the native editor");
    const auto first=evaluateCad(cad());
    constexpr auto boreArea=std::numbers::pi*25;
    check(first && first->solid && close(first->volumeMm3,80*40*8-boreArea*8),"valid 80 × 40 × 8 solid with expected volume");
    const auto beforeStep=out.filePath("plate-80.step");
    const auto afterStep=out.filePath("plate-100.step");
    QString error;
    check(exportCadStep(document.selectedObject(),beforeStep,&error),"export the 80 mm solid to STEP");
    if (auto *width=window.findChild<QDoubleSpinBox *>("cad-width")) {
        auto *field=width->findChild<QLineEdit *>();
        field->setFocus();
        QTest::keyClick(field,Qt::Key_A,Qt::ControlModifier);
        QTest::keyClicks(field,"100");
        QTest::keyClick(field,Qt::Key_Return);
    }
    const auto next=evaluateCad(cad());
    const auto after=next?next->volumeMm3:0.0;
    check(next && next->solid && close(next->sizeMm.x(),100) && close(after,100*40*8-boreArea*8),
          "parametric width changes rebuilt solid to 100 × 40 × 8 mm");
    check(close(holeCentre(cad(),cad().value("holes").toArray().first().toObject()).x(),50) &&
          close(document.selectedObject().value("x").toDouble()*1000,50),"hole follows width from the anchored sketch origin");
    check(shot("02-body.png"),"capture body and editable feature history");
    const auto afterData=document.data();
    const int editIndex=document.undo.index();
    auto badEdit=cad();
    badEdit.insert("width",8);
    check(!document.editCad(id,badEdit,"Fit hole",&error) && error.contains("boundary") &&
          document.data()==afterData && document.undo.index()==editIndex,"invalid width leaves the last valid body and history intact");
    check(action("edit-undo") && close(cad().value("width").toDouble(),80),"one Undo restores the 80 mm profile");
    check(action("edit-redo") && document.data()==afterData,"Redo restores 100 mm plus the centred cut");
    check(exportCadStep(document.selectedObject(),afterStep,&error),"export the 100 mm solid after editing");
    const auto saved=out.filePath("plate.kriv");
    check(window.savePath(saved) && window.openPath(saved),"save and reopen the CAD document");
    document.select(id);
    const auto reopened=evaluateCad(cad());
    check(reopened && close(reopened->volumeMm3,after) && cad().value("holes").toArray().size()==1,
          "reopened document retains validated shape and editable feature graph");
    auto edited=cad();
    edited.insert("height",12);
    check(document.editCad(id,edited,"Change extrusion",&error) && close(evaluateCad(cad())->volumeMm3,after*1.5),
          "same feature remains editable after reopening");
    document.undo.undo();
    QFile step(afterStep);
    Document exchange;
    exchange.newModel();
    const bool imported=step.open(QIODevice::ReadOnly) && exchange.importStep(step.readAll(),"STEP witness",&error);
    const auto returned=evaluateCad(exchange.selectedObject().value("cad").toObject());
    if (!imported) qWarning().noquote()<<error;
    check(imported && returned && close(returned->volumeMm3,after),"STEP imports as one bounded solid at its source origin");
    window.setViewMode(ViewMode::Solid);
    auto *cutView=window.viewport();cutView->fit();QTest::qWait(180);
    const auto bodyBeforeCut=cutView->grabFramebuffer();
    const auto stateBeforeCut=document.data();const auto historyBeforeCut=document.undo.index();
    action("section-plane");
    auto *cutField=window.findChild<QDoubleSpinBox *>("section-offset");
    if(cutField)cutField->setValue(.05*displayUnitScale());
    QTest::qWait(150);
    check(cutField && cutField->suffix()==displayUnitSuffix() && cutView->wallMode()==Viewport::Section && close(cutView->sectionOffset(),.05) &&
          bodyBeforeCut!=cutView->grabFramebuffer() && stateBeforeCut==document.data() &&
          historyBeforeCut==document.undo.index() && shot("03-section.png"),"50 mm live cut crosses bore without changing CAD history");
    cutView->setWallMode(Viewport::ByAngle);
    window.setViewMode(ViewMode::Rendered);
    check(window.viewport()->exportBlender(out.filePath("plate.glb"),&error),"same body exports as a lit GLB scene");

    window.setViewMode(ViewMode::Plan);
    QTest::qWait(200);
    const auto widthLabel=plan->dimensionRect(-3);
    if (!widthLabel.isNull()) {
        QTest::mouseClick(plan,Qt::LeftButton,{},widthLabel.center().toPoint());
        if (auto *field=plan->editor()) {
            auto *text=field->findChild<QLineEdit *>();
            QTest::keyClick(text,Qt::Key_A,Qt::ControlModifier);
            QTest::keyClicks(text,"102");
            QTest::keyClick(field,Qt::Key_Return);
        }
    }
    const auto fromPlan=evaluateCad(cad());
    check(fromPlan && close(fromPlan->sizeMm.x(),102) && close(fromPlan->volumeMm3,102*40*8-boreArea*8),
          "in-canvas driving dimension rebuilds the same solid");
    check(action("edit-undo") && close(cad().value("width").toDouble(),100),"in-canvas edit joins the same Undo stack");

    const auto mixed=out.filePath("mixed.kriv");
    check(document.newRoom({{-.8,-.75},{3.2,-.75},{3.2,2.25},{-.8,2.25}},&error) &&
          document.objects().size()==1 && document.place(document.candidate("sofa",{1.5,.8})),
          "same document can acquire room walls and a catalog sofa");
    check(window.savePath(mixed) && window.openPath(mixed) && document.objects().size()==2,
          "mixed room and CAD scene reopens together");
    check(shot("04-mixed.png"),"capture room and CAD together");

    check(action("new-empty-model") && document.addProfile({{0,0},{.12,0},{.12,.035},{.055,.035},
                                                           {.055,.08},{0,.08}},&error),"arbitrary concave six-corner profile through the same operations");
    const auto bracketId=document.selection();
    auto bracket=cad();
    bracket.insert("height",15);
    bracket.insert("holes",QJsonArray{QJsonObject{{"x",22},{"z",54},{"diameter",12},{"centered",false}}});
    check(document.editCad(bracketId,bracket,"Build concave profile",&error) &&
          close(evaluateCad(cad())->volumeMm3,(120*35+55*45-36*std::numbers::pi)*15),
          "concave bracket volume agrees with analytic result");
    check(exportCadStep(document.selectedObject(),out.filePath("angle-bracket.step"),&error) &&
          window.savePath(out.filePath("angle-bracket.kriv")),"save the concave example and solid STEP");
    window.setViewMode(ViewMode::MaterialPreview);
    window.viewport()->fit();
    check(shot("05-angle-bracket.png"),"capture arbitrary bracket with material and light");

    check(action("new-empty-model"),"start empty scene for STEP projection");
    QFile angleFile(out.filePath("angle-bracket.step"));
    const auto stepBytes=angleFile.open(QIODevice::ReadOnly)?angleFile.readAll():QByteArray{};
    const bool angleImported=document.importStep(stepBytes,"Projected bracket",&error);
    const auto importedId=document.selection();
    const QPointF material(.025,.018), notch(.100,.060), bore(.022,.054);
    auto hitAt=[&](QPointF pos) { return document.objectAt(pos)==importedId; };
    check(angleImported && hitAt(material) && !hitAt(notch) && !hitAt(bore),
          "STEP top projection keeps the concavity and unobstructed bore out of its filled footprint");
    window.setViewMode(ViewMode::Plan);
    plan->frameSelection();
    QTest::mouseClick(plan,Qt::LeftButton,{},plan->fromWorld(notch).toPoint());
    const bool notchClear=document.selection().isEmpty();
    QTest::mouseClick(plan,Qt::LeftButton,{},plan->fromWorld(bore).toPoint());
    const bool boreClear=document.selection().isEmpty();
    QTest::mouseClick(plan,Qt::LeftButton,{},plan->fromWorld(material).toPoint());
    check(angleImported && notchClear && boreClear && document.selection()==importedId,
          "clicks in Plan select imported material and ignore the hole and notch");
    check(shot("06-imported-plan.png"),"capture the imported silhouette and through hole in Plan");
    window.setViewMode(ViewMode::Solid);
    window.viewport()->frameSelection();
    check(document.selection()==importedId && shot("07-imported-solid.png"),"the same imported STEP stays selected in Solid");
    auto rotatedItem=document.selectedObject();
    rotatedItem.insert("angle",90);
    const QPointF centre(rotatedItem.value("x").toDouble(),rotatedItem.value("z").toDouble());
    auto turn=[&](QPointF p){const auto d=p-centre;return centre+QPointF(d.y(),-d.x());};
    const bool rotated=document.move(rotatedItem);
    window.setViewMode(ViewMode::Plan);
    plan->frameSelection();
    const auto importedPath=out.filePath("rotated-import.kriv");
    check(rotated && hitAt(turn(material)) && !hitAt(turn(notch)) && !hitAt(turn(bore)),
          "rotating an imported STEP also rotates the actual Plan footprint");
    check(window.savePath(importedPath) && window.openPath(importedPath)
          && hitAt(turn(material)) && !hitAt(turn(notch)) && !hitAt(turn(bore)),
          "the rotated Plan footprint survives reopening");
    document.select(importedId);
    check(QByteArray::fromBase64(cad().value("step").toString().toLatin1())==stepBytes,
          "projection and rotation preserve the original embedded STEP bytes");
    check(shot("08-imported-rotated.png"),"capture rotated STEP projection after reopen");

    check(window.openPath(saved),"reopen the 100 mm plate with its old stored X value");
    document.select(id);
    auto oldHole=cad().value("holes").toArray().first().toObject();
    oldHole.insert("x",40);
    auto legacy=cad();
    legacy.insert("holes",QJsonArray{oldHole});
    check(document.editCad(id,legacy,"Restore legacy hole metadata",&error),
          "construct a centred hole with legacy X = 40 without moving its bore");
    auto widerInY=cad();
    widerInY.insert("depth",46);
    check(document.editCad(id,widerInY,"Change length",&error)
          && close(holeCentre(cad(),cad().value("holes").toArray().first().toObject()).y(),23),
          "centred hole also follows length changes");
    document.undo.undo();
    check(exportCadStep(document.selectedObject(),out.filePath("unlock-centred.step"),&error),
          "capture the centred STEP for comparison");
    window.setViewMode(ViewMode::Solid);
    window.viewport()->frameSelection();
    window.propertiesDock()->show();
    auto *history=window.findChild<QTreeWidget *>("cad-history");
    QTest::qWait(220);
    bool unlocked=false,shown=false;
    if (history && history->topLevelItemCount()>2) {
        QTimer timer;
        timer.setSingleShot(true);
        QObject::connect(&timer,&QTimer::timeout,&timer,[&]{
            auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog) return;
            auto *follows=dialog->findChild<QCheckBox *>("hole-centred");
            auto *x=dialog->findChild<QDoubleSpinBox *>("hole-x");
            auto *y=dialog->findChild<QDoubleSpinBox *>("hole-z");
            auto *buttons=dialog->findChild<QDialogButtonBox *>();
            if (follows && x && y && buttons) {
                shown=follows->isChecked() && !x->isEnabled() && close(x->value(),50) && close(y->value(),20);
                dialog->grab().save(out.filePath("09-hole-centred.png"));
                QTest::mouseClick(follows,Qt::LeftButton,{},QPoint(8,follows->height()/2));
                unlocked=!follows->isChecked() && x->isEnabled() && close(x->value(),50) && close(y->value(),20);
                dialog->grab().save(out.filePath("10-hole-fixed.png"));
                QTest::mouseClick(buttons->button(QDialogButtonBox::Ok),Qt::LeftButton);
            }
            if (dialog->isVisible()) dialog->reject();
        });
        timer.start(100);
        const auto row=history->visualItemRect(history->topLevelItem(2));
        const auto click=QPoint(row.left()+10,row.center().y());
        QTest::mouseClick(history->viewport(),Qt::LeftButton,{},click);
        QTest::mouseDClick(history->viewport(),Qt::LeftButton,{},click);
    }
    auto hole=[&]{return cad().value("holes").toArray().first().toObject();};
    check(shown && unlocked && !hole().value("centered").toBool() && close(hole().value("x").toDouble(),50)
          && close(hole().value("z").toDouble(),20),"the real hole editor freezes its effective X and Y");
    check(action("edit-undo") && hole().value("centered").toBool()
          && close(holeCentre(cad(),hole()).x(),50),"Undo restores the centre constraint with the same bore");
    check(action("edit-redo") && !hole().value("centered").toBool()
          && close(holeCentre(cad(),hole()).x(),50),"Redo fixes the bore again without moving it");
    const auto fixedPath=out.filePath("unlock-fixed.kriv");
    check(exportCadStep(document.selectedObject(),out.filePath("unlock-fixed.step"),&error)
          && window.savePath(fixedPath) && window.openPath(fixedPath),"fixed hole exports and reopens");
    document.select(id);
    auto larger=cad();
    larger.insert("width",110);
    larger.insert("depth",46);
    check(document.editCad(id,larger,"Resize fixed bore",&error) && close(holeCentre(cad(),hole()).x(),50)
          && close(holeCentre(cad(),hole()).y(),20)
          && exportCadStep(document.selectedObject(),out.filePath("unlock-reopen-110.step"),&error),
          "a later width and length change keeps the fixed bore at X = 50 and Y = 20");
    auto withSecond=cad();
    auto bothHoles=cad().value("holes").toArray();
    bothHoles.append(QJsonObject{{"x",80},{"z",20},{"diameter",7},{"centered",false}});
    withSecond.insert("holes",bothHoles);
    check(document.editCad(id,withSecond,"Add second hole",&error),"create a second operation to verify the compact history");
    check(history && history->topLevelItemCount()==4 &&
          history->topLevelItem(2)->text(0)=="Through hole 1" && history->topLevelItem(3)->text(0)=="Through hole 2" &&
          history->header()->sectionSize(0)>=history->fontMetrics().horizontalAdvance("Through hole 2") &&
          history->header()->sectionSize(0)<history->viewport()->width(),
          "compact history reserves the full operation name and index");
    check(shot("11-two-hole-history.png"),"capture both complete operation names in the live inspector");
    const auto multiple=out.filePath("two-hole.step");
    const bool twoExported=exportCadStep(document.selectedObject(),multiple,&error);
    QFile secondStep(multiple);
    Document twoImported;
    twoImported.newModel();
    const bool multi=twoExported && secondStep.open(QIODevice::ReadOnly) &&
        twoImported.importStep(secondStep.readAll(),"Two holes",&error);
    check(multi && twoImported.objectAt({.065,.020})==twoImported.selection()
          && twoImported.objectAt({.050,.020}).isEmpty() && twoImported.objectAt({.080,.020}).isEmpty(),
          "multiple through holes remain separate voids in the imported STEP projection");
    check(window.savePath(out.filePath("two-hole.kriv")) && action("new-empty-model"),
          "start a clean model for the in-room CAD workflow");
    const auto clickWorld=[&](QPointF position) {
        QTest::mouseClick(plan,Qt::LeftButton,Qt::NoModifier,plan->fromWorld(position).toPoint());
    };
    const bool roomDrawn=document.newRoom(QPolygonF{QPointF(-2,-1.5),QPointF(2,-1.5),QPointF(2,1.5),QPointF(-2,1.5)},&error);
    const bool entryDoor=roomDrawn && document.setOpening({2,-1,false},
        {{"offset",2.84},{"width",.9},{"height",2.05},{"sill",0},{"angle",0}},&error);
    const bool drawing=entryDoor && action("draw-profile");
    check(drawing,"start the bench profile in a room with an entry door");
    for (const auto corner : {QPointF(.25,-.8),QPointF(1.25,-.8),QPointF(1.25,-.4),QPointF(.25,-.4)})
        clickWorld(corner);
    QTest::keyClick(plan,Qt::Key_Return);
    const bool benchExtruded=performDialog("extrude-profile","extrusion-height",450);
    const auto bench=document.selectedObject();
    const auto benchId=document.selection();
    const auto benchFeatures=cad();
    const auto benchData=document.data();
    const auto beforePlacement=document.undo.index();
    const bool placementArmed=benchExtruded && action("place-cad-in-room") && window.viewMode()==ViewMode::Plan;
    check(placementArmed,"native room placement command previews the existing solid in Plan");
    if (!placementArmed) return 1;
    QTest::keyClick(plan,Qt::Key_Escape);
    check(document.data()==benchData && document.undo.index()==beforePlacement &&
          document.selection()==benchId,"Escape keeps the source body and Undo unchanged");
    check(action("place-cad-in-room"),"re-arm the bench placement");
    clickWorld({2.2,0});
    check(window.statusBar()->currentMessage().contains("Outside") && document.data()==benchData,
          "the finished floor rejects an outside placement before writing history");
    clickWorld({-.8,1.05});
    const auto placed=document.selectedObject();
    check(placed.value("roomPlaced").toBool() && placed.value("cad")==benchFeatures &&
          placed.value("id")==bench.value("id") && document.objects().size()==1 &&
          document.undo.index()==beforePlacement+1 && close(placed.value("y").toDouble(),0),
          "clear placement keeps the original body, feature data and identity in one Undo");
    check(action("edit-undo") && document.data()==benchData && action("edit-redo") &&
          document.selectedObject()==placed,"Undo and Redo restore both position and room placement");
    const auto room=document.room();
    const auto door=roomOpenings(room).value(0);
    const auto hit=checkDoor(room,document.objects(),door);
    const auto narrow=checkPassage(room,document.objects(),.8);
    check(hit.exists && hit.degrees<90 && hit.blockedBy==placed.value("name").toString(),
          "the room door detects the placed CAD solid as an obstacle");
    check(action("check-door-sweep") && window.statusBar()->currentMessage().contains("Door first touches") &&
          shot("12-cad-bench-door.png"),"capture the door check against the placed body in Plan");

    auto transform=[&](const char *name,const QString &value) {
        auto *field=window.findChild<QDoubleSpinBox *>(name);
        if (!field) return;
        auto *line=field->findChild<QLineEdit *>();
        line->setFocus();
        QTest::keyClick(line,Qt::Key_A,Qt::ControlModifier);
        const auto typed=field->objectName().endsWith("-angle") || displayUnitScale()==1000
            ? value : field->locale().toString(value.toDouble()/1000.,'f',3);
        QTest::keyClicks(line,typed);
        QTest::keyClick(line,Qt::Key_Return);
    };
    window.propertiesDock()->show();
    transform("item-transform-z","-650");
    transform("item-transform-x","1100");
    transform("item-transform-angle","90");
    const auto turned=document.selectedObject();
    const auto open=checkDoor(room,document.objects(),door);
    const auto clear=checkPassage(room,document.objects(),.8);
    check(close(turned.value("x").toDouble(),1.1) && close(turned.value("z").toDouble(),-.65) &&
          close(turned.value("angle").toDouble(),90) && open.blockedBy.isEmpty() && clear.entry &&
          (!narrow.entry || narrow.reachable!=clear.reachable),"native transforms turn and move the bench, clearing the door and changing the passage");
    const auto settled=document.data();
    transform("item-transform-x","2000");
    transform("item-transform-y","2500");
    auto tooWide=cad();
    tooWide.insert("width",5400);
    check(!document.editCad(benchId,tooWide,"Widen past room",&error) && document.data()==settled,
          "outside moves, ceiling breaches and feature edits that cross the room leave the valid placement intact");
    const auto layoutPath=out.filePath("cad-bench-room.kriv");
    check(window.savePath(layoutPath) && window.openPath(layoutPath) && document.data()==settled,
          "the same room-bound CAD body, rotation and features reopen");
    document.select(benchId);
    check(window.viewport()->exportBlender(out.filePath("cad-bench-room.glb"),&error),
          "export the arranged CAD body with the room through the Blender scene exporter");
    check(action("place-cad-in-room") && !document.selectedObject().contains("roomPlaced") &&
          document.selectedObject().value("cad")==benchFeatures && action("edit-undo") &&
          document.data()==settled,"release room placement independently of the feature graph and Undo the release");
    qInfo().noquote()<<QString("CAD RESULT %1 passed %2 failed").arg(good).arg(bad);
    return bad?1:0;
}
}

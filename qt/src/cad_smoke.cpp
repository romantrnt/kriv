#include "window.hpp"
#include "cad.hpp"
#include "plan.hpp"
#include "viewport.hpp"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QLineEdit>
#include <QPushButton>
#include <QTest>
#include <QTimer>
#include <numbers>

namespace kriv {
int runCadSmoke(Window &window,const QString &evidence) {
    QDir out(evidence);
    if (!out.mkpath(".")) return 1;
    auto &document=window.document();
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
    document.setSection(true,0,.05);
    check(shot("03-section.png"),"capture section crossing the centred hole");
    document.undo.undo();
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
    qInfo().noquote()<<QString("CAD RESULT %1 passed %2 failed").arg(good).arg(bad);
    return bad?1:0;
}
}

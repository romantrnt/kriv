#include "cad.hpp"
#include "plan.hpp"
#include "sketch.hpp"
#include "viewport.hpp"
#include "window.hpp"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QWheelEvent>
#include <functional>
#include <numbers>

namespace kriv {
int runSketchSmoke(Window &window,const QString &evidence) {
    QDir out(evidence);
    if (!out.mkpath(".")) return 1;
    const QDir examples(QCoreApplication::applicationDirPath());
    auto &document=window.document();
    auto *plan=window.plan();
    int good=0,bad=0;
    auto check=[&](bool pass,const char *label) {
        qInfo().noquote()<<(pass?"PASS":"FAIL")<<label;
        pass?++good:++bad;
        return pass;
    };
    auto action=[&](const char *name) {
        if (auto *a=window.findChild<QAction *>(name);a && a->isEnabled()) { a->trigger();return true; }
        return false;
    };
    auto cad=[&]{return document.selectedObject().value("cad").toObject();};
    auto close=[](double a,double b){return std::abs(a-b)<.002;};
    auto text=[&](QDoubleSpinBox *spin,const QString &value) {
        auto *field=spin->findChild<QLineEdit *>();
        field->setFocus();
        QTest::keyClick(field,Qt::Key_A,Qt::ControlModifier);
        QTest::keyClicks(field,value);
        QTest::keyClick(field,Qt::Key_Tab);
    };
    auto modal=[&](const std::function<void()> &open,const std::function<void(QDialog &)> &drive) {
        bool ran=false;
        QTimer timer;
        timer.setSingleShot(true);
        QObject::connect(&timer,&QTimer::timeout,&timer,[&] {
            auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog) return;
            ran=true;
            drive(*dialog);
            if (dialog->isVisible()) dialog->reject();
        });
        timer.start(160);
        open();
        return ran;
    };
    auto constrain=[&](const std::function<void(QDialog &)> &drive) {
        return modal([&]{action("edit-sketch-constraints");},drive);
    };
    auto click=[](QDialog &d,const char *name) {
        auto *button=d.findChild<QPushButton *>(name);
        if (!button || !button->isEnabled()) return false;
        QTest::mouseClick(button,Qt::LeftButton);
        return true;
    };
    auto row=[](QTableWidget *table,int index) {
        const auto *item=table->item(index,0);
        if (!item) return false;
        table->scrollToItem(item,QAbstractItemView::PositionAtCenter);
        QTest::qWait(60);
        const auto visible=table->visualItemRect(item).intersected(table->viewport()->rect());
        if (visible.isEmpty()) return false;
        QTest::mouseClick(table->viewport(),Qt::LeftButton,Qt::NoModifier,visible.center());
        QTest::qWait(60);
        const auto selection=table->selectionModel()->selectedRows();
        return table->currentRow()==index && selection.size()==1 && selection.first().row()==index;
    };
    auto update=[&](QDialog &dialog,int index,const QString &length) {
        auto *table=dialog.findChild<QTableWidget *>("sketch-constraints");
        auto *field=dialog.findChild<QDoubleSpinBox *>("constraint-value");
        if (!table || !field || !row(table,index)) return false;
        text(field,length);
        QTest::qWait(60);
        if (!click(dialog,"constraint-update")) return false;
        if (field->value()!=length.toDouble()) {
            qInfo().noquote()<<"CAD dialog value not committed"<<index<<field->value()<<length;
            return false;
        }
        return true;
    };
    auto status=[](QDialog &d) {return d.findChild<QLabel *>("constraint-status")->text();};

    if (!check(action("new-empty-model") && action("draw-profile"),"new profile from the normal Plan toolbar")) return 1;
    for (const auto &p : {QPointF(0,0),QPointF(.09,0),QPointF(.06,.06),QPointF(0,.04)})
        QTest::mouseClick(plan,Qt::LeftButton,Qt::NoModifier,plan->fromWorld(p).toPoint());
    QTest::keyClick(plan,Qt::Key_Return);
    check(isCad(document.selectedObject()),"arbitrary quadrilateral closes as an editable sketch");
    constrain([&](QDialog &d) {
        auto *kind=d.findChild<QComboBox *>("constraint-kind");
        auto *table=d.findChild<QTableWidget *>("sketch-constraints");
        auto *field=d.findChild<QDoubleSpinBox *>("constraint-value");
        auto *apply=d.findChild<QPushButton *>("constraint-apply");
        if (!check(kind && table && field && apply && click(d,"constraint-add"),
                   "add horizontal E1 in a fresh sketch")) return;
        kind->setFocus();
        QTest::keyClick(kind,Qt::Key_Home);
        QTest::keyClick(kind,Qt::Key_Down);
        QTest::keyClick(kind,Qt::Key_Down);
        text(field,"72");
        if (!check(click(d,"constraint-add") && table->item(1,2) && table->item(1,2)->text()=="72 mm",
                   "stage a 72 mm driving length for E1")) return;
        text(field,"88");
        if (!check(click(d,"constraint-add") && table->item(2,2) && table->item(2,2)->text()=="88 mm" &&
                   !apply->isEnabled(),"88 mm conflicts with the existing 72 mm length")) return;
        const bool removed=click(d,"constraint-remove");
        const auto selected=table->selectionModel()->selectedRows();
        check(removed && table->rowCount()==2 && table->currentRow()==1 && selected.size()==1 &&
              selected.first().row()==1 && field->value()==72 && apply->isEnabled(),
              "removing the conflict selects 72 mm and synchronizes the visible Length");
        check(d.grab().save(out.filePath("conflict-removed.png")),"capture the surviving driving length");
        click(d,"constraint-remove");
        click(d,"constraint-remove");
        check(table->rowCount()==0 && table->currentRow()<0 && !field->isVisible(),
              "removing the last constraint resets the form for a new row");
    });
    bool entered=false;
    constrain([&](QDialog &d) {
        auto *kind=d.findChild<QComboBox *>("constraint-kind");
        auto *first=d.findChild<QComboBox *>("constraint-first");
        auto *second=d.findChild<QComboBox *>("constraint-second");
        if (!kind || !first || !second) return;
        kind->setCurrentIndex(4); // Perpendicular.
        first->setCurrentIndex(0);
        second->setCurrentIndex(1);
        entered=click(d,"constraint-add") && status(d).contains("7 degrees") && click(d,"constraint-apply");
    });
    const auto quadrilateral=profileMm(cad());
    if (quadrilateral.size()==4) {
        const auto a=quadrilateral[1]-quadrilateral[0],b=quadrilateral[2]-quadrilateral[1];
        check(entered && std::abs(QPointF::dotProduct(a,b))<.002,"PlaneGCS solves a perpendicular constraint on a fresh sketch");
    } else check(false,"solved quadrilateral exists");

    check(window.savePath(out.filePath("fresh-quadrilateral.kriv")),"save the fresh solved profile");
    const auto bracket=examples.filePath("cad-constrained.kriv");
    if (!check(window.openPath(bracket),"open the supplied dimensioned bracket")) return 1;
    const auto id=document.objects().first().toObject().value("id").toString();
    document.select(id);
    window.setViewMode(ViewMode::Plan);
    plan->frameSelection();
    QTest::qWait(120);
    const auto before=evaluateCad(cad());
    const auto expected=[](double w){return 15*(55*45+w*35-36*std::numbers::pi);};
    check(before && before->solid && close(before->volumeMm3,expected(120)),"120 × 80 × 15 mm baseline with Ø12 bore");
    QString error;
    check(exportCadStep(document.selectedObject(),out.filePath("bracket-120.step"),&error),"baseline STEP export");
    bool full=false;
    constrain([&](QDialog &d) { full=status(d).contains("0 DOF"); });
    check(full,"baseline reports zero remaining DOF");

    const int index=document.undo.index();
    const auto mark=plan->dimensionRect(-107);
    if (check(!mark.isEmpty(),"driving 120 mm length is clickable on the drawn edge")) {
        QTest::mouseClick(plan,Qt::LeftButton,Qt::NoModifier,mark.center().toPoint());
        auto *editor=plan->editor();
        if (check(editor && editor->accessibleName()=="Driving length","inline editor targets the driving constraint")) {
            auto *field=editor->findChild<QLineEdit *>();
            field->selectAll();
            QTest::keyClicks(field,"140");
            QTest::keyClick(field,Qt::Key_Return);
        }
    }
    const auto wide=evaluateCad(cad());
    const auto points=profileMm(cad());
    check(wide && close(wide->sizeMm.x(),140) && close(wide->volumeMm3,expected(140)) && points.size()==6 &&
          close(points[3].x(),55) && close(holeCentre(cad(),cad().value("holes").toArray().first().toObject()).x(),22),
          "120 → 140 preserves the independent 55 mm return, hole axis and valid volume");
    check(document.undo.index()==index+1,"one accepted dimension creates one history entry");
    const auto solved=document.data();
    check(action("edit-undo") && close(cad().value("width").toDouble(),120),"Undo restores old solid and driving dimension");
    check(action("edit-redo") && document.data()==solved,"Redo restores solved sketch and downstream features");
    check(exportCadStep(document.selectedObject(),out.filePath("bracket-140.step"),&error),"edited STEP export");

    bool rejection=false;
    constrain([&](QDialog &d) {
        if (!update(d,10,"25") || !click(d,"constraint-apply")) {
            qInfo().noquote()<<"CAD dialog rejected test setup:"<<status(d);
            return;
        }
        rejection=d.isVisible() && status(d).contains("through hole",Qt::CaseInsensitive);
        if (!rejection) qInfo().noquote()<<"Expected model rejection:"<<status(d);
    });
    check(rejection && document.data()==solved && document.undo.index()==index+1,
          "a valid sketch that would break the hole is rejected atomically");
    bool conflict=false;
    constrain([&](QDialog &d) {
        auto *table=d.findChild<QTableWidget *>("sketch-constraints");
        if (!table || !row(table,7)) return;
        text(d.findChild<QDoubleSpinBox *>("constraint-value"),"130");
        if (!click(d,"constraint-add")) return;
        conflict=!d.findChild<QPushButton *>("constraint-apply")->isEnabled() &&
            status(d).contains("consistent",Qt::CaseInsensitive);
        if (!conflict) qInfo().noquote()<<"Expected conflict:"<<status(d);
    });
    check(conflict && document.data()==solved,"conflicting lengths disable Apply without changing the document");

    auto toggleBore=[&]{
        window.propertiesDock()->show();
        auto *tree=window.findChild<QTreeWidget *>("cad-history");
        if (!tree || !tree->topLevelItem(2)) return false;
        tree->setCurrentItem(tree->topLevelItem(2));
        auto *button=window.findChild<QPushButton *>("edit-selected-feature");
        return button && modal([&]{QTest::mouseClick(button,Qt::LeftButton);},
                               [&](QDialog &d){click(d,"toggle-through-hole");});
    };
    check(toggleBore() && cad().value("holes").toArray().first().toObject().value("suppressed").toBool(),
          "suppress the selected bore from feature history");
    const auto suppressed=evaluateCad(cad());
    check(suppressed && close(suppressed->volumeMm3,110625),"suppressed feature leaves the full solid");
    check(action("edit-undo") && document.data()==solved,"one Undo resumes the bore");
    check(toggleBore(),"suppress again before saving");
    const auto saved=out.filePath("bracket-suppressed.kriv");
    check(window.savePath(saved) && window.openPath(saved),"save and reopen the edited sketch history");
    document.select(id);
    check(cad().value("holes").toArray().first().toObject().value("suppressed").toBool() &&
          cad().value("sketch").toObject().value("constraints").toArray().size()==11,
          "reopen retains driving constraints and the suppression state");
    check(toggleBore() && evaluateCad(cad()) && close(evaluateCad(cad())->volumeMm3,expected(140)),
          "reopen permits resuming the bore and rebuilding the exact body");

    window.setViewMode(ViewMode::Plan);
    plan->frameSelection();
    QTest::qWait(170);
    check(window.grab().save(out.filePath("plan-140.png")),"capture the driven Plan dimensions");
    constrain([&](QDialog &d) {
        auto *table=d.findChild<QTableWidget *>("sketch-constraints");
        check(table && row(table,7) &&
              d.findChild<QDoubleSpinBox *>("constraint-value")->value()==140,
              "selected row and visible driving value agree at the current scale");
        QTest::qWait(140);
        check(d.grab().save(out.filePath("constraints.png")),"capture the actual constraint editor");
    });
    window.setViewMode(ViewMode::Solid);
    window.viewport()->frameSelection();
    QTest::qWait(180);
    check(window.grab().save(out.filePath("solid-140.png")),"capture the rebuilt solid and active feature");
    check(window.savePath(out.filePath("bracket-resumed.kriv")),"save the resumed feature state");
    const auto mixed=examples.filePath("mixed-constrained.kriv");
    check(window.openPath(mixed) && document.objects().size()==2 && !outline(document.room()).isEmpty(),
          "open the mixed room and CAD document in the same editor");
    const auto mixedSaved=out.filePath("mixed-roundtrip.kriv");
    const auto mixedOriginal=document.data();
    check(window.savePath(mixedSaved) && window.openPath(mixedSaved) && document.data()==mixedOriginal,
          "mixed room furniture and constraints survive save and reopen verbatim");
    window.setViewMode(ViewMode::Solid);
    window.viewport()->fit();
    QTest::qWait(170);
    check(window.grab().save(out.filePath("mixed.png")),"capture the mixed scene");
    if (!check(window.openPath(bracket),"reopen the CAD-only version 3 sample for the first-room check")) return 1;
    document.select(id);
    window.setViewMode(ViewMode::Plan);
    plan->frameSelection();
    QTest::qWait(150);
    QTest::mouseClick(plan,Qt::LeftButton,Qt::NoModifier,plan->dimensionRect(-107).center().toPoint());
    if (!check(plan->editor()!=nullptr,"open the driving length from the CAD-only Plan")) return 1;
    auto *field=plan->editor()->findChild<QLineEdit *>();
    field->selectAll();
    QTest::keyClicks(field,"148");
    QTest::keyClick(field,Qt::Key_Return);
    if (!check(document.dirty() && close(cad().value("width").toDouble(),148),
               "make an unsaved 120 → 148 mm edit before drawing the first room")) return 1;
    const auto editedOnly=document.data();
    const auto widthIndex=document.undo.index();
    bool askedToSave=false;
    QTimer promptCheck;
    promptCheck.setSingleShot(true);
    QObject::connect(&promptCheck,&QTimer::timeout,&promptCheck,[&]{
        if (auto *prompt=qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            askedToSave=true;
            prompt->reject();
        }
    });
    for (auto *button : window.findChildren<QToolButton *>()) {
        if (button->defaultAction()!=window.drawAction() || !button->isVisible()) continue;
        promptCheck.start(150);
        QTest::mouseClick(button,Qt::LeftButton);
        break;
    }
    QTest::qWait(180);
    if (!check(window.drawAction()->isChecked() && !askedToSave && !QApplication::activeModalWidget(),
               "the Draw room tool starts the first room without a Save/Discard prompt")) return 1;
    const auto centre=plan->rect().center();
    QWheelEvent zoom(centre,plan->mapToGlobal(centre),{},QPoint(0,-2400),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
    QApplication::sendEvent(plan,&zoom);
    for (const auto &p : {QPointF(-1.8,-1.2),QPointF(1.8,-1.2),QPointF(1.8,1.2),QPointF(-1.8,1.2)})
        QTest::mouseClick(plan,Qt::LeftButton,Qt::NoModifier,plan->fromWorld(p).toPoint());
    QTest::keyClick(plan,Qt::Key_Return);
    const auto combined=document.data();
    check(outline(document.room()).size()==4 && document.path()==bracket &&
          document.objects()==editedOnly.value("objects").toArray() && document.undo.index()==widthIndex+1,
          "closing the room keeps the unsaved CAD edit and creates exactly one Undo entry");
    check(action("edit-undo") && document.undo.index()==widthIndex && document.data()==editedOnly,
          "one Undo removes only the room and keeps 148 mm");
    check(action("edit-redo") && document.data()==combined,"Redo restores the room and the same CAD body");
    const auto combinedSaved=out.filePath("first-room-148.kriv");
    check(window.savePath(combinedSaved) && window.openPath(combinedSaved) && document.data()==combined,
          "first room and the unsaved CAD edit survive save and reopen");
    plan->fit();
    QTest::qWait(130);
    check(window.grab().save(out.filePath("first-room-148.png")),"capture the first room and retained CAD body");
    qInfo().noquote()<<QString("Sketch acceptance: %1 passed, %2 failed").arg(good).arg(bad);
    return bad?1:0;
}
}

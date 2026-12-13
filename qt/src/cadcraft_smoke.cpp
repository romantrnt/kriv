#include "window.hpp"
#include "plan.hpp"
#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QPushButton>
#include <QSet>
#include <QTest>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace kriv {
int runCadcraftSmoke(Window &window,const QString &evidence) {
    QDir out(evidence);
    if (!out.mkpath(".")) return 1;
    auto &document=window.document();
    auto *plan=window.plan();
    int good=0,bad=0;
    auto check=[&](bool pass,const char *label) {
        qInfo().noquote()<<(pass?"PASS":"FAIL")<<label;
        pass?++good:++bad;
        return pass;
    };
    auto action=[&](const char *name) {
        auto *a=window.findChild<QAction *>(name);
        if (!a || !a->isEnabled()) return false;
        a->trigger();
        QTest::qWait(25);
        return true;
    };
    auto click=[&](QPointF world,Qt::KeyboardModifiers modifiers=Qt::AltModifier) {
        const auto pixel=plan->fromWorld(world).toPoint();
        if (!plan->rect().adjusted(24,24,-4,-4).contains(pixel)) return false;
        QTest::mouseClick(plan,Qt::LeftButton,modifiers,pixel);
        QTest::qWait(25);
        return true;
    };
    auto close=[](double a,double b,double tolerance) {return std::abs(a-b)<=tolerance;};
    auto distance=[](QPointF a,QPointF b) {return QLineF(a,b).length();};
    auto draw=[&](const char *name,std::initializer_list<QPointF> points) {
        if (!action(name)) return false;
        for (const auto p:points) if (!click(p)) return false;
        return true;
    };
    if (!check(action("new-empty-model") && document.drafting().isEmpty(),
               "new empty model through the normal File action")) return 1;
    window.setViewMode(ViewMode::Plan);
    QTest::qWait(100);
    const double originalScale=distance(plan->fromWorld({0,0}),plan->fromWorld({1,0}));
    const double scale=std::min({650.0,plan->width()/1.0,plan->height()/.85});
    const auto centre=plan->fromWorld({0,0}).toPoint();
    const int delta=int(std::round(std::log(scale/originalScale)/std::log(1.0016)));
    QWheelEvent zoom(centre,plan->mapToGlobal(centre),{},QPoint(0,delta),Qt::NoButton,
                     Qt::NoModifier,Qt::NoScrollPhase,false);
    QApplication::sendEvent(plan,&zoom);
    const double actualScale=distance(plan->fromWorld({0,0}),plan->fromWorld({1,0}));
    const double tolerance=2/actualScale;

    if (!check(draw("draw-cadcraft-circle",{{0,0},{.1,0}}) && document.drafting().size()==1,
               "two native canvas clicks create an exact circle")) return 1;
    const auto circle=document.drafting().at(0).toObject();
    check(circle.value("type")=="circle" && distance(point(circle.value("center")),{})<tolerance &&
          close(circle.value("radius").toDouble(),.1,tolerance) && !circle.contains("points"),
          "circle stores its centre and radius, not a sampled polygon");

    if (!check(draw("draw-cadcraft-arc",{{.28,0},{.36,0},{.28,.08}}) && document.drafting().size()==2,
               "three native canvas clicks create an arc")) return 1;
    const auto arc=document.drafting().at(1).toObject();
    check(arc.value("type")=="arc" && close(arc.value("radius").toDouble(),.08,tolerance) &&
          close(arc.value("start").toDouble(),0,.05) &&
          close(arc.value("end").toDouble(),std::numbers::pi/2,.05),
          "arc stores analytic radius and angular limits");

    if (!check(draw("draw-cadcraft-spline",{{-.12,-.22},{-.04,-.31},{.14,-.10},{.24,-.22}}) &&
               document.drafting().size()==3,"four native clicks create a cubic spline")) return 1;
    const auto spline=document.drafting().at(2).toObject();
    const auto control=spline.value("control").toArray();
    const QList<QPointF> expected{{-.12,-.22},{-.04,-.31},{.14,-.10},{.24,-.22}};
    bool preserved=control.size()==expected.size();
    for (int i=0;preserved && i<control.size();++i)
        preserved=distance(point(control[i]),expected[i])<tolerance;
    check(spline.value("type")=="spline" && spline.value("degree").toInt()==3 && preserved,
          "cubic degree and control points survive the UI operation exactly within pixel precision");

    if (!check(draw("draw-cadcraft-dimension",{{0,.2},{.2,.2},{.1,.3}}) && document.drafting().size()==4,
               "native dimension tool creates one dimension in three clicks")) return 1;
    const auto dimension=document.drafting().at(3).toObject();
    const auto dimensionId=dimension.value("id").toString();
    const auto a=point(dimension.value("a")),b=point(dimension.value("b"));
    const auto at=point(dimension.value("at"));
    check(dimension.value("type")=="dimension" && !dimensionId.isEmpty() && document.dirty(),
          "dimension is a persistent, undoable document entity");
    QTest::keyClick(plan,Qt::Key_Escape);
    click({a.x()+(b.x()-a.x())*.2,at.y()},Qt::NoModifier);
    check(document.selection()==dimensionId && plan->curveSelection()==dimensionId,
          "click on the rendered dimension line away from its text selects that dimension");
    click({a.x()+(b.x()-a.x())*.2,(a.y()+at.y())*.5},Qt::NoModifier);
    check(document.selection().isEmpty(),"empty interior of a dimension bounding box is not selectable geometry");

    const auto complete=document.drafting();
    check(action("edit-undo") && document.drafting().size()==3,
          "one ordinary Undo removes exactly the new dimension");
    check(action("edit-redo") && document.drafting()==complete,
          "ordinary Redo restores the identical dimension and exact curves");

    click({.1,0},Qt::NoModifier);
    check(document.selection()==circle.value("id").toString(),"native circumference click selects the circle for editing");
    bool edited=false;
    QTimer editTimer;
    editTimer.setSingleShot(true);
    QObject::connect(&editTimer,&QTimer::timeout,&editTimer,[&] {
        auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        auto *radius=dialog->findChild<QDoubleSpinBox *>("cadcraft-radius");
        auto *buttons=dialog->findChild<QDialogButtonBox *>();
        if (radius && buttons) {
            radius->setValue(125);
            QTest::mouseClick(buttons->button(QDialogButtonBox::Ok),Qt::LeftButton);
            edited=!dialog->isVisible();
        }
        if (!edited) dialog->reject();
    });
    editTimer.start(120);
    const bool editOpened=action("edit-cadcraft-entity");
    check(editOpened && edited && close(document.selectedDrafting().value("radius").toDouble(),.125,1e-10),
          "native exact-parameters dialog edits the circle radius from millimetres to canonical metres");
    check(action("edit-undo") && document.drafting()==complete,
          "Undo of the native parameter edit restores the original analytic circle");

    const int arcHistory=document.undo.index();
    check(draw("draw-cadcraft-arc",{{-.2,.1},{-.2,.16},{-.2,.1}}) && plan->curveTool()=="arc" &&
          document.drafting()==complete && document.undo.index()==arcHistory,
          "an arc end at its centre is rejected without committing an arbitrary angle");
    QTest::keyClick(plan,Qt::Key_Escape);
    check(plan->curveTool().isEmpty() && document.drafting()==complete,
          "Escape cancels the rejected arc cleanly");

    QSet<QString> expectedIds,outlineIds;
    for (const auto &entry:complete) expectedIds.insert(entry.toObject().value("id").toString());
    auto *tree=window.findChild<QTreeWidget *>("scene-tree");
    if (tree) for (QTreeWidgetItemIterator it(tree);*it;++it) {
        auto *row=*it;
        if (row->parent() && row->parent()->text(0).startsWith("Exact drafting"))
            outlineIds.insert(row->data(0,Qt::UserRole).toString());
    }
    check(tree && outlineIds==expectedIds,"roomless Outliner lists exactly the four persistent drafting entities");
    check(action("draw-cadcraft-circle") && click({-.22,.15}),"begin another circle through the same action");
    const int history=document.undo.index();
    QTest::keyClick(plan,Qt::Key_Escape);
    check(plan->curveTool().isEmpty() && document.drafting()==complete && document.undo.index()==history,
          "Escape cancels an incomplete tool without a ghost entity or Undo entry");
    check(draw("draw-cadcraft-circle",{{-.22,.15},{-.18,.15}}) && document.drafting().size()==5 &&
          close(document.drafting().last().toObject().value("radius").toDouble(),.04,tolerance),
          "restarting a cancelled tool uses fresh points");
    QTest::keyClick(plan,Qt::Key_Escape);
    check(action("edit-undo") && document.drafting()==complete,"Undo leaves the original four-entity scene");

    const auto saved=out.filePath("exact-curves.kriv");
    check(window.savePath(saved) && !document.dirty() && window.openPath(saved) && document.drafting()==complete,
          "normal Save and Open retain all analytic definitions and clear the dirty flag");
    check(document.data().value("version").toInt()==4,"exact drafting is stored as explicit format version 4");
    plan->fit();
    QTest::qWait(120);
    check(action("draw-cadcraft-circle"),"arm the normal tool to inspect live object snaps");
    auto hoverSnap=[&](QPointF target) {
        QTest::mouseMove(plan,plan->fromWorld(target+QPointF(.002,.002)).toPoint(),30);
        QTest::qWait(60);
        const auto snapped=plan->curveSnap();
        return snapped && distance(*snapped,target)<1e-8;
    };
    check(hoverSnap(point(circle.value("center"))),"native pointer movement snaps to the exact circle centre");
    const auto arcCentre=point(arc.value("center"));
    const auto angle=arc.value("end").toDouble(),radius=arc.value("radius").toDouble();
    check(hoverSnap(arcCentre+QPointF(std::cos(angle)*radius,std::sin(angle)*radius)),
          "native pointer movement snaps to the analytic arc endpoint");
    QTest::keyClick(plan,Qt::Key_Escape);
    QTest::qWait(100);
    check(window.grab().save(out.filePath("exact-curves-native.png")),"capture the actual native Qt window after interaction");

    const auto active=document.data();
    const auto activePath=document.path();
    const auto activeHistory=document.undo.index();
    auto invalid=active;
    auto invalidEntities=complete;
    auto invalidCircle=circle;
    invalidCircle.insert("radius",-1);
    invalidEntities.replace(0,invalidCircle);
    invalid.insert("drafting",invalidEntities);
    const auto invalidPath=out.filePath("invalid-negative-radius.kriv");
    QFile file(invalidPath);
    const bool written=file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(invalid).toJson())>0;
    file.close();
    QString error;
    check(written && !document.load(invalidPath,&error) && !error.isEmpty() && document.data()==active &&
          document.path()==activePath && document.undo.index()==activeHistory,
          "invalid exact geometry is rejected without replacing the active document or history");
    auto duplicate=complete;
    duplicate.append(circle);
    invalid=active;
    invalid.insert("drafting",duplicate);
    QFile duplicateFile(out.filePath("invalid-duplicate-id.kriv"));
    const bool duplicateWritten=duplicateFile.open(QIODevice::WriteOnly) &&
        duplicateFile.write(QJsonDocument(invalid).toJson())>0;
    duplicateFile.close();
    check(duplicateWritten && !document.load(duplicateFile.fileName(),&error) && document.data()==active,
          "duplicate drafting IDs are rejected without data loss");
    auto preciseArc=arc;
    preciseArc.insert("center",QJsonArray{2000.1234567890123,.234567890123});
    preciseArc.insert("radius",2.123456789012);
    preciseArc.insert("start",.123456789012);
    preciseArc.insert("end",1.987654321098);
    const bool fixture=document.editDrafting(preciseArc,&error);
    document.select(preciseArc.value("id").toString());
    const auto preciseData=document.data();
    const auto preciseHistory=document.undo.index();
    bool acceptedUnchanged=false;
    QTimer unchangedTimer;
    unchangedTimer.setSingleShot(true);
    QObject::connect(&unchangedTimer,&QTimer::timeout,&unchangedTimer,[&] {
        auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        if (auto *buttons=dialog->findChild<QDialogButtonBox *>()) {
            QTest::mouseClick(buttons->button(QDialogButtonBox::Ok),Qt::LeftButton);
            acceptedUnchanged=!dialog->isVisible();
        }
        if (!acceptedUnchanged) dialog->reject();
    });
    unchangedTimer.start(120);
    const bool unchangedOpened=action("edit-cadcraft-entity");
    check(fixture && unchangedOpened && acceptedUnchanged && document.data()==preciseData &&
          document.undo.index()==preciseHistory,
          "opening and accepting unchanged exact parameters preserves large coordinates and full precision without an Undo entry");
    check(action("edit-undo") && document.data()==active,
          "Undo removes only the precision fixture and restores the saved active scene");
    qInfo().noquote()<<QString("CADCRAFT RESULT %1 passed %2 failed").arg(good).arg(bad);
    return bad?1:0;
}
}

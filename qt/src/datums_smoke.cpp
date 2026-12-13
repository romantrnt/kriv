// SPDX-License-Identifier: MIT
#include "datums_smoke.hpp"
#include "datums.hpp"
#include "datums_ui.hpp"
#include "document.hpp"
#include "window.hpp"
#include "plan.hpp"
#include "viewport.hpp"
#include <QOpenGLFunctions>
#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QTabWidget>
#include <QTest>
#include <cmath>
#include <cstdio>
#include <limits>

namespace kriv {
namespace {
bool near(double a,double b,double epsilon=1e-8){return std::abs(a-b)<epsilon;}
bool near(QPointF a,QPointF b,double epsilon=1e-8){return QLineF(a,b).length()<epsilon;}
bool writeJson(const QString &path,const QJsonObject &data){QFile f(path);const auto bytes=QJsonDocument(data).toJson();return f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size();}
struct Checks {
 int good=0,bad=0;
 void operator()(bool pass,const char *label){std::fprintf(stderr,"%s %s\n",pass?"PASS":"FAIL",label);pass?++good:++bad;}
 int result() const {std::fprintf(stderr,"Construction datum checks: %d passed, %d failed\n",good,bad);return bad?1:0;}
};
}
int runDatumTests(const QString &evidence){
 Checks check;QDir out(evidence);if(!out.mkpath("."))return 1;
 Document doc;QString error;doc.newModel();const auto original=doc.data();
 check(doc.setWorkingLevel({},&error) && doc.data()==original && doc.undo.count()==0,"world plane is a no-op in a legacy document");
 check(doc.setConstructionAxis({},"A",{1234.5,0},90,true,&error),"create named axis from millimetres");
 const auto first=doc.constructionAxes().first().toObject();const auto axisId=first.value("id").toString();
 check(near(datums::origin(first),{1.2345,0}) && near(first.value("angle").toDouble(),90) && doc.data().value("version")==4,"axis uses metres and upgrades only edited documents to version 4");
 check(doc.undo.count()==1 && doc.dirty(),"axis creation is exactly one dirty undo command");
 doc.undo.undo();check(doc.data()==original && !doc.dirty(),"Undo restores original schema and clean state");doc.undo.redo();check(doc.constructionAxes().first().toObject()==first,"Redo restores stable axis identity");
 check(doc.setConstructionAxis(axisId,"A1",{1234.5,50},-90,true,&error) && doc.constructionAxes().size()==1 && doc.constructionAxes().first().toObject().value("id")==axisId && near(doc.constructionAxes().first().toObject().value("angle").toDouble(),90),"edit preserves identity and canonicalizes undirected angle");
 check(doc.setConstructionAxis({},"B",{0,-765.25},0,true,&error),"create crossing horizontal axis");
 auto before=doc.data();auto undoIndex=doc.undo.index();
 check(!doc.setConstructionAxis({},"a1",{},0,true,&error) && !error.isEmpty() && doc.data()==before && doc.undo.index()==undoIndex,"duplicate names reject atomically without undo pollution");
 check(!doc.setConstructionAxis({},"Bad\nname",{},0,true,&error) && doc.data()==before,"multiline names reject");
 check(!doc.setConstructionAxis({},"Bad",{std::numeric_limits<double>::infinity(),0},0,true,&error) && doc.data()==before,"nonfinite coordinates reject");
 check(!doc.setConstructionAxis({},"Far",{1000001,0},0,true,&error) && doc.data()==before,"coordinate bounds reject instead of silently clamping");
 check(!doc.setConstructionAxis("missing","Bad",{},0,true,&error) && doc.data()==before,"unknown edit identity rejects");
 const QPointF crossing(1.2345,-.76525);
 auto hit=datums::snap(doc.constructionAxes(),crossing+QPointF(.001,.001),.1);
 check(hit && hit->intersection && near(hit->point,crossing) && hit->ids.size()==2,"analytic axis intersection wins near crossing");
 hit=datums::snap(doc.constructionAxes(),{1.25,10},.1);check(hit && !hit->intersection && near(hit->point,{1.2345,10}),"infinite axis projects outside the visible segment");
 const auto line=datums::clippedAxis(first,{-2,-2,4,4});check(line && near(line->length(),4) && near(line->x1(),1.2345) && near(line->x2(),1.2345),"viewport clips drawing without changing infinite axis geometry");
 check(!datums::clippedAxis(first,{-2,-2,1,4}),"axis outside viewport clips cleanly");
 check(!datums::snap(doc.constructionAxes(),{10,10},.01) && !datums::snap(doc.constructionAxes(),crossing,0),"out-of-aperture and invalid aperture do not snap");
 auto hidden=doc.constructionAxes();auto a=hidden[0].toObject();a.insert("visible",false);hidden[0]=a;
 check(!datums::snap(hidden,{1.2345,10},.01),"hidden axis is excluded from snapping");
 QJsonArray diagonal{QJsonObject{{"id","d"},{"name","D"},{"origin",QJsonArray{0,0}},{"angle",45},{"visible",true}}};
 hit=datums::snap(diagonal,{2,2.01},.1);check(hit && near(hit->point,{2.005,2.005}),"diagonal axis uses exact perpendicular projection");
 auto parallel=diagonal;auto second=parallel[0].toObject();second.insert("id","p");second.insert("origin",QJsonArray{0,1});parallel.append(second);
 hit=datums::snap(parallel,{2,2},.1);check(hit && !hit->intersection && near(hit->point,{2,2}),"parallel axes never invent intersections");
 check(doc.setElevationLevel({},"Ground",0,&error) && doc.setElevationLevel({},"First floor",3200.5,&error),"create named elevations in millimetres");
 const auto levelId=doc.elevationLevels().last().toObject().value("id").toString();
 check(doc.setWorkingLevel(levelId,&error) && near(doc.constructionElevation(),3.2005),"persistent working elevation is metres internally");
 check(doc.addProfile(QPolygonF{{0,0},{.08,0},{.08,.04},{0,.04}},&error) && near(doc.selectedObject().value("y").toDouble(),3.2005),"new CAD profile is actually created at working elevation");
 const auto bodyId=doc.selection();
 check(doc.setElevationLevel(levelId,"First floor",3300,&error) && near(doc.objects().first().toObject().value("y").toDouble(),3.2005),"editing a reference level does not silently move existing geometry");
 check(doc.removeElevationLevel(levelId,&error) && doc.workingLevelId().isEmpty() && near(doc.constructionElevation(),0),"deleting active level falls back to world plane");
 doc.undo.undo();check(doc.workingLevelId()==levelId && near(doc.constructionElevation(),3.3),"Undo restores deleted active level and reference");
 before=doc.data();undoIndex=doc.undo.index();check(!doc.setWorkingLevel("missing",&error) && doc.data()==before && doc.undo.index()==undoIndex,"missing working level is rejected atomically");
 check(!doc.setElevationLevel({},"ground",0,&error) && doc.data()==before,"level names are unique independent of case");
 check(!doc.setElevationLevel({},"Far",1000001,&error) && doc.data()==before,"level range is validated in document core");
 check(!doc.setElevationLevel({},"Invalid",std::numeric_limits<double>::quiet_NaN(),&error) && doc.data()==before,"nonfinite elevation rejects");
 const auto b=doc.constructionAxes().last().toObject();
 check(doc.setConstructionAxis(b.value("id").toString(),b.value("name").toString(),datums::origin(b)*1000,b.value("angle").toDouble(),false,&error),"visibility is an undoable document edit");
 const auto path=out.filePath("datums.kriv");check(doc.save(path,&error) && !doc.dirty(),"save version 4 atomically and mark clean");
 Document reopened;check(reopened.load(path,&error) && reopened.data()==doc.data() && reopened.workingLevelId()==levelId && reopened.undo.count()==0,"reopen retains names, units, visibility, elevation, and CAD body");
 reopened.select(bodyId);check(near(reopened.selectedObject().value("y").toDouble(),3.2005),"reopened CAD height remains independent of later level edits");
 before=reopened.data();auto corrupt=before;auto ds=corrupt.value("datums").toObject();ds.insert("activeLevel","absent");corrupt.insert("datums",ds);
 check(writeJson(out.filePath("invalid.kriv"),corrupt) && !reopened.load(out.filePath("invalid.kriv"),&error) && reopened.data()==before && reopened.path()==path && !reopened.dirty(),"invalid datum import leaves open project, path, and history intact");
 auto malformed=[&](QJsonObject state){auto document=before;document.insert("datums",state);return !datums::validate(document,&error);};
 ds=before.value("datums").toObject();auto badAxes=ds.value("axes").toArray();a=badAxes[0].toObject();a.insert("angle",180);badAxes[0]=a;ds.insert("axes",badAxes);check(malformed(ds),"noncanonical serialized angle rejects");
 ds=before.value("datums").toObject();badAxes=ds.value("axes").toArray();a=badAxes[0].toObject();a.insert("visible","yes");badAxes[0]=a;ds.insert("axes",badAxes);check(malformed(ds),"serialized visibility has strict boolean type");
 ds=before.value("datums").toObject();auto badLevels=ds.value("levels").toArray();a=badLevels[0].toObject();a.insert("id",axisId);badLevels[0]=a;ds.insert("levels",badLevels);check(malformed(ds),"identities are unique across axes and levels");
 ds=before.value("datums").toObject();badAxes={};for(int i=0;i<129;++i)badAxes.append(QJsonObject{});ds.insert("axes",badAxes);check(malformed(ds),"unbounded datum arrays reject");
 for(int version=1;version<=3;++version){
  Document legacy;bool loaded=legacy.load(":/assets/demo.kriv",&error);auto fixture=legacy.data();fixture.insert("version",version);
  const auto input=out.filePath(QString("legacy-v%1.kriv").arg(version));const auto output=out.filePath(QString("legacy-v%1-reopened.kriv").arg(version));
  check(loaded && writeJson(input,fixture) && legacy.load(input,&error) && legacy.constructionAxes().isEmpty() && legacy.elevationLevels().isEmpty() && near(legacy.constructionElevation(),0) && legacy.save(output,&error) && legacy.data()==fixture && !legacy.data().contains("datums"),qPrintable(QString("legacy version %1 opens and saves unchanged without datum fields").arg(version)));
 }
 Document recovery;check(recovery.recover(doc.recoverySnapshot(),&error) && recovery.data()==doc.data(),"recovery snapshots retain datum state");
 check(doc.removeConstructionAxis(axisId,&error) && doc.constructionAxes().size()==1,"delete axis as one command");doc.undo.undo();check(doc.constructionAxes().size()==2 && doc.constructionAxes().first().toObject().value("id")==axisId,"Undo restores deleted axis identity");
 Document empty;empty.newModel();Plan emptyPlan(empty);emptyPlan.resize(800,600);
 check(empty.setConstructionAxis({},"Remote",{4321,5000},90,true,&error),"create axis before any room or CAD body");emptyPlan.fit();
 check(QRectF(emptyPlan.rect()).contains(emptyPlan.fromWorld({4.321,5})),"empty Plan frames off-origin axis references without fitting infinite lines");
 emptyPlan.drawRoom(true);check(QRectF(emptyPlan.rect()).contains(emptyPlan.fromWorld({4.321,5})),"room drafting retains off-origin construction-axis framing");
 return check.result();
}
int runDatumSmoke(Window &window,const QString &evidence){
 Checks check;QDir out(evidence);if(!out.mkpath("."))return 1;auto &doc=window.document();QString error;
 doc.newModel();check(doc.newRoom(QPolygonF{{-3,-2},{3,-2},{3,2},{-3,2}},&error),"create synthetic room in native window");window.setViewMode(ViewMode::Plan);
 auto *action=window.findChild<QAction *>("edit-datums");check(action!=nullptr,"Insert exposes construction datum editor");if(!action)return 1;action->trigger();QTest::qWait(80);
 auto *dialog=window.findChild<QDialog *>("datums-editor");check(dialog && dialog->isVisible(),"native datum editor opens");if(!dialog)return 1;
 auto click=[&](const char *name){auto *button=dialog->findChild<QPushButton *>(name);if(!button)return false;QTest::mouseClick(button,Qt::LeftButton);QApplication::processEvents();return true;};
 auto text=[&](const char *name,const QString &value){auto *field=dialog->findChild<QLineEdit *>(name);if(!field)return false;field->setFocus();QTest::keyClick(field,Qt::Key_A,Qt::ControlModifier);QTest::keyClicks(field,value);return true;};
 auto number=[&](const char *name,const QString &value){auto *spin=dialog->findChild<QDoubleSpinBox *>(name);if(!spin)return false;auto *field=spin->findChild<QLineEdit *>();field->setFocus();QTest::keyClick(field,Qt::Key_A,Qt::ControlModifier);QTest::keyClicks(field,value);return true;};
 int index=doc.undo.index();click("axis-new");text("axis-name","A");number("axis-x","1234.5");number("axis-z","0");number("axis-angle","90");click("axis-apply");
 check(doc.constructionAxes().size()==1 && near(datums::origin(doc.constructionAxes().first().toObject()),{1.2345,0}) && doc.undo.index()==index+1,"typed mm controls commit one axis in one Undo");
 click("axis-new");text("axis-name","B");number("axis-x","0");number("axis-z","-765.25");number("axis-angle","0");click("axis-apply");
 check(doc.constructionAxes().size()==2,"New axis creates a second independent identity");
 check(dialog->grab().save(out.filePath("01-axis-editor.png")),"capture actual axis controls");
 const auto beforeInvalid=doc.data();index=doc.undo.index();click("axis-new");text("axis-name","A");click("axis-apply");
 auto *message=dialog->findChild<QLabel *>("datum-error");
 check(doc.data()==beforeInvalid && doc.undo.index()==index && message && !message->text().isEmpty(),"invalid UI edit reports a reason and leaves scene and Undo intact");
 auto *tabs=dialog->findChild<QTabWidget *>();tabs->setCurrentIndex(1);click("level-new");text("level-name","First floor");number("level-elevation","3200.5");click("level-apply");click("level-use");
 check(doc.elevationLevels().size()==1 && near(doc.constructionElevation(),3.2005),"typed mm level becomes active working plane");
 check(dialog->grab().save(out.filePath("02-level-editor.png")),"capture native level editor");dialog->close();QApplication::processEvents();
 const auto level=doc.workingLevelId();window.setViewMode(ViewMode::Solid);QTest::qWait(200);
 auto *viewport=window.viewport();auto *context=viewport->context();
 check(context && context->isValid(),"native 3D context initializes alongside independent levels");
 if(context && context->isValid()){
  viewport->makeCurrent();auto *functions=context->functions();
  std::fprintf(stderr,"OpenGL renderer: %s; version: %s\n",functions->glGetString(GL_RENDERER),functions->glGetString(GL_VERSION));viewport->doneCurrent();
 }
 check(doc.workingLevelId()==level && near(doc.constructionElevation(),3.2005),"3D camera mode does not select or alter levels");window.setViewMode(ViewMode::Plan);
 auto *plan=window.plan();plan->fit();plan->drawProfile();QTest::qWait(50);const QPointF crossing(1.2345,-.76525);auto at=plan->fromWorld(crossing).toPoint();
 // Qt WidgetTest mouseMove can only warp the cursor under Wayland. Dispatch
 // a native Qt pointer event to the actual handler for deterministic replay.
 auto move=[&](QPoint pixel,Qt::KeyboardModifiers modifiers=Qt::NoModifier){
  QMouseEvent event(QEvent::MouseMove,QPointF(pixel),QPointF(plan->mapToGlobal(pixel)),Qt::NoButton,Qt::NoButton,modifiers);
  QApplication::sendEvent(plan,&event);QApplication::processEvents();
 };
 move(at+QPoint(1,1));QTest::qWait(40);
 auto hit=plan->constructionSnap();check(hit && hit->intersection && near(hit->point,crossing),"native Plan pointer event previews exact axis intersection");
 check(window.grab().save(out.filePath("03-plan-axis-snap.png")),"capture Plan with live snap and active level");
 move(at,Qt::AltModifier);check(!plan->constructionSnap(),"Alt bypasses construction snapping in actual Plan input");
 auto *visibility=window.findChild<QAction *>("show-datums");if(visibility)visibility->setChecked(false);move(at+QPoint(2,1));check(!plan->constructionSnap(),"View visibility disables datum snaps");if(visibility)visibility->setChecked(true);
 move(at+QPoint(1,1));QTest::mouseClick(plan,Qt::LeftButton,Qt::NoModifier,at);
 for(const auto p:{QPointF(1.8,-.76525),QPointF(1.8,-.3),QPointF(1.2345,-.3)}) {
  QTest::mouseClick(plan,Qt::LeftButton,Qt::NoModifier,plan->fromWorld(p).toPoint());
 }
 QTest::keyClick(plan,Qt::Key_Return);
 check(doc.objects().size()==1 && near(doc.objects().first().toObject().value("y").toDouble(),3.2005),"mouse-drawn profile is created on the chosen elevation");
 if(doc.objects().size()==1){const auto bounds=objectFootprint(doc.objects().first().toObject()).boundingRect();check(near(bounds.left(),crossing.x(),1e-6) && near(bounds.top(),crossing.y(),1e-6),"committed CAD geometry starts at exact construction axes");}
 const auto full=doc.data();index=doc.undo.index();doc.undo.undo();check(doc.objects().isEmpty() && doc.undo.index()==index-1 && doc.workingLevelId()==level,"one Undo removes profile and retains construction references");doc.undo.redo();check(doc.data()==full,"Redo restores profile on the same working plane");
 const auto path=out.filePath("native-datums.kriv");check(window.savePath(path) && window.openPath(path) && doc.data()==full,"native save/open retains construction scene");check(window.grab().save(out.filePath("04-plan-reopened.png")),"capture reopened native scene");
 return check.result();
}
}

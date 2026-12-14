#include "window.hpp"
#include "viewport.hpp"
#include "final_render.hpp"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCheckBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTabBar>
#include <QTest>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <stdexcept>
namespace kriv {
namespace {
void expect(bool ok,const char *message){if(!ok)throw std::runtime_error(message);qInfo().noquote()<<"PASS"<<message;}
bool until(const std::function<bool()> &fn,int ms){QElapsedTimer t;t.start();while(!fn()&&t.elapsed()<ms)QTest::qWait(20);return fn();}
void tool(Window &w,const char *id){auto *a=w.findChild<QAction *>(id);expect(a,"existing action found");for(auto *b:w.findChildren<QToolButton *>())if(b->defaultAction()==a&&b->isVisible()&&b->visibleRegion().contains(b->rect().center())){QTest::mouseClick(b,Qt::LeftButton);QTest::qWait(150);return;}throw std::runtime_error("Tool not visible/reachable");}
QTreeWidgetItem *objectRow(QTreeWidget *tree,const QString &id){QTreeWidgetItemIterator it(tree);while(*it){if((*it)->data(0,Qt::UserRole).toString()==id)return *it;++it;}return nullptr;}
void selectRow(Window &w,const QString &id){auto *tree=w.findChild<QTreeWidget *>("scene-tree");auto *row=objectRow(tree,id);expect(row,"scene object row exists");tree->scrollToItem(row);QTest::qWait(50);QTest::mouseClick(tree->viewport(),Qt::LeftButton,{},tree->visualItemRect(row).center());QTest::qWait(100);expect(w.document().selection()==id,"ordinary scene click selects object");}
}
int runPublicQualityFrame(Window &w,const QString &directory) {
    const QDir out(directory);
    try {
        QDir().mkpath(directory);const auto source=w.document().data();
        QFile seedFile(":/assets/demo.kriv");expect(seedFile.open(QIODevice::ReadOnly),"public canonical geometry available");const auto seed=QJsonDocument::fromJson(seedFile.readAll()).object();
        auto geometry=source.value("room").toObject();auto canonical=seed.value("room").toObject();
        for(const auto *key:{"lightGraph","lighting"}){geometry.remove(key);canonical.remove(key);}
        auto objects=source.value("objects").toArray();auto seedObjects=seed.value("objects").toArray();
        for(int i=0;i<objects.size();++i){auto item=objects[i].toObject();if(item.value("kind")=="lamp")item.remove("brightness");objects[i]=item;}
        for(int i=0;i<seedObjects.size();++i){auto item=seedObjects[i].toObject();if(item.value("kind")=="lamp")item.remove("brightness");seedObjects[i]=item;}
        expect(geometry==canonical&&objects==seedObjects&&source.value("assets")==seed.value("assets"),"quality scene preserves public geometry and materials; only lighting may differ");
        auto *tabs=w.findChild<QTabBar *>("workspace-tabs");QTest::mouseClick(tabs,Qt::LeftButton,{},tabs->tabRect(2).center());
        expect(until([&]{return w.viewport()->ready();},5000),"live public scene ready");tool(w,"view-rendered");
        tool(w,"final-render");auto *d=w.findChild<FinalRenderDialog *>("final-render-dialog");expect(d&&d->isVisible(),"native PNG dialog opens");
        d->findChild<QLineEdit *>("render-output")->setText(out.absoluteFilePath("Public demo quality.png"));
        d->findChild<QSpinBox *>("render-width")->setValue(1280);d->findChild<QSpinBox *>("render-height")->setValue(800);
        d->findChild<QSpinBox *>("render-samples")->setValue(128);d->findChild<QSpinBox *>("render-threads")->setValue(4);
        QSignalSpy finished(d,&FinalRenderDialog::completed);QTest::mouseClick(d->findChild<QPushButton *>("render-start"),Qt::LeftButton);
        expect(until([&]{return !finished.isEmpty();},180000),"public quality render finishes");
        expect(finished[0][0].toBool(),qPrintable(d->findChild<QLabel *>("render-status")->text()));
        expect(QImage(out.filePath("Public demo quality.png")).size()==QSize(1280,800),"real 1280x800 128-sample PNG saved");
        expect(w.document().data()==source,"quality frame does not alter the public example");
        d->grab().save(out.filePath("quality-native-dialog.png"));d->reject();w.grab().save(out.filePath("quality-native-window.png"));
        QFile f(out.filePath("quality.json"));if(f.open(QIODevice::WriteOnly))f.write(QJsonDocument(QJsonObject{{"passed",true},{"width",1280},{"height",800},{"samples",128},{"threads",4},{"lightingPreset",source.value("room").toObject().value("lighting").toInt()},{"scope","canonical public geometry/materials with configured document lighting, actual CPU render, no postprocessing"}}).toJson());
        return 0;
    } catch(const std::exception &e){qCritical().noquote()<<e.what();w.grab().save(out.filePath("failure.png"));return 1;}
}
int runDirectLightSmoke(Window &w,const QString &directory) {
    const QDir out(directory);
    try {
        QDir().mkpath(directory);const auto source=w.document().data();QString id;
        auto *policy=w.findChild<QAction *>("placement-policy");
        expect(policy && !policy->isChecked(),"new workspace starts in Free");
        policy->trigger();
        expect(w.document().plannerPlacement() && w.document().data()==source,"Planner enables interactions without editing the project");
        for(const auto &value:source.value("motions").toArray()){const auto m=value.toObject();if(m.value("type")=="light"){id=m.value("id").toString();break;}}
        const bool bound=!id.isEmpty();
        if(!bound)for(const auto &value:w.document().objects()) {
            const auto item=value.toObject();
            if(item.value("kind")=="lamp" && !item.value("on").toBool()){id=item.value("id").toString();break;}
        }
        expect(!id.isEmpty(),"public project contains a lamp or light control");QJsonObject lamp;
        for(const auto &value:w.document().objects())if(value.toObject().value("id")==id)lamp=value.toObject();
        expect(!lamp.isEmpty(),"light binding owns a rendered object");
        auto *tabs=w.findChild<QTabBar *>("workspace-tabs");QTest::mouseClick(tabs,Qt::LeftButton,{},tabs->tabRect(2).center());
        expect(until([&]{return w.viewport()->ready();},5000),"real OpenGL scene ready");tool(w,"view-rendered");
        selectRow(w,id);w.viewport()->setFocus();QTest::keyClick(w.viewport(),Qt::Key_Period);QTest::qWait(200);
        QString other;for(const auto &v:w.document().objects())if(v.toObject().value("id")!=id){other=v.toObject().value("id").toString();break;}
        selectRow(w,other);const auto camera=w.viewport()->cameraPosition();const int history=w.document().undo.index();
        const auto p=w.viewport()->project(QVector3D(lamp.value("x").toDouble(),lamp.value("y").toDouble()+lamp.value("h").toDouble()*.84,lamp.value("z").toDouble())).toPoint();
        auto active=[&]{if(!bound)return w.document().lightState(id).value_or(false);for(const auto &v:w.document().data().value("motions").toArray()){const auto m=v.toObject();if(m.value("id")==id)return m.value("active").toBool();}return false;};
        expect(!active(),"light starts off");
        QTest::mouseClick(w.viewport(),Qt::LeftButton,{},p);QTest::qWait(80);
        expect(!active() && w.document().selection()==id && w.document().data()==source &&
               w.document().undo.index()==history,"ordinary Planner click selects without changing light or history");
        QTest::mouseClick(w.viewport(),Qt::LeftButton,{},p);
        expect(!active() && w.document().undo.index()==history,"reselecting a lamp never switches it");
        selectRow(w,other);QTest::qWait(100);
        const auto selection=w.document().selection();
        const auto before=w.viewport()->grabFramebuffer();w.grab().save(out.filePath("light-off.png"));
        QTest::mouseClick(w.viewport(),Qt::LeftButton,Qt::AltModifier,p);QTest::qWait(150);
        expect(active() && w.document().undo.index()==history+1,"Alt-click turns the light on in one operation");
        bool itemOn=false;for(const auto &value:w.document().objects())if(value.toObject().value("id")==id)itemOn=value.toObject().value("on").toBool();expect(itemOn,"bound lamp on-state changes in the document");
        expect(w.document().selection()==selection&&w.viewport()->cameraPosition()==camera,"light click preserves selection and camera");
        const auto after=w.viewport()->grabFramebuffer();int changed=0;
        for(int y=0;y<before.height();y+=2)for(int x=0;x<before.width();x+=2)if(before.pixel(x,y)!=after.pixel(x,y))++changed;
        expect(changed>20,"actual rendered light pixels change from the same camera");w.grab().save(out.filePath("light-on.png"));
        QTest::mouseClick(w.viewport(),Qt::LeftButton,Qt::AltModifier,p);QTest::qWait(100);
        expect(!active()&&w.document().selection()==selection&&w.viewport()->cameraPosition()==camera,"second Alt-click turns light off without a jump");
        policy->trigger();selectRow(w,other);
        QTest::mouseClick(w.viewport(),Qt::LeftButton,{},p);expect(w.document().selection()==id&&!active(),"free placement retains ordinary selection rather than interaction");policy->trigger();
        auto *control=w.findChild<QCheckBox *>("item-light-switch");
        expect(control && control->isVisible() && !control->isChecked(),"selected light exposes its actual switch");
        const auto unlit=w.document().data();
        auto *quick=w.findChild<QToolButton *>("direct-fixture-switch");
        expect(quick && quick->isVisible() && !quick->isChecked() && quick->text()=="Light off","Planner offers a separate switch on the selected lamp");
        QTest::mouseClick(quick,Qt::LeftButton);QTest::qWait(80);
        expect(active() && quick->isChecked() && control->isChecked() && quick->text()=="Light on","inline light action and inspector agree");
        w.document().undo.undo();
        expect(w.document().data()==unlit && !quick->isChecked() && quick->text()=="Light off","undo restores the direct light control");
        QTest::mouseClick(control,Qt::LeftButton,{},QPoint(8,control->height()/2));
        expect(active() && control->isChecked(),"property switch and lamp agree");
        const auto lit=w.document().data();
        expect(lit.value("motions")==source.value("motions") || bound,"plain lamp does not create bindings");
        w.document().undo.undo();
        expect(w.document().data()==unlit && !control->isChecked(),"one Undo restores lamp and checkbox");
        w.document().undo.redo();
        const auto copy=out.filePath("public-light-copy.kriv");
        expect(w.document().data()==lit && w.savePath(copy) && w.openPath(copy) && w.document().data()==lit,
               "light state survives Redo, save and reopen");
        QFile f(out.filePath("light.json"));if(f.open(QIODevice::WriteOnly))f.write(QJsonDocument(QJsonObject{{"passed",true},{"changedPixels",changed},{"scope","public synthetic lamp fixture; private hall switch NOT tested"}}).toJson());return 0;
    } catch(const std::exception &e){qCritical().noquote()<<e.what();w.grab().save(out.filePath("failure.png"));return 1;}
}
}

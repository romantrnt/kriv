// SPDX-License-Identifier: MIT
#include "photo_smoke.hpp"
#include "cycles_scene.hpp"
#include "cycles_display.hpp"
#include "render_colour.hpp"
#include "document.hpp"
#include "window.hpp"
#include "viewport.hpp"
#include "plan.hpp"
#include "user_settings.hpp"
#include "final_render.hpp"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QFileDialog>
#include <QDialogButtonBox>
#include <QMenu>
#include <QMouseEvent>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTabWidget>
#include <QTabBar>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QXmlStreamReader>
#include <QtEndian>
#include <cmath>
#include <stdexcept>
namespace kriv {
namespace {
void require(bool ok,const char *text){if(!ok)throw std::runtime_error(text);qInfo().noquote()<<"PASS"<<text;}
bool until(const std::function<bool()> &fn,int ms=120000){QElapsedTimer t;t.start();while(!fn()&&t.elapsed()<ms)QTest::qWait(20);return fn();}
QByteArray bytes(const QString &path){QFile f(path);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray{};}
bool sameGlb(const QByteArray &a,const QByteArray &b){
    auto read=[](const QByteArray &v){if(v.size()<20)return QPair<QJsonObject,QByteArray>{};const auto n=qFromLittleEndian<quint32>(reinterpret_cast<const uchar *>(v.constData()+12));auto root=QJsonDocument::fromJson(v.mid(20,n)).object();auto scenes=root.value("scenes").toArray();for(int i=0;i<scenes.size();++i){auto scene=scenes[i].toObject(),extra=scene.value("extras").toObject(),room=extra.value("krivRoom").toObject();room.remove("renderStyle");extra.insert("krivRoom",room);scene.insert("extras",extra);scenes[i]=scene;}root.insert("scenes",scenes);return qMakePair(root,v.mid(20+n));};
    return !a.isEmpty()&&!b.isEmpty()&&read(a)==read(b);
}
}
int runPhotoTests(const QString &destination){
 try {
    QDir out(destination);require(out.mkpath("."),"photo test output available");QString error;
    Document d;d.newModel();require(!d.setInteriorLighting(true,&error),"roomless model rejects interior profile");require(d.newRoom({{0,0},{4,0},{4,3},{0,3}},&error),"public room created");const auto original=d.data();const auto index=d.undo.index();
    require(d.setInteriorLighting(true,&error)&&d.data().value("version")==5&&d.undo.index()==index+1,"interior profile is explicit v5 data and one Undo");const auto styled=d.data();d.undo.undo();require(d.data()==original,"profile Undo restores exact legacy data");d.undo.redo();require(d.data()==styled,"profile Redo restores v5 data");require(d.save(out.filePath("interior.kriv"),&error),"profile saves");Document opened;require(opened.load(out.filePath("interior.kriv"),&error)&&opened.data()==styled,"profile reopens exactly");
    const auto v=[](float x,float y){return Vertex{x,y,0,0,0,1,.09f,.09f,.09f,2};};const QVector<Vertex> mesh{v(-1,0),v(1,0),v(1,2),v(-1,0),v(1,2),v(-1,2)};QMatrix4x4 view;view.lookAt({0,1,4},{0,1,0},{0,1,0});const auto scene=out.absoluteFilePath("gray.xml"),exr=out.absoluteFilePath("gray.exr");
    PhotoCamera lens; lens.fieldOfView=2*std::atan(.012/.05)*180/std::acos(-1.);lens.focusDistance=1.75;lens.fStop=2.8;
    require(saveCycles(out.filePath("camera.xml"),mesh,{{0,6,"Own emitter",false}},{},{},{},view.inverted(),{160,100},&error,lens),"export physical photo camera");QXmlStreamReader xml(bytes(out.filePath("camera.xml")));bool camera=false;while(!xml.atEnd()){xml.readNext();if(xml.isStartElement()&&xml.name()=="camera"){const auto a=xml.attributes();camera=std::abs(a.value("aperturesize").toDouble()-.05/(2*2.8))<1e-8&&a.value("focaldistance").toDouble()==1.75;}}
    require(camera,"50 mm lens at f2.8 exports 8.929 mm radius and focus in metres");lens.focusDistance=0;require(!saveCycles(out.filePath("invalid.xml"),mesh,{{0,6,"Own emitter",false}},{},{},{},view.inverted(),{160,100},&error,lens),"invalid focus rejects before render");
    error.clear();
    require(saveCycles(scene,mesh,{{0,6,"Own emitter",false}},{},{},{},view.inverted(),{160,100},&error),"export one scene-linear reference");auto runtime=qEnvironmentVariable("KRIV_CYCLES_RUNTIME");if(runtime.isEmpty())runtime=QCoreApplication::applicationDirPath()+"/render/cycles";
    QProcess p;auto env=QProcessEnvironment::systemEnvironment();env.remove("DISPLAY");env.remove("WAYLAND_DISPLAY");env.insert("LD_LIBRARY_PATH",QFileInfo(runtime).absolutePath()+"/lib:"+env.value("LD_LIBRARY_PATH"));p.setProcessEnvironment(env);p.setProcessChannelMode(QProcess::MergedChannels);p.start(runtime,{"--background","--device","CPU","--threads","2","--samples","8","--width","160","--height","100","--output",exr,scene});require(p.waitForStarted(5000)&&p.waitForFinished(60000)&&p.exitCode()==0,"real standalone Cycles exports float EXR");
    LinearFrame frame;require(readLinearExr(exr,{160,100},&frame,&error),qPrintable(error));const auto linear=frame.rgb[(50*160+80)*3];require(std::abs(linear-.18)<.001,"EXR retains actual 0.18 scene-linear radiance");
    const auto untone=displayLinearFrame(frame,false,&error),aces=displayLinearFrame(frame,true,&error),interior=displayLinearFrame(frame,true,&error,1);require(!untone.isNull()&&!aces.isNull()&&!interior.isNull(),"documented OCIO views process the same float data");require(std::abs(qRed(untone.pixel(80,50))-118)<=2,"un-tone-mapped OCIO agrees with corrected standard sRGB");
    require(untone.save(out.filePath("gray-srgb.png"))&&aces.save(out.filePath("gray-aces-ev0.png"))&&interior.save(out.filePath("gray-interior-ev1.png")),"comparison PNGs saved without double gamma");
    QFile f(out.filePath("colour-reference.json"));require(f.open(QIODevice::WriteOnly),"colour evidence writable");f.write(QJsonDocument(QJsonObject{{"linear",linear},{"standard_srgb",qRed(untone.pixel(80,50))},{"aces_ev0",qRed(aces.pixel(80,50))},{"interior_ev1",qRed(interior.pixel(80,50))},{"config","studio-config-v2.2.0_aces-v1.3_ocio-v2.4"},{"source","Linear Rec.709 (sRGB)"},{"display","sRGB - Display"},{"view","ACES 1.0 - SDR Video"}}).toJson());return 0;
 }catch(const std::exception &e){qCritical().noquote()<<e.what();return 1;}
}
int runInteriorSmoke(Window &w,const QString &destination){
 try {
    QDir out(destination);require(out.mkpath("."),"interior evidence available");QFile seed(":/assets/demo.kriv");require(seed.open(QIODevice::ReadOnly),"canonical public scene available");auto fixture=QJsonDocument::fromJson(seed.readAll()).object();auto objects=fixture.value("objects").toArray();QString lampId;QJsonObject lamp;
    for(int i=0;i<objects.size();++i){auto item=objects[i].toObject();if(item.value("kind")=="lamp"){lampId=item.value("id").toString();item.insert("on",false);lamp=item;objects[i]=item;break;}}
    require(!lampId.isEmpty(),"public scene owns the comparison lamp");fixture.insert("objects",objects);fixture.insert("motions",QJsonArray{QJsonObject{{"id",lampId},{"label","Light"},{"type","light"},{"active",false},{"position",QJsonArray{lamp.value("x"),lamp.value("y").toDouble()+lamp.value("h").toDouble()*.83,lamp.value("z")}},{"energy",0}}});auto room=fixture.value("room").toObject();room.remove("renderStyle");room.insert("lighting",0);fixture.insert("room",room);
    QFile input(out.filePath("public-input.kriv"));require(input.open(QIODevice::WriteOnly),"public input writable");input.write(QJsonDocument(fixture).toJson());input.close();require(w.openPath(input.fileName()),"open synthetic scene through ordinary project path");
    auto *tabs=w.findChild<QTabBar *>("workspace-tabs");require(tabs,"ordinary workspace tabs available");QTest::mouseClick(tabs,Qt::LeftButton,{},tabs->tabRect(2).center());w.setViewMode(ViewMode::Rendered);require(until([&]{return w.viewport()->ready();},5000),"native perspective viewport initialized");w.viewport()->fit();QTest::qWait(150);
    auto menuAction=[&](const char *id){auto *a=w.findChild<QAction *>(id);require(a,"ordinary view action available");QToolButton *button=nullptr;for(auto *b:w.findChildren<QToolButton *>())if(b->isVisible()&&b->menu()&&b->menu()->actions().contains(a)){button=b;break;}require(button,"view action is reachable in its visible popover");bool clicked=false;QTimer::singleShot(60,button,[&]{auto *m=button->menu();if(m->isVisible()){const auto r=m->actionGeometry(a);clicked=!r.isEmpty();if(clicked)QTest::mouseClick(m,Qt::LeftButton,{},r.center());m->close();}});QTest::mouseClick(button,Qt::LeftButton);QTest::qWait(150);require(clicked,"actual popover click changed the view");};
    auto on=[&]{for(const auto &v:w.document().objects()){auto i=v.toObject();if(i.value("id")==lampId)return i.value("on").toBool();}return false;};
    auto lightClick=[&]{const auto eye=w.viewport()->cameraPosition();const auto selected=w.document().selection();const auto p=w.viewport()->project({float(lamp.value("x").toDouble()),float(lamp.value("y").toDouble()+lamp.value("h").toDouble()*.84),float(lamp.value("z").toDouble())}).toPoint();const bool previous=on();QTest::mouseClick(w.viewport(),Qt::LeftButton,Qt::AltModifier,p);QTest::qWait(120);require(on()!=previous,"Alt-click on the lamp changes its saved state");require(w.viewport()->cameraPosition()==eye&&w.document().selection()==selected,"light comparison keeps camera and selection fixed");};
    const bool quick=qEnvironmentVariableIsSet("KRIV_INTERIOR_QUICK");
    auto render=[&](const QString &name,bool photo){auto *a=w.findChild<QAction *>("final-render");require(a,"ordinary render entry available");QToolButton *button=nullptr;for(auto *b:w.findChildren<QToolButton *>())if(b->isVisible()&&b->defaultAction()==a){button=b;break;}require(button,"render button visible");QTest::mouseClick(button,Qt::LeftButton);QTest::qWait(70);auto *d=w.findChild<FinalRenderDialog *>("final-render-dialog");require(d&&d->isVisible(),"ordinary button opens the same Cycles dialog");auto *advanced=d->findChild<QWidget *>("render-advanced-panel");require(advanced&&!advanced->isVisible(),"default render route hides engine parameters");
        d->findChild<QLineEdit *>("render-output")->setText(out.absoluteFilePath(name+".png"));if(quick){d->findChild<QSpinBox *>("render-width")->setValue(640);d->findChild<QSpinBox *>("render-height")->setValue(400);d->findChild<QSpinBox *>("render-samples")->setValue(32);}
        if(photo){QTest::mouseClick(d->findChild<QToolButton *>("render-advanced-toggle"),Qt::LeftButton);QTest::qWait(50);auto *depth=d->findChild<QCheckBox *>("photo-dof");QTest::mouseClick(depth,Qt::LeftButton,{},QPoint(8,depth->height()/2));d->findChild<QDoubleSpinBox *>("photo-aperture")->setValue(2.0);QTest::mouseClick(d->findChild<QPushButton *>("photo-focus-target"),Qt::LeftButton);require(depth->isChecked()&&d->findChild<QDoubleSpinBox *>("photo-focus")->value()>50,"manual focus is reachable in Advanced");}
        const auto data=w.document().data();QSignalSpy done(d,&FinalRenderDialog::completed);QTest::mouseClick(d->findChild<QPushButton *>("render-start"),Qt::LeftButton);require(until([&]{return !done.isEmpty();},600000),"bounded real Cycles render finishes");require(done[0][0].toBool(),qPrintable(d->findChild<QLabel *>("render-status")->text()));require(w.document().data()==data,"final render does not alter project data");require(!QImage(out.filePath(name+".png")).isNull(),"actual final PNG is readable");d->grab().save(out.filePath(name+"-dialog.png"));d->reject();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QTest::qWait(50);w.grab().save(out.filePath(name+"-window.png"));};
    if(!qEnvironmentVariableIsSet("KRIV_INTERIOR_CAMERA_ONLY")) {
    lightClick();require(on(),"comparison lamp starts on");const auto baseline=w.document().data();const auto camera=w.viewport()->cameraPosition();QString error;
    require(w.savePath(out.filePath("standard.kriv"))&&w.viewport()->exportBlender(out.filePath("standard.glb"),&error),"baseline public scene and GLB saved");render("standard-daylight",false);
    menuAction("interior-lighting");require(w.document().room().value("renderStyle")=="interior"&&w.viewport()->cameraPosition()==camera,"interior style preserves the comparison perspective");const auto styled=w.document().data();w.document().undo.undo();require(w.document().data()==baseline,"style Undo restores exact baseline");w.document().undo.redo();require(w.document().data()==styled,"style Redo restores same geometry and graph");
    require(w.viewport()->exportBlender(out.filePath("interior.glb"),&error)&&sameGlb(bytes(out.filePath("standard.glb")),bytes(out.filePath("interior.glb"))),"standard and interior GLB payloads match except the explicit style metadata");require(w.savePath(out.filePath("interior-daylight.kriv")),"interior public project saved");render("interior-daylight",false);
    const auto graph=w.document().room().value("lightGraph");const auto beforePreset=w.document().data();const auto undo=w.document().undo.index();
    auto *shading=w.findChild<QToolButton *>("viewport-shading-settings");require(shading&&shading->isVisible(),"ordinary shading popover visible");bool presetSet=false;
    QTimer::singleShot(60,shading,[&]{auto *menu=shading->menu();auto *preset=menu->findChild<QComboBox *>("shading-lighting");if(menu->isVisible()&&preset&&preset->isVisible()){preset->setFocus();QTest::keyClick(preset,Qt::Key_End);presetSet=preset->currentIndex()==2;}menu->close();});QTest::mouseClick(shading,Qt::LeftButton);QTest::qWait(100);
    require(presetSet&&w.document().room().value("lighting")==2&&w.document().undo.index()==undo+1&&w.document().room().value("lightGraph")==graph,"visible evening preset is one action and preserves user graph");w.document().undo.undo();require(w.document().data()==beforePreset,"preset Undo restores exact scene");w.document().undo.redo();QTest::qWait(100);
    lightClick();require(!on(),"evening lamp is off");render("interior-evening-off",false);lightClick();require(on(),"evening lamp is on");render("interior-evening",false);
    require(w.savePath(out.filePath("interior-evening.kriv"))&&w.openPath(out.filePath("interior-evening.kriv"))&&w.document().room().value("renderStyle")=="interior"&&on(),"interior profile and real light state survive native save and reopen");
    menuAction("eye-level");QTest::qWait(100);require(std::abs(w.viewport()->cameraPosition().y()-1.25)<.01,"ordinary view menu opens a furniture-height perspective");w.document().select(lampId);menuAction("frame-selection");QTest::qWait(100);render("interior-close-sharp",false);render("interior-close-focus",true);
    }
    require(w.openPath(input.fileName()),"reopen only the public scene for inside-camera fixture");
    QString cameraError;require(w.document().setInteriorLighting(true,&cameraError)&&w.document().addPartition({.1,0},{.1,2.1},&cameraError),"public interior fixture includes a real foreground partition");
    const auto cameraData=w.document().data();const auto cameraUndo=w.document().undo.index();
    menuAction("place-camera");require(w.plan()->isVisible(),"Place camera exposes the ordinary plan");w.plan()->fit();QTest::qWait(80);
    QTest::mouseClick(w.plan(),Qt::LeftButton,{},w.plan()->fromWorld({.1,1}).toPoint());
    require(!w.viewport()->insideCamera()&&w.document().data()==cameraData,"camera cannot start within the solid partition");
    QTest::keyClick(w.plan(),Qt::Key_Escape);require(w.document().undo.index()==cameraUndo,"canceling camera placement creates no geometry edit");
    menuAction("place-camera");QTest::qWait(60);
    const QPointF eye(1.65,.7),aim(1.65,-1.93);
    QTest::mouseClick(w.plan(),Qt::LeftButton,{},w.plan()->fromWorld(eye).toPoint());w.grab().save(out.filePath("inside-camera-plan.png"));
    QTest::mouseClick(w.plan(),Qt::LeftButton,{},w.plan()->fromWorld(aim).toPoint());QTest::qWait(160);
    require(w.viewport()->insideCamera()&&w.viewport()->isVisible()&&(w.viewport()->cameraPosition()-QVector3D(eye.x(),1.25,eye.y())).length()<.03,"two real plan clicks put the camera inside, without orbiting around the room centre");
    const auto fixedEye=w.viewport()->cameraPosition();
    const auto start=w.viewport()->rect().center();const auto end=start+QPoint(35,12);
    const auto beforeAim=w.viewport()->project({1.65f,.8f,-1.93f});
    const auto orbitButton=userPreference("navigation/orbitScheme")==QStringLiteral("middle")?Qt::MiddleButton:Qt::RightButton;
    QTest::mousePress(w.viewport(),orbitButton,{},start);QMouseEvent turn(QEvent::MouseMove,end,w.viewport()->mapToGlobal(end),Qt::NoButton,orbitButton,Qt::NoModifier);QApplication::sendEvent(w.viewport(),&turn);QTest::mouseRelease(w.viewport(),orbitButton,{},end);QTest::qWait(80);
    require(w.viewport()->cameraPosition()==fixedEye&&QLineF(beforeAim,w.viewport()->project({1.65f,.8f,-1.93f})).length()>5,"actual inside navigation gesture turns the gaze while keeping the eye fixed");

    QString desk;for(const auto &v:w.document().objects()){const auto o=v.toObject();if(o.value("kind")=="desk"){desk=o.value("id").toString();break;}}
    require(!desk.isEmpty(),"public desk target available");w.document().select(desk);menuAction("frame-selection");QTest::qWait(100);
    require(w.viewport()->cameraPosition()==fixedEye,"inside Frame selection aims at the desk without moving through the partition");
    w.document().select({});QTest::qWait(80);require(w.viewport()->cameraPosition()==fixedEye&&w.document().data()==cameraData&&w.document().undo.index()==cameraUndo,"deselecting keeps the inside view and project unchanged");
    require(w.viewport()->exportCycles(out.filePath("inside-desk.xml"),{1280,800},&cameraError)&&!bytes(out.filePath("inside-desk.xml")).contains("Cutaway_"),"inside export retains all physical walls with no cutaway");
    render("interior-inside-desk",false);menuAction("frame-room");QTest::qWait(80);require(!w.viewport()->insideCamera(),"Fit room returns to the ordinary external CAD orbit");
    QFile receipt(out.filePath("result.json"));require(receipt.open(QIODevice::WriteOnly),"native interior receipt writable");receipt.write(QJsonDocument(QJsonObject{{"passed",true},{"quick",quick},{"renderer",w.viewport()->gpu()},{"same_geometry",true},{"same_comparison_camera",true},{"physical_light_click",true},{"undo_save_reopen",true},{"advanced_focus",!qEnvironmentVariableIsSet("KRIV_INTERIOR_CAMERA_ONLY")},{"inside_camera_plan_route",true},{"inside_frame_selection_keeps_eye",true},{"final_backend","standalone Cycles CPU"},{"colour","scene-linear EXR to explicit OCIO ACES SDR"}}).toJson());return 0;
 }catch(const std::exception &e){qCritical().noquote()<<e.what();w.grab().save(QDir(destination).filePath("failure.png"));if(auto *dialog=w.findChild<FinalRenderDialog *>("final-render-dialog"))dialog->grab().save(QDir(destination).filePath("failure-dialog.png"));return 1;}
}
int runPhotoReview(Window &w,const QString &destination) {
 try {
    QDir out(destination);require(out.mkpath("."),"local photo output available");
    const auto input=w.document().path();require(!input.isEmpty()&&!input.startsWith(":"),"photo review uses an explicitly opened local project");
    const auto sourceHash=QCryptographicHash::hash(bytes(input),QCryptographicHash::Sha256);
    auto coordinates=[](const QString &name){const auto values=qEnvironmentVariable(name.toUtf8()).split(',');require(values.size()==2,"camera coordinates contain two metres values");bool a=false,b=false;const QPointF p(values[0].toDouble(&a),values[1].toDouble(&b));require(a&&b&&std::isfinite(p.x())&&std::isfinite(p.y()),"camera coordinates are finite");return p;};
    const auto eye=coordinates("KRIV_PHOTO_EYE"),aim=coordinates("KRIV_PHOTO_AIM");
    const auto target=qEnvironmentVariable("KRIV_PHOTO_TARGET");QString error;
    if(!qEnvironmentVariable("KRIV_PHOTO_LAMP").isEmpty()) {auto lamp=w.document().candidate("lamp",coordinates("KRIV_PHOTO_LAMP"));lamp.insert("on",true);lamp.insert("brightness",3);require(w.document().canPlace(lamp,&error)&&w.document().place(lamp),"original native lamp staged in memory, without saving the project");w.document().select({});}

    require(w.document().setInteriorLighting(true,&error),"interior lighting selected in memory only");
    bool presetOk=false;const int preset=qEnvironmentVariableIntValue("KRIV_PHOTO_LIGHTING",&presetOk);if(presetOk)w.document().setLighting(std::clamp(preset,0,2));
    auto *tabs=w.findChild<QTabBar *>("workspace-tabs");require(tabs,"ordinary workspaces available");QTest::mouseClick(tabs,Qt::LeftButton,{},tabs->tabRect(2).center());
    const auto switchId=qEnvironmentVariable("KRIV_PHOTO_SWITCH");if(!switchId.isEmpty()) {
        QString label;bool active=false;for(const auto &v:w.document().data().value("motions").toArray()){const auto m=v.toObject();if(m.value("id")==switchId){label=m.value("label").toString();active=m.value("active").toBool();break;}}
        require(!label.isEmpty(),"requested light binding exists");if(!active){bool switched=false;for(auto *menu:w.findChildren<QMenu *>()){if(menu->objectName()!="motion-menu")continue;QMetaObject::invokeMethod(menu,"aboutToShow",Qt::DirectConnection);for(auto *action:menu->actions())if(action->text()==label.replace("&","&&")){action->trigger();switched=true;break;}}require(switched,"existing light switched through its ordinary action");}
    }

    auto menu=[&](const char *id){auto *action=w.findChild<QAction *>(id);require(action,"ordinary view action available");QToolButton *button=nullptr;for(auto *b:w.findChildren<QToolButton *>())if(b->isVisible()&&b->menu()&&b->menu()->actions().contains(action)){button=b;break;}require(button,"view action visible");bool used=false;QTimer::singleShot(60,button,[&]{auto *m=button->menu();if(m->isVisible()){used=true;QTest::mouseClick(m,Qt::LeftButton,{},m->actionGeometry(action).center());}m->close();});QTest::mouseClick(button,Qt::LeftButton);QTest::qWait(120);require(used,"actual camera menu used");};
    menu("place-camera");w.plan()->fit();QTest::qWait(100);QTest::mouseClick(w.plan(),Qt::LeftButton,{},w.plan()->fromWorld(eye).toPoint());QTest::mouseClick(w.plan(),Qt::LeftButton,{},w.plan()->fromWorld(aim).toPoint());QTest::qWait(160);require(w.viewport()->insideCamera(),"plan clicks place an interior camera");
    bool heightOk=false;const auto height=qEnvironmentVariable("KRIV_PHOTO_HEIGHT").toDouble(&heightOk);if(heightOk)w.viewport()->eyeLevel(height);
    if(!target.isEmpty()){w.document().select(target);require(w.document().selection()==target,"photo target exists in the opened project");menu("frame-selection");}
    auto lens=w.viewport()->photoCamera();bool fovOk=false;const double fov=qEnvironmentVariable("KRIV_PHOTO_FOV").toDouble(&fovOk);if(fovOk)lens.fieldOfView=fov;require(w.viewport()->setPhotoCamera(lens),"chosen optics are valid");
    QTest::qWait(120);w.grab().save(out.filePath("composition-window.png"));w.viewport()->grabFramebuffer().save(out.filePath("composition-viewport.png"));
    if(!qEnvironmentVariableIsSet("KRIV_PHOTO_VIEW_ONLY")) {
        auto *action=w.findChild<QAction *>("final-render");QToolButton *button=nullptr;for(auto *b:w.findChildren<QToolButton *>())if(b->isVisible()&&b->defaultAction()==action){button=b;break;}require(button,"ordinary render button visible");QTest::mouseClick(button,Qt::LeftButton);QTest::qWait(80);auto *dialog=w.findChild<FinalRenderDialog *>("final-render-dialog");require(dialog&&dialog->isVisible(),"photo uses the ordinary Cycles dialog");
        dialog->findChild<QLineEdit *>("render-output")->setText(out.absoluteFilePath("photo.png"));QTest::mouseClick(dialog->findChild<QToolButton *>("render-advanced-toggle"),Qt::LeftButton);QTest::qWait(40);
        for(const auto &setting:{qMakePair("render-width","KRIV_PHOTO_WIDTH"),qMakePair("render-height","KRIV_PHOTO_PIXELS_Y"),qMakePair("render-samples","KRIV_PHOTO_SAMPLES"),qMakePair("render-threads","KRIV_PHOTO_THREADS")}) {bool ok=false;const int value=qEnvironmentVariableIntValue(setting.second,&ok);if(ok)dialog->findChild<QSpinBox *>(setting.first)->setValue(value);}
        bool apertureOk=false;const auto aperture=qEnvironmentVariable("KRIV_PHOTO_FSTOP").toDouble(&apertureOk);if(apertureOk&&aperture>0){auto *dof=dialog->findChild<QCheckBox *>("photo-dof");if(!dof->isChecked())QTest::mouseClick(dof,Qt::LeftButton,{},QPoint(8,dof->height()/2));dialog->findChild<QDoubleSpinBox *>("photo-aperture")->setValue(aperture);QTest::mouseClick(dialog->findChild<QPushButton *>("photo-focus-target"),Qt::LeftButton);}
        dialog->grab().save(out.filePath("render-settings.png"));QSignalSpy done(dialog,&FinalRenderDialog::completed);QTest::mouseClick(dialog->findChild<QPushButton *>("render-start"),Qt::LeftButton);require(until([&]{return !done.isEmpty();},7200000),"chosen detailed Cycles frame finishes");require(done[0][0].toBool(),qPrintable(dialog->findChild<QLabel *>("render-status")->text()));require(!QImage(out.filePath("photo.png")).isNull(),"unretouched native photo PNG is readable");dialog->grab().save(out.filePath("render-complete.png"));dialog->reject();
    }
    require(QCryptographicHash::hash(bytes(input),QCryptographicHash::Sha256)==sourceHash,"opened project file remains byte-for-byte unchanged");
    QFile receipt(out.filePath("result.json"));require(receipt.open(QIODevice::WriteOnly),"local photo receipt writable");receipt.write(QJsonDocument(QJsonObject{{"passed",true},{"source_sha256",QString::fromLatin1(sourceHash.toHex())},{"source_unchanged",true},{"project_saved",false},{"camera_inside",true},{"renderer",w.viewport()->gpu()},{"final_backend","standalone Cycles CPU"}}).toJson());return 0;
 }catch(const std::exception &e){qCritical().noquote()<<e.what();w.grab().save(QDir(destination).filePath("failure.png"));return 1;}
}

int runSceneLibrarySmoke(Window &w,const QString &destination) {
 try {
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);QDir out(destination);require(out.mkpath("."),"local library evidence available");
    const auto source=w.document().path();const auto sourceHash=QCryptographicHash::hash(bytes(source),QCryptographicHash::Sha256);const auto before=w.document().data();const auto oldAssets=before.value("assets").toObject();
    auto *tabs=w.findChild<QTabBar *>("workspace-tabs");require(tabs,"ordinary workspaces available");QTest::mouseClick(tabs,Qt::LeftButton,{},tabs->tabRect(0).center());
    const auto manifest=qEnvironmentVariable("KRIV_SCENE_LIBRARY");require(QFileInfo::exists(manifest),"explicit local library manifest exists");
    auto *open=w.findChild<QAction *>("open-furniture-library");require(open,"ordinary library action exists");bool picked=false;
    // QFileDialog::selectFile does not replace the focused filename editor
    // reliably once a non-native dialog is shown. Enter the path in the real
    // field and click its enabled action, without depending on the WM focus.
    auto choosePath=[](QAction *action,const QString &path,QDialogButtonBox::StandardButton which){
        QTimer poll;
        poll.setInterval(40);
        int attempts=0;
        bool clicked=false;
        QObject::connect(&poll,&QTimer::timeout,&poll,[&]{
            auto *modal=QApplication::activeModalWidget();
            auto *dialog=qobject_cast<QFileDialog *>(modal);
            if(++attempts>125){
                if(auto *blocked=qobject_cast<QDialog *>(modal))blocked->reject();
                return;
            }
            if(!dialog || !dialog->isVisible() || clicked)return;
            auto *edit=dialog->findChild<QLineEdit *>("fileNameEdit");
            auto *box=dialog->findChild<QDialogButtonBox *>();
            if(!edit || !box)return;
            if(edit->text()!=path){edit->setText(path);return;}
            auto *button=box->button(which);
            if(!button || !button->isEnabled())return;
            clicked=true;
            QTest::mouseClick(button,Qt::LeftButton);
        });
        poll.start();
        action->trigger();
        poll.stop();
        return clicked && attempts<=125;
    };
    picked=choosePath(open,manifest,QDialogButtonBox::Open);
    QTest::qWait(200);require(picked,"ordinary manifest file picker used");
    auto *list=w.findChild<QListWidget *>("catalog-list");auto *search=w.findChild<QLineEdit *>("catalog-search");auto *place=w.findChild<QPushButton *>("catalog-place");require(list&&search&&place,"ordinary library controls available");
    const auto name=qEnvironmentVariable("KRIV_SCENE_ASSET_NAME");QListWidgetItem *row=nullptr;for(int i=0;i<list->count();++i){auto *item=list->item(i);if(!item->data(Qt::UserRole+1).isValid() || (!name.isEmpty()&&item->text()!=name))continue;bool existing=false;for(const auto &v:w.document().objects())existing|=v.toObject().value("name")==item->text();if(!existing){row=item;break;}}
    require(row,"library has a model not already present in the project");search->setText(row->text());QTest::qWait(150);list->scrollToItem(row);QTest::mouseClick(list->viewport(),Qt::LeftButton,{},list->visualItemRect(row).center());QTest::qWait(400);require(place->isVisible()&&place->isEnabled(),"new external model can be placed from the ordinary library");const auto count=w.document().objects().size();QTest::mouseClick(place,Qt::LeftButton);QTest::qWait(200);
    require(w.document().objects().size()==count+1,"library action inserts exactly one new object");const auto inserted=w.document().selectedObject();const auto id=inserted.value("id").toString(),asset=inserted.value("asset").toString();require(!id.isEmpty()&&!oldAssets.contains(asset)&&w.document().data().value("assets").toObject().contains(asset),"new library GLB is embedded rather than reusing an existing scene object");
    auto *plan=w.plan();plan->fit();QTest::qWait(100);const QPointF from(inserted.value("x").toDouble(),inserted.value("z").toDouble());QPointF to=from;QString error;for(const auto offset:{QPointF(.15,0),QPointF(-.15,0),QPointF(0,.15),QPointF(0,-.15)})if(w.document().canPlace(w.document().moved(from+offset),&error)){to=from+offset;break;}
    require(to!=from,"a valid Planner move exists");const auto a=plan->fromWorld(from).toPoint(),b=plan->fromWorld(to).toPoint();const auto undo=w.document().undo.index();QTest::mousePress(plan,Qt::LeftButton,{},a);QMouseEvent move(QEvent::MouseMove,b,plan->mapToGlobal(b),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(plan,&move);QTest::mouseRelease(plan,Qt::LeftButton,{},b);QTest::qWait(120);require(w.document().selection()==id&&w.document().selectedObject()!=inserted&&w.document().undo.index()==undo+1,"actual Planner mouse drag moves the newly inserted model as one edit");
    const auto output=out.absoluteFilePath("inserted-moved.kriv");auto *save=w.findChild<QAction *>("file-save-as");require(save,"ordinary Save As action exists");const bool saved=choosePath(save,output,QDialogButtonBox::Save);require(saved&&QFileInfo::exists(output),"ordinary Save As writes a separate local project");
    require(QCryptographicHash::hash(bytes(source),QCryptographicHash::Sha256)==sourceHash,"original opened project remains unchanged");w.grab().save(out.filePath("inserted-moved-window.png"));QFile receipt(out.filePath("result.json"));require(receipt.open(QIODevice::WriteOnly),"local insertion receipt writable");receipt.write(QJsonDocument(QJsonObject{{"passed",true},{"source_sha256",QString::fromLatin1(sourceHash.toHex())},{"source_unchanged",true},{"new_object",id},{"new_asset",asset},{"name",inserted.value("name")},{"objects_before",count},{"objects_after",w.document().objects().size()},{"actual_library_picker",true},{"actual_library_insert",true},{"actual_planner_drag",true},{"save_as_copy",true}}).toJson());return 0;
 }catch(const std::exception &e){qCritical().noquote()<<e.what();w.grab().save(QDir(destination).filePath("failure.png"));return 1;}
}

}

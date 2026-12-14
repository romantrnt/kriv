#include <QDockWidget>
#include <QStatusBar>
#include "editor_colors.hpp"
#include <QBuffer>
#include <QXmlStreamReader>
#include "cycles_scene.hpp"
#include <QFocusEvent>
#include <QInputDialog>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QUrl>
#include "user_settings.hpp"
#include "shortcut_text.hpp"
#include "library_model.hpp"
#include <QCryptographicHash>
#include "ui_preferences.hpp"
#include <QSettings>
#include <QDialog>
#include <QDialogButtonBox>
#include "window.hpp"
#include "plan.hpp"
#include "viewport.hpp"
#include "final_render.hpp"
#include "KoTriangleColorSelector.h"
#include "kis_popup_palette.h"
#include <QAction>
#include <QApplication>
#include <QPainter>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QTemporaryDir>
#include <QScopeGuard>
#include <QProcess>
#include <QJsonDocument>
#include <QLineEdit>
#include <QLineF>
#include <algorithm>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QTimer>
#include <QPushButton>
#include <QScreen>
#include <QStyle>
#include <QCursor>
#include "asset_behavior.hpp"
#include <QWheelEvent>
#include <QWindow>
#include <QCheckBox>
#include <QKeySequenceEdit>
#include <cmath>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QScrollArea>
#include <QScrollBar>
#include <QAbstractSpinBox>
#include <QListWidget>
#include <QLocale>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QTest>
#include <QToolButton>
#include <QToolBar>
#include <QLayout>
#include <stdexcept>
namespace kriv {
#include "wall_view_smoke.inc"
#include "fly_camera_smoke.inc"
#include "editor_edge_smoke.inc"
#include "render_export_smoke.inc"
#include "decor_smoke.inc"
#include "planner_fixture_smoke.inc"
// Deliver at the centre of the visible list, through the native Qt window.
// A child that unexpectedly accepts the drag must not mask a broken route.
static bool dropLocalJson(QWidget *surface,const QString &file){
    if(!surface || !surface->isVisible() || !surface->window()->windowHandle())return false;
    auto *window=surface->window()->windowHandle();
    const QPoint pos=surface->mapTo(surface->window(),surface->rect().center());
    QMimeData mime;
    mime.setUrls({QUrl::fromLocalFile(file)});
    constexpr auto allowed=Qt::CopyAction|Qt::MoveAction;
    QDragEnterEvent enter(pos,allowed,&mime,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(window,&enter);
    if(!enter.isAccepted() || enter.dropAction()!=Qt::CopyAction)return false;
    QDragMoveEvent move(pos,allowed,&mime,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(window,&move);
    if(!move.isAccepted() || move.dropAction()!=Qt::CopyAction)return false;
    QDropEvent drop(pos,allowed,&mime,Qt::NoButton,Qt::NoModifier);
    QApplication::sendEvent(window,&drop);
    return drop.isAccepted() && drop.dropAction()==Qt::CopyAction;
}
#include "preset_exchange_smoke.inc"
#include "motion_smoke.inc"
#include "library_studio_smoke.inc"
int runPreferencesSmoke(Window &,const QString &);
int runPublicQualityFrame(Window &,const QString &);
int runDirectLightSmoke(Window &,const QString &);
int runWorkspaceSmoke(Window &window,const QString &directory) {
    auto require=[](bool ok,const char *message){if(!ok)throw std::runtime_error(message);qInfo().noquote()<<"PASS"<<message;};
    auto wait=[](const std::function<bool()> &fn,int ms){QElapsedTimer t;t.start();while(!fn()&&t.elapsed()<ms)QTest::qWait(20);return fn();};
    auto holdWheel=[](QWidget *view,Qt::Key key=Qt::Key_T,Qt::KeyboardModifiers mods=Qt::NoModifier) {
        QTest::keyPress(view,key,mods);
        // A long software-GL frame may consume the first wait. Pump again
        // after the hold threshold, then allow the reveal to settle.
        QTest::qWait(140);QTest::qWait(135);
    };
    const QDir out(directory);
    try {
        require(QDir().mkpath(directory),"output directory available");
        const bool large=window.devicePixelRatioF()>1.5;
        window.resize(QSize(large?1100:1440,large?720:900).boundedTo(window.screen()->availableGeometry().size()-QSize(24,80)));
        window.activateWindow();window.raise();require(QTest::qWaitForWindowActive(&window,1500),"native window active for keyboard input");QTest::qWait(300);
        if(qEnvironmentVariableIsSet("KRIV_PREFERENCES_QA"))return runPreferencesSmoke(window,directory);
        if(qEnvironmentVariableIsSet("KRIV_PUBLIC_QUALITY_FRAME"))return runPublicQualityFrame(window,directory);
        if(qEnvironmentVariableIsSet("KRIV_PUBLIC_LIGHT_FIXTURE"))return runDirectLightSmoke(window,directory);
        auto frame=[&](const char *name){QTest::qWait(150);require(window.grab().save(out.filePath(name)),"actual Qt window captured");};
        if(qEnvironmentVariableIsSet("KRIV_PHOTO_PROFILE_QA")){reloadPreset(window,out);return 0;}
        if(qEnvironmentVariableIsSet("KRIV_LIBRARY_QA")){exerciseLibrary(window,out);return 0;}
        if(qEnvironmentVariableIsSet("KRIV_FLY_CAMERA_QA")){exerciseFlyCamera(window,out);return 0;}
        if(qEnvironmentVariableIsSet("KRIV_EDGE_QA")){exerciseEditorEdges(window,out);return 0;}
        if(qEnvironmentVariableIsSet("KRIV_MOTION_QA")){
            exerciseRenderExport();
            // The appearance processes take X11 focus while the editor is
            // blocked in waitForFinished(). Exercise the editor first.
            exerciseMotion(window,out);
            runEditorEdges(out);
            runStudioProcesses(out);
            return 0;
        }
        if(qEnvironmentVariableIsSet("KRIV_PLANNER_FIXTURE_QA")){exercisePlannerFixture(window,out);return 0;}
        if(qEnvironmentVariableIsSet("KRIV_WALL_VIEW_QA")){exerciseWallView(window,out);return 0;}
        if(qEnvironmentVariableIsSet("KRIV_CONTROL_QA")){
            auto *updates=window.findChild<QMenu *>("updates-menu");
            auto *checkUpdates=window.findChild<QAction *>("check-for-updates");
            auto *notify=window.findChild<QAction *>("notify-about-updates");
            require(updates && checkUpdates && checkUpdates->isEnabled() && updates->actions().contains(checkUpdates) &&
                notify && notify->isCheckable() && !notify->isChecked(),"Updates is accessible and startup notifications are opt-in");
            const QKeySequence meta("Meta+T",QKeySequence::PortableText);
            require(shortcutText(meta,KeyPlatform::Linux)=="Super+T" && shortcutText(meta,KeyPlatform::Windows)=="Windows+T"
                    && meta.toString(QKeySequence::PortableText)=="Meta+T","platform names do not alter shortcut storage");
            if(qEnvironmentVariableIsSet("KRIV_CONTROL_RESTART")){
                auto *wheelAction=window.findChild<QAction *>("transform-wheel-action");
                require(wheelAction && wheelAction->shortcuts().contains(meta) &&
                        QSettings().value("preferences/shortcuts/transform-wheel-action-alt").toString()=="Meta+T",
                        "recorded Super/Windows alternative survives a process restart as portable Meta");
                auto &doc=window.document();
                const auto before=doc.data();
                const auto count=doc.undo.index();
                auto *v=window.viewport();
                const auto modifiers=Qt::ControlModifier|Qt::AltModifier;
                auto *search=window.findChild<QLineEdit *>("catalog-search");
                search->setFocus();
                const auto oldMode=window.viewMode();
                QTest::keyClick(search,Qt::Key_5,modifiers);
                require(window.viewMode()==oldMode,"custom view shortcut does not steal text entry");
                search->clear();window.plan()->setFocus();
                QTest::keyClick(&window,Qt::Key_5,modifiers);
                require(wait([&]{return window.viewMode()==ViewMode::Rendered && v->ready();},4500),
                        "saved rendering shortcut changes the view after restart");
                v->setFocus();QTest::qWait(120);
                const auto initial=doc.plannerPlacement();
                QTest::keyClick(v,Qt::Key_6,modifiers);
                require(doc.plannerPlacement()!=initial,"saved placement alternative toggles Planner");
                QTest::keyClick(v,Qt::Key_2,Qt::AltModifier);
                require(doc.plannerPlacement()==initial,"original placement shortcut remains available");
                const auto c=v->rect().center();
                auto drag=[&](Qt::KeyboardModifiers mods){
                    const auto dest=c+QPoint(52,18);
                    QTest::mousePress(v,Qt::MiddleButton,mods,c);
                    QMouseEvent motion(QEvent::MouseMove,dest,v->mapToGlobal(dest),Qt::NoButton,Qt::MiddleButton,mods);
                    QApplication::sendEvent(v,&motion);
                    QTest::mouseRelease(v,Qt::MiddleButton,mods,dest);QTest::qWait(100);
                };
                const auto start=v->cameraPosition(),dir=v->viewDirection();
                drag({});
                require(start!=v->cameraPosition() && (dir-v->viewDirection()).length()<.001,
                        "remapped middle drag pans without orbit after restart");
                drag(Qt::ShiftModifier);
                require((dir-v->viewDirection()).length()>.01,"remapped Shift middle orbits after restart");
                doc.select("demo-2");v->setFocus();QCursor::setPos(v->mapToGlobal(c));
                QSignalSpy opened(wheelAction,&QAction::triggered);
                holdWheel(v);QTest::keyRelease(v,Qt::Key_T);
                require(!v->findChild<QWidget *>("transform-wheel") && opened.isEmpty(),"old wheel key is released");
                QTest::keyClick(v,Qt::Key_7,modifiers);QTest::qWait(180);
                require(opened.isEmpty() && !v->findChild<QWidget *>("transform-wheel"),"short tap never flashes the wheel");
                holdWheel(v,Qt::Key_7,modifiers);
                auto *wheel=v->findChild<QWidget *>("transform-wheel");
                require(wheel && wheel->isVisible(),"saved transform shortcut opens the wheel");
                for(int i=0;i<12;++i){
                    // Exercise both repeat streams: press only, and synthetic
                    // release/press pairs with no physical release.
                    if(i%2==0)QTest::simulateEvent(window.windowHandle(),false,Qt::Key_7,modifiers,"7",true,1);
                    QTest::simulateEvent(window.windowHandle(),true,Qt::Key_7,modifiers,"7",true,1);
                }
                require(opened.size()==1 && QApplication::focusWidget()==wheel,"autorepeat keeps one wheel and its focus");
                QTest::keyClick(wheel,Qt::Key_Escape);QTest::keyRelease(v,Qt::Key_7,modifiers);QTest::qWait(100);
                require(QApplication::focusWidget()==v,"Escape returns wheel input to the active 3D canvas");
                QTest::keyClick(QApplication::focusWidget(),Qt::Key_6,modifiers);
                require(doc.plannerPlacement()!=initial,"placement toggle works immediately after Escape");
                QTest::keyClick(v,Qt::Key_6,modifiers);
                require(doc.plannerPlacement()==initial,"second toggle returns to Free");
                holdWheel(v,Qt::Key_7,modifiers);
                wheel=v->findChild<QWidget *>("transform-wheel");
                require(wheel && wheel->isVisible(),"reopen wheel after mode swap");
                QTest::keyClick(wheel,Qt::Key_J);QTest::keyRelease(v,Qt::Key_7,modifiers);QTest::qWait(100);
                require(v->holdingItem() && moveAxisForKey(Qt::Key_J)==0 && moveAxisForKey(Qt::Key_X)<0,
                        "remapped key selects the X move constraint from the wheel");
                QTest::keyClick(v,Qt::Key_Escape);QTest::qWait(100);
                QTest::keyClick(v,Qt::Key_4,modifiers);
                require(window.findChild<QAction *>("paint-wall-side")->isChecked(),"assigned paint shortcut enters painting");
                holdWheel(v,Qt::Key_Q);QTest::keyRelease(v,Qt::Key_Q);
                auto *oldPalette=v->findChild<QWidget *>("wall-palette");
                require(!oldPalette || !oldPalette->isVisible(),"old paint key is released");
                holdWheel(v,Qt::Key_8,modifiers);
                auto *palette=v->findChild<QWidget *>("wall-palette");
                require(palette && palette->isVisible(),"saved palette shortcut opens paint controls");
                QTest::keyRelease(palette,Qt::Key_8,modifiers);
                require(!palette->isVisible(),"releasing the paint shortcut returns to the canvas");
                require(before==doc.data() && count==doc.undo.index(),"shortcut rehearsal does not edit the scene");
                return 0;
            }
            bool recorded=false,conflict=false,reset=false,applied=false;
            QTimer::singleShot(220,&window,[&]{
                auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if(!dialog)return;
                auto *edit=dialog->findChild<QKeySequenceEdit *>("alternate-tool-turn-object");
                auto *search=dialog->findChild<QLineEdit *>("preferences-search");
                auto *box=dialog->findChild<QDialogButtonBox *>();
                auto *restore=dialog->findChild<QPushButton *>("reset-tool-turn-object");
                if(edit && search && box && restore && edit->isVisible()){
                    auto field=[dialog](const char *name){return dialog->findChild<QKeySequenceEdit *>(name);};
                    auto *scheme=dialog->findChild<QComboBox *>("controls-camera");
                    auto *axis=field("preference-controls/axisX");
                    if(!scheme || !axis || !field("shortcut-transform-wheel-action") ||
                       !field("shortcut-open-wall-palette") || !field("alternate-placement-policy") ||
                       !field("alternate-view-rendered") || !field("shortcut-paint-wall-side")){
                        dialog->reject();return;
                    }
                    auto *filter=dialog->findChild<QComboBox *>("keymap-filter");
                    auto *guide=dialog->findChild<QToolButton *>("gesture-guide");
                    if(!filter || !guide || filter->count()!=4){dialog->reject();return;}
                    dialog->grab().save(out.filePath("controls-overview.png"));
                    guide->click();
                    if(!guide->isChecked()){dialog->reject();return;}
                    guide->click();
                    filter->setCurrentIndex(2);
                    if(field("shortcut-transform-wheel-action")->isVisible()){dialog->reject();return;}
                    auto *empty=field("shortcut-open-wall-canvas");
                    auto *entry=empty?empty->findChild<QLineEdit *>():nullptr;
                    if(!entry || !empty->isVisible() || !empty->keySequence().isEmpty()){dialog->reject();return;}
                    QTest::mouseClick(entry,Qt::LeftButton);
                    QTest::qWait(80);dialog->grab().save(out.filePath("controls-add.png"));
                    QTest::keyClick(empty,Qt::Key_Escape);
                    if(!empty->hasFocus() || empty->property("recording").toBool() ||
                       !empty->keySequence().isEmpty() || !entry->text().isEmpty()){dialog->reject();return;}
                    QTest::mouseClick(entry,Qt::LeftButton);
                    QTest::keyClick(empty,Qt::Key_S,Qt::ControlModifier);
                    QTest::keyClick(empty,Qt::Key_Return);
                    const auto *invalid=empty->parentWidget()->parentWidget()->findChild<QLabel *>("key-conflict");
                    if(!empty->isVisible() || !invalid || !invalid->isVisible() ||
                       box->button(QDialogButtonBox::Apply)->isEnabled()){dialog->reject();return;}
                    QTest::qWait(80);dialog->grab().save(out.filePath("controls-unassigned-conflict.png"));
                    QTest::keyClick(empty,Qt::Key_Backspace);
                    if(!empty->keySequence().isEmpty() || invalid->isVisible() ||
                       !box->button(QDialogButtonBox::Apply)->isEnabled()){dialog->reject();return;}
                    filter->setCurrentIndex(0);
                    scheme->setCurrentIndex(scheme->findData("middle"));
                    scheme->setFocus();
                    QTest::keyClick(scheme,Qt::Key_Down);
                    if(scheme->currentData()!="pan-first"){dialog->reject();return;}
                    axis->setKeySequence(QKeySequence("Y"));
                    if(box->button(QDialogButtonBox::Ok)->isEnabled()){dialog->reject();return;}
                    axis->clear();axis->setFocus();QTest::keyClick(axis,Qt::Key_J);search->setFocus();
                    if(axis->keySequence()!=QKeySequence("J")){dialog->reject();return;}
                    auto *wheel=field("shortcut-transform-wheel-action");
                    auto *alt=field("alternate-transform-wheel-action");
                    auto *line=wheel->findChild<QLineEdit *>();
                    if(!line || !alt || !alt->findChild<QLineEdit *>()){dialog->reject();return;}
                    const auto original=wheel->keySequence();
                    QTest::mouseClick(line,Qt::LeftButton);
                    if(!wheel->property("recording").toBool() || wheel->keySequence()!=original){dialog->reject();return;}
                    QTest::qWait(80);dialog->grab().save(out.filePath("controls-recording.png"));
                    QTest::keyClick(wheel,Qt::Key_H,Qt::ControlModifier);
                    QTest::keyClick(wheel,Qt::Key_Escape);
                    if(wheel->property("recording").toBool() || wheel->keySequence()!=original ||
                       !dialog->isVisible()){dialog->reject();return;}
                    QTest::keyClick(wheel,Qt::Key_Return);
                    if(!wheel->property("recording").toBool()){dialog->reject();return;}
                    QTest::keyClick(wheel,Qt::Key_7,Qt::ControlModifier|Qt::AltModifier);
                    QTest::keyClick(wheel,Qt::Key_Tab);
                    if(!alt->hasFocus()){dialog->reject();return;}
                    QTest::keyClick(alt,Qt::Key_Backtab,Qt::ShiftModifier);
                    if(!wheel->hasFocus()){dialog->reject();return;}
                    auto *altLine=alt->findChild<QLineEdit *>();
                    QTest::mouseClick(altLine,Qt::LeftButton);
                    QTest::keyClick(alt,Qt::Key_T,Qt::MetaModifier);
                    search->setFocus();
                    recorded=wheel->keySequence()==QKeySequence("Ctrl+Alt+7") && alt->keySequence()==meta &&
                             !alt->property("recording").toBool() && altLine->text()==shortcutText(meta);
                    field("shortcut-open-wall-palette")->setKeySequence(QKeySequence("Ctrl+Alt+8"));
                    field("alternate-placement-policy")->setKeySequence(QKeySequence("Ctrl+Alt+6"));
                    field("alternate-view-rendered")->setKeySequence(QKeySequence("Ctrl+Alt+5"));
                    field("shortcut-paint-wall-side")->setKeySequence(QKeySequence("Ctrl+Alt+4"));
                    filter->setCurrentIndex(3);
                    if(!field("shortcut-transform-wheel-action")->isVisible() || edit->isVisible()){
                        dialog->reject();return;
                    }
                    QTest::qWait(60);dialog->grab().save(out.filePath("controls-modified.png"));
                    filter->setCurrentIndex(0);
                    search->setText("Rotate object");
                    QTest::mouseClick(edit,Qt::LeftButton);
                    QTest::keyClick(edit,Qt::Key_S,Qt::ControlModifier);
                    QTest::keyClick(edit,Qt::Key_Return);
                    const auto *note=edit->parentWidget()->parentWidget()->findChild<QLabel *>("key-conflict",Qt::FindDirectChildrenOnly);
                    conflict=note && note->isVisible() && !note->text().isEmpty() &&
                             !box->button(QDialogButtonBox::Ok)->isEnabled() && !box->button(QDialogButtonBox::Apply)->isEnabled();
                    QTest::qWait(90);dialog->grab().save(out.filePath("controls-conflict.png"));
                    restore->click();reset=edit->keySequence().isEmpty();
                    edit->setKeySequence(QKeySequence("Ctrl+Alt+9"));
                    search->clear();search->setFocus();
                    if(auto *area=dialog->findChild<QScrollArea *>("preferences-content"))area->verticalScrollBar()->setValue(0);
                    QTest::qWait(120);dialog->grab().save(out.filePath("controls.png"));
                    if(box->button(QDialogButtonBox::Ok)->isEnabled()){
                        box->button(QDialogButtonBox::Ok)->click();applied=true;return;
                    }
                    qWarning()<<dialog->findChild<QLabel *>("preferences-status")->text();
                }
                dialog->reject();
            });
            window.findChild<QAction *>("controls-dialog")->trigger();
            require(recorded,"inline shortcut capture, Escape rollback, keyboard entry, Tab and platform display");
            require(conflict && reset && applied,"Controls flags the conflict beside the binding and permits a reset");
            auto *turn=window.findChild<QAction *>("tool-turn-object");
            require(turn->shortcuts().contains(QKeySequence("R")) && turn->shortcuts().contains(QKeySequence("Ctrl+Alt+9")),"both key sequences available");
            window.activateWindow();window.raise();QTest::qWait(100);
            QTest::keyClick(&window,Qt::Key_9,Qt::ControlModifier|Qt::AltModifier);
            require(turn->isChecked(),"alternative shortcut activates rotation tool");
            QProcess restart;
            auto env=QProcessEnvironment::systemEnvironment();
            env.insert("KRIV_CONTROL_RESTART","1");
            restart.setProcessEnvironment(env);
            restart.setProcessChannelMode(QProcess::ForwardedChannels);
            restart.start(QCoreApplication::applicationFilePath(),QStringList{"--verify-workspace",out.absoluteFilePath("restart")});
            require(restart.waitForFinished(24000) && restart.exitStatus()==QProcess::NormalExit && restart.exitCode()==0,
                    "custom controls applied by a fresh process in the same profile");
            return 0;
        }
        if(qEnvironmentVariableIsSet("KRIV_DECOR_QA")){exerciseDecor(window,out);return 0;}
        if(qEnvironmentVariableIsSet("KRIV_WINDOW_LIGHT_QA")){
            auto &d=window.document();auto *v=window.viewport();
            const auto original=d.data();
            auto *tabs=window.findChild<QTabWidget *>("properties-tabs");tabs->setCurrentIndex(2);
            auto *look=window.findChild<QComboBox *>("scene-look");
            auto *ev=window.findChild<QDoubleSpinBox *>("look-exposure");
            require(look && look->isVisible() && ev,"lighting look is accessible in Properties");
            window.setViewMode(ViewMode::Rendered);frame("neutral.png");
            const auto neutral=v->grabFramebuffer();
            auto *preset=window.findChild<QComboBox *>("light-preset");
            auto *shading=window.findChild<QToolButton *>("viewport-shading-settings");
            require(preset && preset->isVisible() && shading && shading->isVisible() && shading->menu() &&
                    !neutral.isNull(),"visible lighting controls and a live 3D view");
            const auto eye=v->cameraPosition();
            const auto edits=d.undo.index();
            window.setViewMode(ViewMode::Solid);
            QTest::keyClick(preset,Qt::Key_End);frame("evening.png");
            const auto evening=v->grabFramebuffer();
            require(d.room()["lighting"]==2 && d.undo.index()==edits+1 && window.viewMode()==ViewMode::Rendered &&
                    evening.size()==neutral.size() && evening!=neutral && v->cameraPosition()==eye,
                    "choosing Evening in Properties shows the actual room lighting without moving the camera");
            auto *compare=window.findChild<QAction *>("swap-rendered");
            window.activateWindow();v->setFocus();
            require(compare && wait([&]{return QApplication::activeWindow()==&window &&
                                              QApplication::focusWidget()==v;},1500),
                    "the 3D view owns keyboard focus before comparing");
            QSignalSpy comparisons(compare,&QAction::triggered);
            QTest::keyClick(v,Qt::Key_3,Qt::AltModifier);
            require(comparisons.size()==1 && window.viewMode()==ViewMode::Solid && d.undo.index()==edits+1,
                    "Alt+3 returns to the previous working view once without editing the scene");
            d.undo.undo();
            require(d.data()==original && window.viewMode()==ViewMode::Solid,"Undo restores the project without switching shading");
            window.setViewMode(ViewMode::MaterialPreview);
            bool picked=false;
            QTimer pick;pick.setSingleShot(true);
            QObject::connect(&pick,&QTimer::timeout,shading,[&]{
                auto *menu=shading->menu();
                auto *choice=menu->findChild<QComboBox *>("shading-lighting");
                if(menu->isVisible() && choice && choice->isVisible()){
                    choice->setFocus();QTest::keyClick(choice,Qt::Key_End);picked=choice->currentIndex()==2;
                }
                menu->close();
            });
            pick.start(80);
            QTest::mouseClick(shading,Qt::LeftButton);QTest::qWait(140);
            window.activateWindow();
            require(QTest::qWaitForWindowActive(&window,1500),"keyboard focus returns after closing the shading menu");
            require(picked && window.viewMode()==ViewMode::Rendered && d.undo.index()==edits+1 &&
                    v->grabFramebuffer()==evening,"the shading menu shows the same live Evening from Material");
            d.undo.undo();
            window.setViewMode(ViewMode::Plan);
            QTest::keyClick(preset,Qt::Key_End);
            require(d.room()["lighting"]==2 && window.viewMode()==ViewMode::Plan,"editing the preset leaves Draft in 2D");
            d.undo.undo();
            window.setViewMode(ViewMode::Rendered);
            QTest::keyClick(look,Qt::Key_Down);QTest::qWait(180);
            require(d.room().contains("windowLook") && v->grabFramebuffer()!=neutral && ev->isVisible(),"window lighting changes the room view");
            frame("soft.png");
            window.setViewMode(ViewMode::MaterialPreview);
            ev->setFocus();QTest::keyClick(ev,Qt::Key_Up);
            require(window.viewMode()==ViewMode::Rendered && ev->hasFocus(),"adjusting EV previews the light and keeps keyboard focus");
            ev->setValue(.7);window.findChild<QPushButton *>("look-copy")->click();
            window.findChild<QPushButton *>("look-reset")->click();
            require(ev->value()==.35,"reset restores the default exposure");
            window.findChild<QPushButton *>("look-recall")->click();
            require(ev->value()==.7 && d.objects()==original["objects"].toArray() &&
                    d.room().value("lightGraph")==original["room"].toObject().value("lightGraph"),"saved copy restores exposure, light graph and materials remain editable");
            QTest::keyClick(look,Qt::Key_Up);QTest::qWait(120);
            require(!v->interiorLighting() && v->grabFramebuffer()==neutral,"returning to Neutral restores the original pixels");
            const auto copy=d.data();
            window.setViewMode(ViewMode::MaterialPreview);
            require(window.savePath(out.filePath("lighting.kriv")) && window.openPath(out.filePath("lighting.kriv")) &&
                    d.data()==copy && window.viewMode()==ViewMode::MaterialPreview,
                    "lighting copy survives reopening without overriding the chosen shading");
            window.setViewMode(ViewMode::Rendered);
            window.findChild<QAction *>("placement-policy")->setChecked(true);
            auto *library=window.findChild<QListWidget *>("catalog-list");
            require(library && library->isVisible(),"Planner keeps the library available");
            QTest::mouseClick(library->viewport(),Qt::LeftButton,{},library->visualItemRect(library->item(2)).center());
            d.select("demo-2");tabs->setCurrentIndex(1);QTest::qWait(180);
            auto *light=window.findChild<QToolButton *>("direct-window-light");
            auto *rotate=window.findChild<QToolButton *>("direct-tool-turn-object");
            auto *move=window.findChild<QToolButton *>("direct-tool-move-object");
            require(light && move && rotate && rotate->isVisible() && light->isVisible(),"selected item has inline tools");
            auto *exact=window.findChild<QToolButton *>("direct-exact-transform");
            auto *copyButton=window.findChild<QToolButton *>("direct-duplicate-furniture");
            auto *strip=move->parentWidget();
            require(exact && copyButton && strip!=light->parentWidget() &&
                    light->parentWidget()->objectName()=="viewport-shading" &&
                    exact->toolButtonStyle()==Qt::ToolButtonTextBesideIcon,
                    "precision remains labelled and global lighting stays with the viewport");
            auto *inset=v->findChild<QFrame *>("view-tray");
            auto *options=v->findChild<QToolButton *>("viewport-options");
            require(inset && options && options->isVisible() && options->parentWidget()==inset &&
                    inset->geometry().right()==v->rect().right() && inset->y()==0 &&
                    inset->mask().contains(inset->rect().center()) &&
                    !inset->mask().contains(QPoint(0,inset->height()-1)),
                    "Options continues the header into the viewport with a cut-away shoulder");
            for(auto *b:{move,rotate,copyButton})
                require(b->isVisible() && b->toolButtonStyle()==Qt::ToolButtonIconOnly &&
                        !b->icon().isNull() && !b->toolTip().isEmpty() && !b->accessibleName().isEmpty(),
                        "object commands use real labelled, keyboard-discoverable glyphs");
            for(const auto *name:{"quick-tool-move-object","quick-tool-turn-object","shared-transform"}) {
                auto *railControl=window.findChild<QWidget *>(name);
                require(railControl && !railControl->isVisible(),"Planner object shelf replaces duplicate rail controls");
            }
            require(strip->width()<320 && v->rect().contains(strip->geometry()),
                    "Planner shelf remains compact and inside its viewport");
            for(auto *host:{window.centralWidget(),static_cast<QWidget *>(window.libraryDock()),
                            static_cast<QWidget *>(window.propertiesDock())})
                require(host && !host->mask().isEmpty() && !host->mask().contains(QPoint(0,0)) &&
                        host->mask().contains(host->rect().center()) && host->findChild<QWidget *>("editor-edge"),
                        "editor header and children share a clipped outer silhouette");
            auto camera=v->cameraPosition();
            QProcess film;
            const bool capture=qEnvironmentVariableIsSet("KRIV_RECORD_PUBLIC_GESTURE") &&
                qEnvironmentVariableIsSet("GITHUB_ACTIONS") && QApplication::platformName()=="xcb";
            auto point=[&](QWidget *b,int pause){if(capture){QCursor::setPos(b->mapToGlobal(b->rect().center()));QTest::qWait(pause);}};
            if(capture){
                film.setProcessChannelMode(QProcess::ForwardedChannels);
                film.start("ffmpeg",QStringList{"-loglevel","error","-y","-f","x11grab","-framerate","15",
                    "-window_id",QString::number(qulonglong(window.winId())),"-i",QString::fromLocal8Bit(qgetenv("DISPLAY")),
                    "-vf","pad=ceil(iw/2)*2:ceil(ih/2)*2","-an","-c:v","libx264","-preset","ultrafast","-crf","18",
                    "-pix_fmt","yuv420p","-movflags","+faststart",out.absoluteFilePath("living-room.mp4")});
                film.waitForStarted(3000);point(light,900);
            }
            QTest::mouseClick(light,Qt::LeftButton);QTest::qWait(240);
            require(v->interiorLighting() && v->cameraPosition()==camera && d.objects()==original["objects"].toArray(),"inline look leaves camera and all furniture intact");
            frame("arrange.png");
            const auto complete=d.data();
            point(rotate,620);
            QTest::mouseClick(rotate,Qt::LeftButton);QTest::qWait(130);
            require(v->interactionTool()==3,"inline Rotate arms the object ring");
            frame("turn.png");point(move,760);
            QTest::mouseClick(move,Qt::LeftButton);QTest::qWait(100);
            QCursor::setPos(v->mapToGlobal(v->rect().center()+QPoint(72,28)));v->setFocus();
            holdWheel(v);
            auto *wheel=v->findChild<QWidget *>("transform-wheel");
            require(wheel && wheel->isVisible(),"radial commands share the selected object");
            QTest::keyClick(wheel,Qt::Key_Right);frame("tools.png");
            if(capture) {
                QProcess hover;
                const auto centre=wheel->mapToGlobal(wheel->rect().center());
                auto origin=centre-QPoint(304,240);
                origin.setX(qMax(origin.x(),0));origin.setY(qMax(origin.y(),0));
                hover.setProcessChannelMode(QProcess::ForwardedChannels);
                hover.start("ffmpeg",QStringList{"-loglevel","error","-y","-f","x11grab","-framerate","40",
                    "-video_size","608x480","-i",QString("%1+%2,%3").arg(QString::fromLocal8Bit(qgetenv("DISPLAY"))).arg(origin.x()).arg(origin.y()),
                    "-an","-c:v","libx264","-preset","ultrafast","-crf","15","-pix_fmt","yuv420p","-movflags","+faststart",
                    out.absoluteFilePath("wheel-hover.mp4")});
                require(hover.waitForStarted(3000),"start native hover capture");
                QTest::qWait(420);
                const auto idleFrame=wheel->grab().toImage();
                QTest::keyClick(wheel,Qt::Key_Right);
                const auto immediate=wheel->grab().toImage();
                QTest::qWait(170);
                const auto raised=wheel->grab().toImage();
                require(idleFrame!=immediate,"keyboard focus updates without waiting for animation");
                const bool animates=wheel->style()->styleHint(QStyle::SH_Widget_Animation_Duration,nullptr,wheel)>0;
                if(animates)require(raised!=immediate,"native sector expands after focus");
                qInfo()<<"Wheel motion available"<<animates;
                qApp->setProperty("krivReduceMotion",true);
                QTest::keyClick(wheel,Qt::Key_Left);
                const auto still=wheel->grab().toImage();QTest::qWait(155);
                require(still==wheel->grab().toImage(),"reduced motion leaves sector geometry stationary");
                qApp->setProperty("krivReduceMotion",false);
                // Traverse both sides of each boundary. Hold at the
                // bisector long enough to see the short radial travel.
                for(int step=0;step<=72;++step) {
                    const int degrees=90-5*step;
                    QCursor::setPos(centre+QLineF::fromPolar(96.,degrees).p2().toPoint());
                    QTest::qWait(step%12?19:278);
                }
                for(int angle:{30,150,270,30,90}) {
                    QCursor::setPos(centre+QLineF::fromPolar(96.,angle).p2().toPoint());
                    QTest::qWait(22);
                }
                QTest::qWait(300);
                QTest::keyClick(wheel,Qt::Key_Right);QTest::qWait(300);
                QTest::keyClick(wheel,Qt::Key_Left);QTest::qWait(400);
                hover.write("q\n");hover.waitForFinished(6000);
                require(hover.exitStatus()==QProcess::NormalExit && hover.exitCode()==0 &&
                        QFileInfo(out.filePath("wheel-hover.mp4")).size()>3000 &&
                        wheel->hasFocus() && d.data()==complete,"rapid hovering and keyboard leave focus and scene intact");
                QTest::qWait(280);
            }
            require(wheel->height()>wheel->width(),"furniture wheel has two contextual targets");
            QTest::mouseClick(wheel,Qt::LeftButton,{},QPoint(wheel->width()/2,17));
            QTest::keyRelease(v,Qt::Key_T);
            QTest::qWait(110);
            require(v->placementPreview()["angle"].toDouble()==65. && d.data()==complete,"90 degree preview is reversible");
            frame("quarter.png");if(capture)QTest::qWait(480);
            QTest::keyClick(v,Qt::Key_Escape);QTest::qWait(80);
            auto reopen=[&]{
                v->setFocus();holdWheel(v);
                auto *radial=v->findChild<QWidget *>("transform-wheel");
                require(radial && radial->isVisible(),"T reopens the current wheel");
                return radial;
            };
            auto *onTop=reopen();
            QTest::mouseClick(onTop,Qt::LeftButton,{},QPoint(onTop->width()/2,onTop->height()-17));
            QTest::keyRelease(v,Qt::Key_T);
            const auto freeSpot=v->project({.98f,0,1.25f}).toPoint();
            QTest::mouseMove(v,freeSpot,70);QTest::qWait(150);
            require(!v->placementPreview().isEmpty() && v->placementPreview()["x"].toDouble()>.5 &&
                v->placementPreview()["y"].toDouble()==0 && d.data()==complete,"surface preview follows a visible floor");
            QTest::keyClick(v,Qt::Key_Escape);QTest::qWait(100);
            require(d.data()==complete && v->cameraPosition()==camera,"choosing tools and Escape do not disturb the room");
            if(capture){
                const auto p=v->project({-.15f,.43f,-.75f}).toPoint();
                const auto q=v->project({.94f,.43f,.48f}).toPoint();
                QCursor::setPos(v->mapToGlobal(p));QTest::qWait(390);
                QTest::mousePress(v,Qt::LeftButton,{},p);
                QVector<qint64> response;
                for(int i=1;i<=18;++i){
                    auto at=p+(q-p)*i/18;QCursor::setPos(v->mapToGlobal(at));
                    QMouseEvent drag(QEvent::MouseMove,at,v->mapToGlobal(at),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
                    QElapsedTimer latency;latency.start();
                    QApplication::sendEvent(v,&drag);
                    const auto readback=v->grabFramebuffer();
                    response.append(latency.nsecsElapsed()/1000);
                    require(!readback.isNull(),"read back actual moving frame");
                    QTest::qWait(45);
                }
                std::sort(response.begin(),response.end());
                qInfo()<<"Planner gesture to synchronous GL readback us, 18 frames, p50/max"<<response[9]<<response.last()<<v->size();
                QWheelEvent wheelTurn(q,v->mapToGlobal(q),{},QPoint(0,-120),Qt::LeftButton,Qt::NoModifier,Qt::ScrollUpdate,false);
                QApplication::sendEvent(v,&wheelTurn);frame("canvas.png");QTest::qWait(500);
                QTest::mouseRelease(v,Qt::LeftButton,{},q);QTest::qWait(730);frame("settled.png");
                require(d.selection()=="demo-2" && d.selectedObject()["x"].toDouble()>.35 && d.selectedObject()["y"].toDouble()==0 &&
                        d.selectedObject()["angle"].toDouble()!=-25 && v->cameraPosition()==camera,"real move and turn among 22 furnishings");
                d.undo.undo();QTest::qWait(570);require(d.data()==complete,"Undo restores the furnished scene");
                if(film.state()==QProcess::Running){film.write("q\n");film.waitForFinished(5000);}
                qInfo()<<"Living room recording exit"<<film.exitCode();
            }
            for(int axis=0;axis<3;++axis) {
                auto *radial=reopen();
                const double heading=axis==0?30.:axis==1?150.:270.;
                QTest::mouseClick(radial,Qt::LeftButton,{},radial->rect().center()+QLineF::fromPolar(95.,heading).p2().toPoint());
                QTest::qWait(80);
                require(v->holdingItem() && v->moveAxis()==axis,"triangle sector locks the matching world axis");
                QTest::keyClick(v,Qt::Key_Escape);QTest::qWait(70);
                require(d.data()==complete,"axis cancel leaves all 22 objects unchanged");
            }
            QTest::mouseClick(light,Qt::LeftButton);QTest::qWait(140);
            require(!v->interiorLighting(),"repeat inline action returns to neutral");
            frame("compare.png");
            window.findChild<QAction *>("placement-policy")->setChecked(false);
            require(!rotate->isVisible() && d.objects()==original["objects"].toArray(),"Free dismisses the strip without moving furniture");
            return 0;
        }
        auto click=[&](const char *id){auto *a=window.findChild<QAction *>(id);require(a,"existing action found");for(auto *b:window.findChildren<QToolButton *>())if(b->defaultAction()==a&&b->isVisible()){for(auto *p=b->parentWidget();p;p=p->parentWidget())if(auto *scroll=qobject_cast<QScrollArea *>(p))scroll->ensureWidgetVisible(b);QTest::qWait(60);require(b->visibleRegion().contains(b->rect().center()),"tool remains reachable by scrolling");QTest::mouseClick(b,Qt::LeftButton);QTest::qWait(100);return;}throw std::runtime_error("Action has no reachable visible tool button");};
        auto *tabs=window.findChild<QTabBar *>("workspace-tabs");require(tabs,"workspace tabs are native Qt controls");
        require(tabs->fontMetrics().height()==window.menuBar()->fontMetrics().height(),
                "workspace tabs share native menu text metrics");
        auto visibleIcon=[](const QIcon &icon) {
            const auto image=icon.pixmap(QSize(20,20),2.0).toImage();
            int ink=0;
            for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x)
                ink+=qAlpha(image.pixel(x,y))>100;
            return ink>12;
        };
        for(const auto *id:{"file-open","file-save","final-render","tool-select","tool-room",
                            "exact-transform","view-wireframe","view-solid","view-material","view-rendered",
                            "open-material-graph","open-geometry-graph","open-light-graph","paint-wall-side"}) {
            auto *a=window.findChild<QAction *>(id);
            require(a && visibleIcon(a->icon()),id);
        }
        auto *roomContext=window.findChild<QTabWidget *>("properties-tabs");
        require(roomContext && roomContext->currentIndex()==0,"a furnished plan starts with room dimensions in Properties");
        const bool systemDark=qEnvironmentVariableIsSet("KRIV_VERIFY_SYSTEM_DARK");
        if(systemDark) {
            const auto &prefs=UiPreferences::instance();
            require(!QSettings().contains("interface/theme") && prefs.theme()=="system" &&
                    prefs.effectiveTheme()=="graphite" && window.palette().color(QPalette::Window)==QColor("#2c2c2c"),
                    "clean System profile follows the dark appearance portal");
        }
        auto *roomQuick=window.findChild<QToolButton *>("quick-tool-room");
        require(roomQuick && roomQuick->isVisible() && roomQuick->isEnabled(),"Plan offers Draw room next to the drawing");
        frame("01-planning.png");
        {
            auto *door=window.findChild<QToolButton *>("quick-insert-door");
            auto *opening=window.findChild<QAction *>("insert-window");
            auto *measure=window.findChild<QToolButton *>("quick-assign-measurement");
            auto *partition=window.findChild<QToolButton *>("quick-tool-partition");
            require(door && opening && door->menu() && door->menu()->actions().contains(opening) &&
                    door->defaultAction()==window.findChild<QAction *>("insert-door") &&
                    measure && partition && !partition->menu() && partition->parentWidget()==roomQuick->parentWidget() &&
                    roomQuick->parentWidget()!=measure->parentWidget() &&
                    partition->y()==roomQuick->y()+roomQuick->height(),
                    "Plan groups adjoining walls and exposes real opening alternatives");
            QSignalSpy primary(door->defaultAction(),&QAction::triggered),alternative(opening,&QAction::triggered);
            const auto before=window.document().data();
            QTest::mouseClick(door,Qt::LeftButton,{},door->rect().bottomRight()-QPoint(2,2));
            require(wait([&]{return door->menu()->isVisible();},500) && primary.isEmpty(),"corner opens variants without arming a door");
            QTest::keyClick(door->menu(),Qt::Key_Escape);
            door->setFocus();QTest::keyClick(door,Qt::Key_Down,Qt::AltModifier);
            require(wait([&]{return door->menu()->isVisible();},500),"variants reachable from the keyboard");
            QTest::keyClick(door->menu(),Qt::Key_Down);QTest::keyClick(door->menu(),Qt::Key_Return);
            require(wait([&]{return alternative.size()==1;},600) && primary.isEmpty(),"window alternative invokes only its shared command");
            QTest::keyClick(window.plan(),Qt::Key_Escape);
            QTest::mouseClick(door,Qt::LeftButton);
            QTest::keyClick(window.plan(),Qt::Key_Escape);
            require(primary.size()==1 && alternative.size()==1 && window.document().data()==before,
                    "centre retains the primary action; cancelling either tool preserves the room");
        }
        auto *search=window.findChild<QLineEdit *>("catalog-search");require(search,"library search remains available");
        const auto original=window.document().data();search->setFocus();QTest::keyClicks(search,"dvpq12345");
        require(search->text()=="dvpq12345"&&window.viewMode()==ViewMode::Plan&&window.document().data()==original,"plain typing does not fire canvas shortcuts");search->clear();QTest::qWait(100);
        for(const auto &entry:kriv::catalog()) {
            const auto portrait=Viewport::builtinPortrait(QString::fromLatin1(entry.kind));
            int pixels=0;
            for(int y=0;y<portrait.height();++y)
                for(int x=0;x<portrait.width();++x)
                    pixels+=portrait.pixelColor(x,y).alpha()>0;
            require(pixels>100 && pixels<portrait.width()*portrait.height(),
                    "built-in furniture including generated geometry has a model thumbnail");
        }
        auto *catalog=window.findChild<QListWidget *>("catalog-list");
        auto *details=window.findChild<QLabel *>("catalog-details");
        require(catalog&&details&&catalog->count()>0,"catalogue preview controls available");
        const auto catalogDimensions=[](QListWidgetItem *row){return row->data(Qt::AccessibleDescriptionRole).toString();};
        for(int i=0;i<::kriv::catalog().size();++i)
            require(catalogDimensions(catalog->item(i)).count(QChar(0xd7))==2,"built-in rows expose width, depth and height before selection");
        const auto catalogueUndo=window.document().undo.index();
        QTest::mouseClick(catalog->viewport(),Qt::LeftButton,{},catalog->visualItemRect(catalog->item(0)).center());QTest::qWait(80);
        auto *model=window.findChild<Viewport *>("catalog-model-preview");
        auto *supplied=window.findChild<QLabel *>("catalog-supplied-preview");
        auto nonemptyPreview=[&]{
            if(!model || !model->isVisible() || !model->ready() || model->height()<112)return false;
            const auto img=model->grabFramebuffer().convertToFormat(QImage::Format_RGB32);
            if(img.isNull())return false;
            int painted=0;
            const auto bg=img.pixel(1,1);
            for(int y=0;y<img.height();y+=2)for(int x=0;x<img.width();x+=2)painted+=img.pixel(x,y)!=bg;
            return painted>img.width()*img.height()/250;
        };
        require(wait(nonemptyPreview,3000),"built-in selection shows an actual 3D model");
        // A live model makes the Library a second GL surface. Moving it into
        // a new top-level window can replace its context on both transitions.
        {
            auto *dock=window.libraryDock();
            auto *floatButton=dock->findChild<QToolButton *>("editor-float");
            auto *closeButton=dock->findChild<QToolButton *>("editor-close");
            require(floatButton && floatButton->isVisible() && closeButton && !dock->isFloating(),
                    "Library title actions available with a live 3D preview");
            const auto selected=window.document().selection();
            const auto row=catalog->currentItem();
            const int count=catalog->count();
            const auto verifyDock=[&](bool floating){
                return wait([&]{return dock->isVisible() && dock->isFloating()==floating && nonemptyPreview();},3000)
                    && catalog->currentItem()==row && catalog->count()==count && window.document().selection()==selected
                    && window.document().data()==original && window.document().undo.index()==catalogueUndo;
            };
            QTest::mouseClick(floatButton,Qt::LeftButton);
            require(verifyDock(true),"Float Library preserves the room, model and live preview");
            QTest::mouseClick(closeButton,Qt::LeftButton);
            require(!dock->isVisible() && window.isVisible(),"closing the floating Library only hides the dock");
            dock->toggleViewAction()->trigger();
            require(verifyDock(true),"reopened floating Library keeps its selected 3D model");
            QTest::mouseClick(floatButton,Qt::LeftButton);
            require(verifyDock(false),"docking the Library recreates the preview without editing the scene");
            window.activateWindow();
            QTest::qWait(100);
        }
        auto sofaPreview=model->grabFramebuffer();
        auto *tiles=window.findChild<QToolButton *>("catalog-tiles");
        require(tiles && tiles->isVisible(),"library offers thumbnails alongside the compact list");
        auto *current=catalog->currentItem();
        QTest::mouseClick(tiles,Qt::LeftButton);QTest::qWait(90);
        require(catalog->viewMode()==QListView::IconMode && current && catalog->currentItem()==current &&
                catalog->itemAt(catalog->visualItemRect(current).center())==current && nonemptyPreview(),
                "thumbnail mode keeps the selected model and its actual preview");
        const auto second=catalog->visualItemRect(catalog->item(1));
        require(catalog->viewport()->rect().contains(second.center()),"next thumbnail fits the library");
        QTest::mouseClick(catalog->viewport(),Qt::LeftButton,{},second.center());
        require(catalog->currentRow()==1,"thumbnail hit selects the second model");
        QTest::mouseClick(tiles,Qt::LeftButton);QTest::qWait(100);
        require(catalog->viewMode()==QListView::ListMode && catalog->currentRow()==1 &&
                catalog->dragEnabled() && !catalog->isWrapping(),"return to the compact drag list keeps selection");
        QTest::mouseClick(catalog->viewport(),Qt::LeftButton,{},catalog->visualItemRect(current).center());
        QTest::qWait(120);
        const auto art=catalog->item(0)->icon().pixmap(26,23).toImage();
        bool colour=false;
        for(int j=0;j<art.height();++j)for(int i=0;i<art.width();++i) {
            const auto c=art.pixelColor(i,j);
            colour|=c.alpha()>180 && c.red()>c.blue()+45;
        }
        require(colour && catalog->iconSize().height()<=23,"compact authored sofa icon keeps its terracotta fill");
        require(details->text().section('(',0,0).count(QChar(0x00d7))==2&&details->text().contains(QLocale().toString(::kriv::catalog().first().height,'f',2)),"builtin preview shows width, depth and height before placement");
        require(window.document().data()==original&&window.document().undo.index()==catalogueUndo,"preview does not change scene or Undo");
        qInfo()<<"catalogue geometry"<<catalog->size()<<"viewport"<<catalog->viewport()->size()<<"row"<<catalog->sizeHintForRow(0)<<"minimum"<<catalog->minimumSize()<<"hint"<<catalog->minimumSizeHint()<<"parent"<<catalog->parentWidget()->size();
        require(catalog->viewport()->height()>=catalog->sizeHintForRow(0)*4,"catalogue has at least four visible item rows");
        if(catalog->count()>16) {
            auto *external=catalog->item(catalog->count()-1);catalog->scrollToItem(external);QTest::qWait(80);
            QTest::mouseClick(catalog->viewport(),Qt::LeftButton,{},catalog->visualItemRect(external).center());QTest::qWait(350);
            require(details->text().section('(',0,0).count(QChar(0x00d7))==2,"external public GLB keeps all three measured dimensions");
            require(catalogDimensions(external).count(QChar(0xd7))==2,"imported list row exposes its measured size");
            require(window.document().data()==original&&window.document().undo.index()==catalogueUndo,"external preview leaves scene and Undo unchanged");
            catalog->scrollToItem(catalog->item(0));QTest::qWait(60);QTest::mouseClick(catalog->viewport(),Qt::LeftButton,{},catalog->visualItemRect(catalog->item(0)).center());
        }
        auto *plan=window.plan();const auto before=insideEdge(window.document().room(),0).length();
        require(!plan->dimensionRect(0).isNull(),"room dimension is visible in the plan");
        QTest::mouseClick(plan,Qt::LeftButton,{},plan->dimensionRect(0).center().toPoint());
        require(plan->editor()&&plan->editor()->isVisible(),"ordinary dimension click opens exact input");
        auto *input=plan->editor()->findChild<QLineEdit *>();require(input,"dimension has native text input");
        QTest::keyClick(input,Qt::Key_A,Qt::ControlModifier);QTest::keyClicks(input,QString::number(qRound(before*1000)+100));QTest::keyClick(input,Qt::Key_Return);QTest::qWait(150);
        require(std::abs(insideEdge(window.document().room(),0).length()-before-.1)<.002,"typed drawing edit updates the same room");
        const auto object=window.document().objects().first().toObject();
        QTest::mouseClick(plan,Qt::LeftButton,{},plan->fromWorld({object.value("x").toDouble(),object.value("z").toDouble()}).toPoint());
        require(!window.document().selection().isEmpty(),"ordinary plan hit selects a furnished object");
        QTest::mouseClick(tabs,Qt::LeftButton,{},tabs->tabRect(1).center());
        require(wait([&]{return window.viewport()->ready();},5000)&&window.viewMode()==ViewMode::Solid,"modeling opens the same live OpenGL scene");
        const auto selection=window.document().selection();
        auto &doc=window.document();
        const auto start=doc.data();
        const auto index=doc.undo.index();
        auto *mode=window.findChild<QComboBox *>("placement-mode");
        require(mode && mode->isVisible() && !doc.plannerPlacement(),"Free is visible on the 3D header");
        if(large)require(mode->currentText()==QString::fromUtf8("Свободно"),"translated policy is visible at 200 percent");
        if(!large) {
            auto *free=mode->findChild<QToolButton *>("choose-free");
            auto *planner=mode->findChild<QToolButton *>("choose-planner");
            require(planner && free && planner->isVisible() && free->isChecked(),"wide header exposes both policies");
            const auto libraryChoice=catalog->currentItem();
            auto keeps=[&](QListView::ViewMode density){
                return tiles->isChecked()==(density==QListView::IconMode) && catalog->viewMode()==density &&
                       catalog->currentItem()==libraryChoice;
            };
            QTest::mouseClick(planner,Qt::LeftButton);
            require(planner->isChecked() && doc.plannerPlacement(),"one click enables surface placement");
            require(keeps(QListView::ListMode),"Planner preserves the compact list and selection");
            QTest::mouseClick(tiles,Qt::LeftButton);
            QTest::mouseClick(free,Qt::LeftButton);
            require(keeps(QListView::IconMode) && QSettings().value("catalog/tiles").toBool(),
                    "Free keeps the grid chosen in Planner");
            QTest::mouseClick(planner,Qt::LeftButton);
            require(keeps(QListView::IconMode),"Planner still shows the grid");
            QTest::mouseClick(tiles,Qt::LeftButton);
            QTest::mouseClick(free,Qt::LeftButton);
            require(keeps(QListView::ListMode) && !QSettings().value("catalog/tiles",true).toBool(),
                    "the list choice persists independently of placement");
            require(free->isChecked() && !doc.plannerPlacement() && doc.data()==start &&
                    doc.selection()==selection && doc.undo.index()==index,"one click restores Free without editing");
        }
        auto changeMode=[&](bool planner) {
            mode->setFocus();
            QTest::keyClick(mode,planner?Qt::Key_Down:Qt::Key_Up);
            require(doc.plannerPlacement()==planner && mode->currentIndex()==(planner?1:0),
                    "placement selector and active policy agree");
            require(doc.selection()==selection && doc.data()==start && doc.undo.index()==index,
                    "selecting placement from the header preserves geometry, selection and history");
        };
        auto focusViewport=[&] {
            // Xvfb has no WM to return activation after a native popup/modal.
            window.raise();window.activateWindow();
            require(QTest::qWaitForWindowActive(&window,1500),"shortcut window active");
            window.viewport()->setFocus();
            require(wait([&]{return window.viewport()->hasFocus();},1000),"viewport owns shortcut focus");
        };
        if(qEnvironmentVariableIsSet("KRIV_VERIFY_SYSTEM_DARK")) {
            window.setViewMode(ViewMode::Rendered);QTest::qWait(140);
            auto *v=window.viewport();focusViewport();
            QCursor::setPos(v->mapToGlobal(v->rect().center()));
            holdWheel(v);
            auto *wheel=v->findChild<QWidget *>("transform-wheel");
            require(wheel && wheel->isVisible(),"T opens radial transform");
            frame("wheel.png");
            QTest::mouseClick(wheel,Qt::LeftButton,{},wheel->rect().center()-QPoint(0,80));
            QTest::keyRelease(v,Qt::Key_T);
            QTest::qWait(90);
            const auto item=doc.selectedObject();
            const auto c=v->project({float(item["x"].toDouble()),float(item["y"].toDouble()+item["h"].toDouble()*.5),float(item["z"].toDouble())}).toPoint();
            QTest::mousePress(v,Qt::LeftButton,{},c+QPoint(72,0));
            QTest::mouseMove(v,c+QPoint(51,-51),80);
            frame("dial.png");
            require(!v->placementPreview().isEmpty() && doc.data()==start,"live rotation without mutation");
            QTest::mouseRelease(v,Qt::LeftButton,Qt::ShiftModifier,c+QPoint(51,-51));QTest::qWait(60);
            require(doc.undo.index()==index+1 && std::abs(std::remainder(doc.selectedObject()["angle"].toDouble()-item["angle"].toDouble()-45,360.))<.01,"drag rotates by 45 degrees in one edit");
            click("edit-undo");click("tool-move-object");
            focusViewport();
            QCursor::setPos(v->mapToGlobal(v->rect().center()));
            auto duplicate=[&]{
                QTest::keyClick(v,Qt::Key_D,Qt::ControlModifier);QTest::qWait(50);
                QTest::keyClick(v,Qt::Key_X);
                QTest::mouseMove(v,v->rect().center()+QPoint(95,0),70);
                QTest::qWait(70);
            };
            duplicate();
            require(!v->placementPreview().isEmpty() && doc.data()==start,"duplicate floats until committed");
            QTest::keyClick(v,Qt::Key_Escape);require(doc.data()==start && doc.undo.index()==index,"Esc leaves no copy or Undo");
            QCursor::setPos(v->mapToGlobal(v->rect().center()));QTest::qWait(50);
            duplicate();QTest::keyClick(v,Qt::Key_Return);QTest::qWait(80);
            require(doc.undo.index()==index+1 && doc.selection()!=selection && doc.selectedObject()["x"]!=item["x"] &&
                    doc.selectedObject()["z"]==item["z"] && doc.selectedObject()["kind"]==item["kind"],"duplicate confirmed on one axis with a fresh ID");
            click("edit-undo");require(doc.data()==start && doc.selection()==selection,"Undo removes only the new copy");
            const auto prior=v->wallMode();
            for(int i=0;i<2;i++){focusViewport();QTest::keyClick(v,Qt::Key_C,Qt::ShiftModifier);QTest::qWait(50);}
            require(v->wallMode()==prior && doc.data()==start,"second Shift+C restores previous mode");
            auto *nodes=window.findChild<QAction *>("open-material-graph");
            nodes->trigger();QTest::qWait(100);
            require(nodes->isChecked(),"open graph action checked");
            nodes->trigger();QTest::qWait(60);
            require(!nodes->isChecked(),"same action closes graph");
            nodes->trigger();QTest::qWait(120);
            bool closed=false;
            for(auto *button:window.findChildren<QToolButton *>("close-node-editor"))if(button->isVisible()){
                QTest::mouseClick(button,Qt::LeftButton);closed=true;break;
            }
            require(closed && !nodes->isChecked() && doc.data()==start,"visible node header close returns to unmodified model");
            window.setViewMode(ViewMode::Solid);QTest::qWait(90);
        }
        auto editHeight=[&](bool allowed) {
            bool opened=false,accepted=false;
            QTimer timer;
            timer.setSingleShot(true);
            QObject::connect(&timer,&QTimer::timeout,&window,[&] {
                auto *d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!d) return;
                auto *y=d->findChild<QDoubleSpinBox *>("transform-y");
                auto *buttons=d->findChild<QDialogButtonBox *>();
                if (y && buttons && y->suffix()==displayUnitSuffix()) {
                    opened=true;
                    y->setValue(7.1234*displayUnitScale());
                    d->grab().save(out.filePath(allowed?"free-transform.png":"planner-transform.png"));
                    QTest::mouseClick(buttons->button(QDialogButtonBox::Apply),Qt::LeftButton);
                    accepted=d->result()==QDialog::Accepted;
                }
                if (d->isVisible()) d->reject();
            });
            focusViewport();
            timer.start(250);
            QTest::keyClick(window.viewport(),Qt::Key_T,Qt::ControlModifier);
            require(opened && accepted==allowed,"Ctrl+T opens exact input in the current units and respects the placement policy");
        };
        changeMode(true);
        auto *tools=window.findChild<QWidget *>("viewport-toolbar");
        auto *librarySwitch=window.findChild<QToolButton *>("switch-library");
        auto *railMove=window.findChild<QToolButton *>("quick-tool-move-object");
        auto *shelfMove=window.findChild<QToolButton *>("direct-tool-move-object");
        auto *orbit=window.findChild<QToolButton *>("quick-tool-orbit-camera");
        const auto objectToolAvailable=[&] {
            if(!railMove || !shelfMove || !orbit || !orbit->isVisible())return false;
            auto *target=shelfMove->isVisible()?shelfMove:railMove;
            return railMove->defaultAction()==shelfMove->defaultAction() &&
                target->defaultAction()==window.findChild<QAction *>("tool-move-object") &&
                (shelfMove->isVisible()!=railMove->isVisible()) &&
                target->isEnabled() && target->visibleRegion().contains(target->rect().center());
        };
        auto *draw=window.findChild<QToolButton *>("quick-tool-room");
        auto *treeNow=window.findChild<QTreeWidget *>("scene-tree");
        require(tools && draw && !draw->isVisible() && librarySwitch &&
                librarySwitch->isVisible() && catalog->isVisible() && wait(objectToolAvailable,1000),
                "Planner has one reachable Move, spatial camera tools and an independent library");
        require(treeNow && treeNow->currentItem() && treeNow->currentItem()->data(0,Qt::UserRole).toString()==selection &&
                roomContext->currentIndex()==1,"canvas selection reaches Scene and Item");
        QTest::mouseClick(librarySwitch,Qt::LeftButton);
        QTest::qWait(80);
        require(!catalog->isVisible() && wait(objectToolAvailable,1000),"closing Library leaves 3D controls available");
        QTest::mouseClick(librarySwitch,Qt::LeftButton);
        QTest::qWait(80);
        click("toggle-viewport-tools");
        require(!tools->isVisible() && catalog->isVisible(),"hiding editor tools keeps the Planner catalogue");
        click("toggle-viewport-tools");
        require(tools->isVisible() && doc.data()==start && doc.selection()==selection && doc.undo.index()==index,
                "panel switches retain selection and history");
        for(const auto &name:{"switch-outliner","switch-properties"}) {
            auto *button=window.findChild<QToolButton *>(name);
            auto *dock=button && button->defaultAction() ? button->defaultAction() : nullptr;
            require(button && button->isVisible() && dock && dock->isChecked(),"panel switch is visible and active");
            QTest::mouseClick(button,Qt::LeftButton);QTest::qWait(70);
            require(!dock->isChecked(),"active dock closes from its panel switch");
            QTest::mouseClick(button,Qt::LeftButton);QTest::qWait(70);
            require(dock->isChecked() && doc.selection()==selection && doc.data()==start &&
                    treeNow->currentItem() && treeNow->currentItem()->data(0,Qt::UserRole).toString()==selection &&
                    roomContext->currentIndex()==1,"reopening Scene and Properties keeps selected Item");
        }
        if(systemDark) {
            auto *focus=window.findChild<QToolButton *>("focus-toggle");
            require(focus && focus->isVisible(),"focus toggle available in the editor header");
            QTest::mouseClick(focus,Qt::LeftButton);QTest::qWait(100);
            require(!tools->isVisible() && !catalog->isVisible() && !window.propertiesDock()->isVisible(),"temporary quiet workspace");
            QTest::mouseClick(focus,Qt::LeftButton);QTest::qWait(100);
            require(tools->isVisible() && catalog->isVisible() && window.propertiesDock()->isVisible() && doc.data()==start && doc.selection()==selection,"focus restores layout and selection");
        }
        auto exactByWheel=[&] {
            if(!systemDark)return;
            focusViewport();
            auto *v=window.viewport();
            const auto cursor=v->mapToGlobal(v->rect().center()+QPoint(12,-8));
            QCursor::setPos(cursor);QTest::qWait(60);
            holdWheel(v);
            auto *wheel=v->findChild<QWidget *>("transform-wheel");
            require(wheel && wheel->isVisible() &&
                    QLineF(wheel->mapToGlobal(wheel->rect().center()),cursor).length()<=2,
                    "T opens under the cursor away from viewport boundaries");
            const auto toExact=wheel->rect().center()+QLineF::fromPolar(90.,330.).p2().toPoint();
            QTest::mouseMove(wheel,toExact);QTest::qWait(180);
            frame(doc.plannerPlacement()?"planner-wheel-exact.png":"free-wheel-exact.png");
            bool opened=false;
            QTimer dismiss;
            dismiss.setSingleShot(true);
            QObject::connect(&dismiss,&QTimer::timeout,&window,[&]{
                auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if(!dialog)return;
                opened=dialog->objectName()=="exact-transform-dialog" &&
                       dialog->findChild<QDoubleSpinBox *>("transform-angle");
                dialog->reject();
            });
            dismiss.start(220);
            QTest::mouseClick(wheel,Qt::LeftButton,{},toExact);
            QTest::keyRelease(v,Qt::Key_T);
            require(opened && doc.data()==start && doc.selection()==selection && doc.undo.index()==index,
                    "clicking Exact on T opens numeric transform without changing the selected item on cancel");
            focusViewport();
        };
        exactByWheel();
        editHeight(false);
        require(doc.data()==start && doc.undo.index()==index,"Planner rejects an above-ceiling move without mutations");
        changeMode(false);
        require(wait(objectToolAvailable,1000) && railMove->isVisible() && !shelfMove->isVisible(),
                "Free restores Move to the rail with no duplicate object shelf");
        exactByWheel();
        auto expected=doc.selectedObject();
        expected.insert("y",7.1234);
        editHeight(true);
        require(doc.selectedObject()==expected && doc.undo.index()==index+1,"Free changes only elevation, preserving other coordinates exactly");
        click("edit-undo");
        require(doc.data()==start && doc.selection()==selection,"one Undo restores the original transform");
        click("edit-redo");
        require(doc.selectedObject()==expected,"Redo replays the exact transform");
        click("edit-undo");
        auto *turn=window.findChild<QDoubleSpinBox *>("item-transform-angle");
        require(turn && turn->isEnabled() && turn->isVisible(),"Item exposes its Rotation field");
        const double oldAngle=turn->value();
        const double newAngle=oldAngle>180?oldAngle-5:oldAngle+5;
        turn->setFocus();
        turn->selectAll();
        QTest::keyClicks(turn,QString::number(qRound(newAngle)));
        QTest::keyClick(turn,Qt::Key_Return);
        QTest::qWait(80);
        require(doc.undo.index()==index+1 && doc.selectedObject()["angle"].toDouble()==qRound(newAngle),
                "committed property edits the selected object exactly once");
        click("edit-undo");
        require(doc.data()==start && doc.selection()==selection && turn->value()==oldAngle,
                "undo restores the model and inspector field");
        auto *dimensions=window.findChild<QLabel *>("selected-dimensions");
        require(dimensions && dimensions->isVisible() && dimensions->text().section('(',0,0).count(QChar(0x00d7))==2
                && dimensions->text().contains(displayLength(object.value("h").toDouble())),
                "Properties includes height in the same order as the catalogue");
        frame("02-free-3d.png");
        QTest::mouseClick(tabs,Qt::LeftButton,{},tabs->tabRect(2).center());
        require(window.document().selection()==selection&&window.viewMode()==ViewMode::MaterialPreview,"materials preserves document and selection");
        auto *tint=window.findChild<QLineEdit *>("furniture-tint");require(tint&&tint->isVisible(),"selected material control is visible");
        tint->setFocus();QTest::keyClick(tint,Qt::Key_A,Qt::ControlModifier);QTest::keyClicks(tint,"#b8a58b");QTest::keyClick(tint,Qt::Key_Return);QTest::qWait(200);
        require(window.document().selectedObject().value("furnitureFinish").toObject().value("tint")=="#b8a58b","native material input updates the selected object");
        if(systemDark){
            const auto finishState=doc.data();
            auto *pick=window.findChild<QPushButton *>("pick-finish");
            auto *apply=window.findChild<QPushButton *>("apply-finish");
            require(pick && pick->isVisible() && apply && !apply->isEnabled(),"finish transfer is discoverable and empty by default");
            QTest::mouseClick(pick,Qt::LeftButton);
            const auto other=doc.objects().at(1).toObject();doc.select(other["id"].toString());
            QTest::mouseClick(apply,Qt::LeftButton);QTest::qWait(60);
            require(doc.selectedObject()["furnitureFinish"].toObject()["tint"]=="#b8a58b","apply sampled tint to second piece");
            doc.undo.undo();doc.select(selection);
            require(doc.data()==finishState,"finish transfer undoes independently");
        }
        auto *properties=window.findChild<QTabWidget *>("properties-tabs");require(properties,"properties context rail available");
        auto *rail=properties->tabBar();require(!rail->expanding(),"vertical rail does not expand cells to fill the pane");
        auto inspect=[&](const QString &label) {
            int bottom=0,cell=-1;
            for(int i=0;i<rail->count();++i)if(properties->isTabVisible(i)) {
                const auto r=rail->tabRect(i);qInfo()<<"rail logical cell"<<r.size()<<"expanding"<<rail->expanding();require(r.height()<=40&&r.width()<=44,"vertical context cells are compact");
                if(cell<0)cell=r.height();
                require(std::abs(cell-r.height())<=1,"vertical context cells have equal height");bottom=std::max(bottom,r.bottom());
            }
            rail->grab(QRect(0,0,rail->width(),bottom+4)).save(out.filePath("rail-"+label+"-selected.png"));
            QTest::mouseMove(rail,rail->tabRect(0).center());QTest::qWait(60);rail->grab(QRect(0,0,rail->width(),bottom+4)).save(out.filePath("rail-"+label+"-hover.png"));
            rail->setFocus();QTest::keyClick(rail,Qt::Key_Down);QTest::qWait(60);rail->grab(QRect(0,0,rail->width(),bottom+4)).save(out.filePath("rail-"+label+"-focus.png"));
            for(int i=0;i<properties->count();++i)if(properties->isTabVisible(i)) {
                QTest::mouseClick(rail,Qt::LeftButton,{},rail->tabRect(i).center());QTest::qWait(80);
                for(auto *scroll:properties->currentWidget()->findChildren<QScrollArea *>())if(scroll->isVisible())require(scroll->horizontalScrollBar()->maximum()==0,"standard property panes need no horizontal scrolling");
                if(auto *scroll=qobject_cast<QScrollArea *>(properties->currentWidget())) {
                    require(scroll->horizontalScrollBar()->maximum()==0,"standard property pane has no hidden right edge");
                    for(auto *field:scroll->widget()->findChildren<QWidget *>())if(field->isVisible()&&(qobject_cast<QLineEdit *>(field)||qobject_cast<QAbstractSpinBox *>(field)||qobject_cast<QComboBox *>(field)||qobject_cast<QPushButton *>(field))) {
                        const QRect r(field->mapTo(scroll->viewport(),QPoint()),field->size());
                        require(r.left()>=0&&r.right()<scroll->viewport()->width(),"standard property controls fit fully across the viewport");
                    }
                }
            }
            QTest::mouseClick(rail,Qt::LeftButton,{},rail->tabRect(1).center());QTest::qWait(80);
        };
        inspect("wide");const auto normalSize=window.size();window.resize(820,700);QTest::qWait(200);inspect("narrow");
        frame("properties-narrow.png");window.resize(normalSize);QTest::qWait(150);
        require(window.document().selectedObject().value("name")==object.value("name"),"localized display preserves the original editable object name");
        auto *tree=window.findChild<QTreeWidget *>("scene-tree");bool localized=false;
        for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString()==object.value("id").toString())localized=(*it)->text(0)==QCoreApplication::translate("Catalog","Sofa");
        require(localized,"default builtin display is localized while raw names remain unchanged");
        frame("02-materials.png");
        if(systemDark)frame("catalogue-sofa.png");
        auto *sceneSearch=window.findChild<QLineEdit *>("scene-search");require(sceneSearch,"native scene filter is available");sceneSearch->setText(object.value("name").toString());QTest::qWait(80);frame("03-scene-search.png");sceneSearch->clear();
        auto *shading=window.findChild<QToolButton *>("viewport-shading-settings");require(shading&&shading->isVisible()&&shading->visibleRegion().contains(shading->rect().center()),"shading settings reachable in editor header");
        bool popupChecked=false;
        QTimer::singleShot(120,[&]{auto *menu=shading->menu();popupChecked=menu&&menu->isVisible()&&menu->layoutDirection()==window.layoutDirection()&&menu->findChild<QComboBox *>("shading-lighting");if(menu){menu->grab().save(out.filePath("shading-popup.png"));menu->close();}});
        QTest::mouseClick(shading,Qt::LeftButton);QTest::qWait(180);require(popupChecked,"shading popover keeps command direction and exposes lighting controller");
        auto *palette=window.findChild<QAction *>("open-wall-palette");require(palette&&!palette->isEnabled(),"radial palette unavailable outside painting");
        const auto hasWheelVariant=[&]{
            return railMove->menu() && railMove->menu()->actions().contains(window.findChild<QAction *>("transform-wheel-action"));
        };
        require(hasWheelVariant(),"Move offers the transform wheel outside painting");
        click("tool-orbit-camera");
        click("paint-wall-side");
        require(palette->isEnabled() && !hasWheelVariant(),"Move does not label the brush palette as a transform");
        require(window.findChild<QAction *>("tool-move-object")->isChecked(),"painting takes the pointer back from Orbit");
        auto *tile=window.findChild<QToolButton *>("brush-tile-3");
        require(tile && tile->isVisible(),"brush presets visible when painting");
        QTest::mouseClick(tile,Qt::LeftButton);
        if(systemDark) {
            // Drive actual wall picks in the public example. The first click on
            // a visible side only chooses a target, never paints the surface.
            auto *view=window.viewport();
            const auto untouched=doc.data();
            bool picked=false;
            for(int wall=0;wall<outline(doc.room()).size() && !picked;++wall) {
                const auto edge=insideEdge(doc.room(),wall);
                for(double t:{.18,.65,.85,.36}) {
                    const auto at=edge.pointAt(t);
                    const auto point=view->project({float(at.x()),float(doc.room()["height"].toDouble()*.8),float(at.y())}).toPoint();
                    if(!view->rect().contains(point))continue;
                    QTest::mouseClick(view,Qt::LeftButton,{},point);
                    focusViewport();
                    QCursor::setPos(view->mapToGlobal(view->rect().center()));
                    require(palette->isEnabled() && palette->shortcuts().contains(QKeySequence("Q")),"Q is bound while the paint tool is active");
                    holdWheel(view,Qt::Key_Q);
                    auto *wheel=view->findChild<QWidget *>("wall-palette");
                    require(wheel && wheel->isVisible(),"Q opens the palette over the current viewport");
                    auto *fill=wheel->findChild<QPushButton *>("fill-wall-side");
                    if(fill && fill->isEnabled()){picked=true;break;}
                    QTest::keyClick(wheel,Qt::Key_Escape);QTest::keyRelease(view,Qt::Key_Q);
                    QTest::qWait(50);
                }
            }
            require(picked && untouched==doc.data(),"visible wall enables Fill without committing a stroke");
        } else click("open-wall-palette");
        auto *popup=window.viewport()->findChild<QWidget *>("wall-palette");require(popup&&popup->isVisible(),"native circular palette opens in active wall paint");
        auto *selector=popup->findChild<KoTriangleColorSelector *>("wall-colour-triangle");require(selector,"real LGPL Krita selector is instantiated");
        auto *sizeControl=popup->findChild<QDoubleSpinBox *>("wall-brush-size");
        auto *strength=popup->findChild<QDoubleSpinBox *>("wall-brush-opacity");
        require(sizeControl && strength,"wall brush controls are present");
        require(tile->isChecked() && sizeControl->value()==140 && strength->value()==45,"side panel and ring share a single brush");
        if(systemDark) {
            QTest::qWait(200);
            // Capture this native application window on the isolated Xvfb runner only.
            if(qEnvironmentVariableIsSet("GITHUB_ACTIONS"))
                require(window.screen()->grabWindow(window.winId()).save(out.filePath("system-brushes.png")),
                        "English System/Graphite workspace with native palette");
        }
        const auto beforePreset=doc.data();
        for(int i=0;i<5;++i) {
            auto *b=popup->findChild<QAction *>("wall-brush-"+QString::number(i));
            require(b && !b->icon().pixmap(64,64).isNull(),"preset shows a Krita thumbnail");
            auto *ring=popup->findChild<KisPopupPalette *>();
            require(ring && ring->isVisible() && sizeControl->mapTo(popup,QPoint()).y()>=ring->height(),
                    "Krita preset ring is separate from the numeric controls");
            const auto path=ring->createPathFromPresetIndex(i).boundingRect();
            const auto point=path.center().toPoint()+QPoint(ring->width()/2,ring->height()/2);
            require(path.width()>=86 && ring->findPresetSlot(point)==i && ring->findPresetSlot(ring->rect().center())==-1,
                    "visible large preview and upstream hit path agree");
            if(i==0) {
                QTest::mousePress(ring,Qt::LeftButton,{},point);
                QTest::mouseRelease(ring,Qt::LeftButton,{},QPoint(192,277));
                require(ring->activePreset()==3 && tile->isChecked(),"releasing outside a slot cancels selection");
            }
            if(i==2 || i==3) require(point.y()>ring->height()/2,"lower half contains selectable brushes");
            const auto edge=point+QPoint(int(path.width()*.45),0);
            require(ring->findPresetSlot(edge)==i,"near-rim point belongs to the visible preset");
            QTest::mouseClick(ring,Qt::LeftButton,{},edge);
            require(b->isChecked() && ring->activePreset()==i,"brush selection matches the editable controls");
            if(i==3)require(sizeControl->value()==140 && strength->value()==45,"wide glaze adjusts diameter and opacity");
        }
        require(sizeControl->value()==10 && strength->value()==100 && doc.data()==beforePreset,"fine brush ready without painting the wall");
        auto *wheel=popup->findChild<KisPopupPalette *>();
        QTest::keyClick(wheel,Qt::Key_Right);
        require(wheel->activePreset()==0 && sizeControl->value()==28,"keyboard wraps to first brush");
        QTest::keyClick(wheel,Qt::Key_Left);
        require(wheel->activePreset()==4 && sizeControl->value()==10,"keyboard wraps to last brush");
        strength->setValue(89);
        require(!popup->findChild<QAction *>("wall-brush-4")->isChecked(),"manual override clears preset indicator");
        for(auto icon:{palette->icon(),window.findChild<QAction *>("paint-wall-side")->icon(),popup->findChild<QPushButton *>("fill-wall-side")->icon()}) {
            const auto pixels=icon.pixmap(24,24).toImage();
            bool ink=false;
            for(int y=0;y<pixels.height();++y)for(int x=0;x<pixels.width();++x)ink|=qAlpha(pixels.pixel(x,y))>100;
            require(ink,"native paint action renders visible SVG pixels");
        }
        require(popup->grab().save(out.filePath("radial-palette.png")),"radial palette actual frame captured");QTest::keyClick(popup,Qt::Key_Escape);
        if(systemDark)QTest::keyRelease(window.viewport(),Qt::Key_Q);
        click("paint-wall-side");
        require(!palette->isEnabled() && hasWheelVariant(),"leaving paint restores the Move menu");
        focusViewport();holdWheel(window.viewport());
        QWidget *restoredWheel=nullptr;
        require(wait([&]{
            for(auto *w:window.viewport()->findChildren<QWidget *>("transform-wheel"))
                if(w->isVisible()){restoredWheel=w;return true;}
            return false;
        },600),"T opens the actual transform wheel again after paint");
        QTest::keyClick(restoredWheel,Qt::Key_Escape);QTest::keyRelease(window.viewport(),Qt::Key_T);
        auto *storeView=window.findChild<QAction *>("save-camera-view");
        auto *recallView=window.findChild<QAction *>("recall-camera-view");
        auto *removeView=window.findChild<QAction *>("remove-camera-view");
        require(storeView && storeView->isEnabled() && recallView && !recallView->isEnabled() && removeView,"View menu exposes camera controls");
        const auto noCamera=doc.data();
        window.viewport()->frameSelection();
        require(window.viewport()->setPhotoCamera({51.5,2.75,4}),"valid lens settings");
        QTest::qWait(180);
        const auto eye=window.viewport()->cameraPosition();
        const auto history=doc.undo.index();
        storeView->trigger();
        require(doc.undo.index()==history+1 && recallView->isEnabled() && doc.data().contains("photoView"),
                "saving a view adds one undo step");
        doc.undo.undo();
        require(doc.data()==noCamera && !recallView->isEnabled(),"Undo removes the view and restores the prior file version");
        doc.undo.redo();
        const auto saved=doc.data();
        auto bad=saved.value("photoView").toObject();
        bad.insert("focus",-2);
        require(!doc.setSavedCamera(bad) && doc.data()==saved && doc.undo.index()==history+1,"invalid camera cannot replace a valid view");
        removeView->trigger();
        require(!doc.data().contains("photoView"),"remove command clears the stored view");
        doc.undo.undo();
        require(window.savePath(out.filePath("edited-public-example.kriv")),"edited public example saved separately");
        window.viewport()->setPhotoCamera({});
        require(window.openPath(out.filePath("edited-public-example.kriv")) && doc.data()==saved,
                "saved plan, material and camera reopen unchanged");
        window.setViewMode(ViewMode::Plan);
        recallView->trigger();
        QTest::qWait(200);
        const auto lens=window.viewport()->photoCamera();
        require(window.viewMode()==ViewMode::Rendered && (window.viewport()->cameraPosition()-eye).length()<.001
                && lens.fieldOfView==51.5 && lens.focusDistance==2.75 && lens.fStop==4
                && !doc.dirty() && doc.undo.index()==0 && doc.data()==saved,
                "recall restores framing and optics without editing the reopened file");
        frame("04-recalled-view.png");
        if(qEnvironmentVariableIsSet("KRIV_WORKSPACE_EDIT_ONLY")) {
            bool dialogSeen=false,created=false;
            auto openNew=[&](bool create) {
                QTimer timer;
                timer.setSingleShot(true);
                QObject::connect(&timer,&QTimer::timeout,&window,[&]{
                    auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                    if(!dialog || dialog->objectName()!="new-project-dialog")return;
                    auto *templates=dialog->findChild<QListWidget *>("project-templates");
                    auto *w=dialog->findChild<QDoubleSpinBox *>("inside-width");
                    auto *depth=dialog->findChild<QDoubleSpinBox *>("inside-depth");
                    auto *button=dialog->findChild<QPushButton *>("create-project");
                    if(!templates || !w || !depth || !button){dialog->reject();return;}
                    templates->setCurrentRow(1);
                    dialogSeen=w->value()==6*displayUnitScale() && depth->value()==4.5*displayUnitScale();
                    w->setValue(3.8*displayUnitScale());
                    depth->setValue(2.8*displayUnitScale());
                    if(create){
                        created=dialog->grab().save(out.filePath("new-project.png"));
                        QTest::mouseClick(button,Qt::LeftButton);
                    } else dialog->reject();
                });
                focusViewport();
                timer.start(250);
                QTest::keyClick(window.viewport(),Qt::Key_N,Qt::ControlModifier);
            };
            openNew(false);
            require(dialogSeen,"Ctrl+N opens the template dialog and Studio sets exact inside dimensions");
            require(doc.data()==saved && !doc.dirty(),"cancel preserves the active project and saved camera");
            openNew(true);
            require(created && doc.path().isEmpty() && doc.dirty() && doc.objects().isEmpty()
                    && std::abs(finishedArea(doc.room())-10.64)<1e-6 && window.viewMode()==ViewMode::Plan,
                    "New project uses finished inside dimensions and starts a separate plan");
            const auto rectangle=doc.data();
            require(window.savePath(out.filePath("new-room.kriv")) && window.openPath(out.filePath("new-room.kriv"))
                    && doc.data()==rectangle,"template and custom dimensions round-trip");
            if(systemDark){
                window.raise();window.activateWindow();require(QTest::qWaitForWindowActive(&window,1500),"plan active after dialog");
                plan->setFocus();QCursor::setPos(plan->mapToGlobal(plan->rect().center()));
                holdWheel(plan);
                auto *ring=plan->findChild<QWidget *>("transform-wheel");
                require(ring && ring->isVisible(),"T on an empty plan offers drawing tools");
                frame("floor-wheel.png");
                QTest::keyRelease(ring,Qt::Key_T);QTest::qWait(60);
                require(!plan->findChild<QWidget *>("transform-wheel") && doc.data()==rectangle && !doc.dirty(),"releasing T at the centre cancels without starting a plan tool");
            }
            if((systemDark || large) && qEnvironmentVariableIsSet("GITHUB_ACTIONS")) {
                QTimer guard;guard.setInterval(6500);
                QObject::connect(&guard,&QTimer::timeout,&window,[&]{
                    if(auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget())){
                        qCritical()<<"Unanswered dialog"<<dialog->windowTitle();
                        dialog->reject();
                    }
                });
                QTemporaryDir fixture;
                require(fixture.isValid(),"private CI test directory");
                QFile source(":/assets/woven-chair.glb");
                require(source.copy(fixture.filePath("chair.glb")),"copy the public woven-chair fixture");
                auto chooseRow=[&](int i) {
                    catalog->scrollToItem(catalog->item(i));QTest::qWait(120);
                    QTest::mouseClick(catalog->viewport(),Qt::LeftButton,{},catalog->visualItemRect(catalog->item(i)).center());
                    QTest::qWait(320);
                };
                auto loadLibrary=[&](bool withPhoto) {
                    QFile manifest(fixture.filePath("catalog.json"));
                    QJsonObject entry{{"id","chair"},{"category","Seating"},{"name","Woven chair"},
                                      {"file","chair.glb"},{"metresPerUnit",1},{"root",0}};
                    QJsonArray entries{entry};
                    if(withPhoto){
                        auto light=entry;
                        light["id"]="anchor-test";light["name"]="Local anchor test";
                        light["behavior"]=QJsonObject{{"type","light"},{"mount","surface"},{"defaultOn",false},{"anchorSource","estimated"},
                            {"emitters",QJsonArray{QJsonObject{{"position",QJsonArray{.75,.55,.5}},{"intensity",1.5},{"color","#ffe4b3"}}}}};
                        auto fabric=entry;
                        fabric["id"]="flat-test";fabric["name"]="Orientation test";
                        fabric["behavior"]=QJsonObject{{"type","textile"},{"familyId","test-fabric"},{"state","flat"},{"placement","floor"},{"turn",0}};
                        auto folded=fabric;folded["id"]="folded-test";folded["name"]="Folded sample";
                        auto state=folded.value("behavior").toObject();state["state"]="folded";folded["behavior"]=state;
                        folded["metresPerUnit"]=.5;
                        entries.prepend(light);entries.prepend(folded);entries.prepend(fabric);
                        entry["id"]="chair-alt";entry["name"]="Woven chair II";entry["preview"]="chair.png";entries.append(entry);
                    }
                    QJsonObject lib{{"name","Public samples"},{"schema","kriv.asset-library"},{"version",1},{"assets",entries}};
                    require(manifest.open(QIODevice::WriteOnly),"fixture manifest opens");
                    manifest.write(QJsonDocument(lib).toJson());manifest.close();
                    QTimer::singleShot(280,&manifest,[path=manifest.fileName()] {
                        for(auto *top:QApplication::topLevelWidgets())if(auto *d=qobject_cast<QFileDialog *>(top);d && d->isVisible()) {
                            if(auto *edit=d->findChild<QLineEdit *>("fileNameEdit")){
                                edit->setText(path);QTest::keyClick(edit,Qt::Key_Return);
                            }else d->reject();
                        }
                    });
                    guard.start();
                    window.findChild<QAction *>("open-furniture-library")->trigger();
                    guard.stop();
                    require(catalog->count()>16,"File opens local GLB catalogue");
                    chooseRow(catalog->count()-1);
                };
                loadLibrary(false);
                require(wait(nonemptyPreview,3000) && model->grabFramebuffer()!=sofaPreview && supplied->isHidden(),
                        "import without an image shows its own GLB model");
                model->orbitBy({148,-18});QTest::qWait(150);
                require(model->grabFramebuffer().save(fixture.filePath("chair.png")),"save supplied GLB image fixture");
                const auto chairSize=details->text().section('(',0,0).simplified();
                const auto number=[](double metres){return displayLength(metres).chopped(displayUnitSuffix().size());};
                require(chairSize==QString("%1 × %2 × %3").arg(number(.83),number(.70),displayLength(1.04)),
                        "import dimensions before placement in width, depth, height order with one shared unit");
                frame("catalogue-import.png");
                loadLibrary(true);
                require(supplied->isVisible() && !supplied->pixmap().isNull() && model->isHidden(),
                        "supplied large preview retained when present");
                auto *toggle=window.findChild<QToolButton *>("catalog-3d");
                require(toggle && toggle->isVisible(),"3D preview remains available alongside supplied images");
                QTest::mouseClick(toggle,Qt::LeftButton);QTest::qWait(220);
                require(nonemptyPreview() && supplied->isHidden(),"switch supplied preview to GLB");
                QTest::mouseClick(toggle,Qt::LeftButton);QTest::qWait(160);
                require(supplied->isVisible() && model->isHidden(),"return to supplied preview");
                const int last=catalog->count()-1;
                chooseRow(last-1);QTest::qWait(250);
                require(nonemptyPreview(),"GLB cached from an actual selection");
                chooseRow(last);
                require(catalog->currentRow()==last && supplied->isVisible() && !supplied->pixmap().isNull(),
                        "selected library row matches its large supplied preview");
                auto chairPixels=[&](int i){
                    auto rect=catalog->visualItemRect(catalog->item(i));rect.setWidth(54);
                    const auto tile=catalog->viewport()->grab(rect).toImage();
                    int blue=0;
                    for(int y=0;y<tile.height();++y)for(int x=0;x<tile.width();++x){
                        const auto c=tile.pixelColor(x,y);
                        if(c.blue()>c.red()+22 && c.green()>c.red()+16)++blue;
                    }
                    qInfo()<<"library thumbnail woven pixels"<<i<<tile.size()<<blue;
                    return blue>12;
                };
                frame("catalogue-rows.png");
                require(chairPixels(last) && chairPixels(last-1),"both painted row icons contain the blue woven upholstery");
                require(doc.data()==rectangle && !doc.dirty(),"previewing both libraries is read-only");
                chooseRow(0);
                require(wait(nonemptyPreview,3000) && supplied->isHidden(),"switching back restores built-in geometry");
#if defined(Q_OS_LINUX)
                if(qEnvironmentVariableIsSet("KRIV_CI_XVFB_DRAG")) {
                    auto dropRow=[&](int index,bool threeD=false,bool toWall=false) {
                        chooseRow(index);
                        const auto rowRect=catalog->visualItemRect(catalog->item(index));
                        require(catalog->viewport()->rect().contains(rowRect.center()) && catalog->itemAt(rowRect.center())==catalog->item(index),
                              "source thumbnail is visible and belongs to the intended row");
                        const auto from=catalog->viewport()->mapToGlobal(rowRect.center());
                        auto *view=window.viewport();
                        const auto middle=outline(doc.room()).boundingRect().center();
                        const auto to=threeD?view->mapToGlobal(toWall?view->rect().center():view->project({float(middle.x()),0,float(middle.y())}).toPoint())
                            :plan->mapToGlobal(plan->rect().center());
                        QTimer held;
                        bool captured=false;
                        if(threeD){
                            QObject::connect(&held,&QTimer::timeout,&window,[&]{
                                if(captured || view->placementPreview().value("kind")!="import" ||
                                   (QCursor::pos()-to).manhattanLength()>4)return;
                                captured=doc.data()==rectangle && !doc.dirty() && window.grab().save(out.filePath("carried.png"));
                            });
                            held.start(100);
                        }
                        auto xy=[](QPoint p){return QStringList{QString::number(p.x()),QString::number(p.y())};};
                        QStringList events;
                        events<<"mousemove"<<xy(from)<<"sleep"<<"0.1"<<"mousedown"<<"1"<<"sleep"<<"0.1"
                              <<"mousemove"<<xy(from+QPoint(18,0))<<"sleep"<<"0.25"
                              <<"mousemove"<<xy(to-QPoint(40,0))<<"sleep"<<"0.25"<<"mousemove"<<xy(to-QPoint(5,0))
                              <<"sleep"<<"0.25"<<"mousemove"<<xy(to)
                              <<"sleep"<<(threeD?"1.4":"0.3")<<"mouseup"<<"1";
                        QProcess pointer;
                        pointer.start("/usr/bin/xdotool",events);
                        require(wait([&]{return pointer.state()==QProcess::NotRunning;},5000) && pointer.exitCode()==0,
                                "isolated X11 native drag gesture completed");
                        held.stop();
                        if(threeD)require(captured,"import displayed on the 3D floor before committing");
                        QTest::qWait(220);
                    };
                    dropRow(0);
                    require(doc.objects().size()==1 && doc.selectedObject()["kind"]=="sofa","real drag from coloured row places a sofa");
                    frame("catalogue-drop.png");
                    doc.undo.undo();
                    require(doc.data()==rectangle,"built-in drop undoes as one edit");
                    window.findChild<QAction *>("placement-policy")->setChecked(true);
                    window.setViewMode(ViewMode::MaterialPreview);window.viewport()->fit();window.viewport()->isometricView();QTest::qWait(250);
                    dropRow(catalog->count()-1,true);
                    require(doc.objects().size()==1 && doc.selectedObject()["catalogId"]=="chair-alt" &&
                        doc.selectedObject()["y"].toDouble()==0 && window.viewport()->placementPreview().isEmpty(),"native GLB drop matches the carried item");
                    frame("landed.png");
                    doc.undo.undo();require(doc.data()==rectangle && !doc.dirty(),"single Undo restores empty room after native 3D drop");
                    window.findChild<QAction *>("placement-policy")->setChecked(false);
                    window.setViewMode(ViewMode::Plan);QTest::qWait(180);
                    dropRow(catalog->count()-3);
                    const auto lamp=doc.selectedObject();const auto localId=doc.selection();
                    require(lamp["catalogId"]=="anchor-test" && catalogLight(lamp) && doc.lightState(localId)==false,"manifest behavior reaches a placed instance");
                    require(doc.toggleMotion(localId),"local emitter works without a prepared scene");
                    auto pose=doc.selectedObject();pose["angle"]=90;pose["w"]=1.2;pose["x"]=1.5;pose["z"]=1.8;
                    require(doc.move(pose),"rotate and resize a local light");
                    const auto resolved=lightInstances(doc.objects(),{}).first().toObject();
                    require(qAbs(resolved["x"].toDouble()-1.5)<1e-5 && qAbs(resolved["z"].toDouble()-1.5)<1e-5 &&
                            qAbs(resolved["y"].toDouble()-.55*pose["h"].toDouble())<1e-5,"local source follows rotated bounds");
                    const auto anchorScene=doc.data();
                    require(window.savePath(out.filePath("anchored.kriv")) && window.openPath(out.filePath("anchored.kriv")) &&
                           doc.data()==anchorScene && doc.lightState(localId)==true,"local behavior persists offline");
                    require(window.openPath(out.filePath("new-room.kriv")),"restore clean placement room");
                    window.setViewMode(ViewMode::Plan);QTest::qWait(150);
                    dropRow(catalog->count()-4);
                    auto textile=doc.selectedObject();
                    require(flatTextile(textile) && !textile["solid"].toBool() && textile["y"].toDouble()==0,"flat catalog textile preserves asset and floor");
                    const auto textileId=doc.selection();
                    auto *variants=window.findChild<QComboBox *>("catalog-variants");
                    require(variants && variants->isVisible() && variants->count()==2,"two variants share one row");
                    variants->setFocus();QTest::keyClick(variants,Qt::Key_Down);QTest::qWait(250);
                    auto *replace=window.findChild<QPushButton *>("replace-textile");
                    require(replace && replace->isVisible(),"instance replacement is explicit");
                    QTest::mouseClick(replace,Qt::LeftButton);QTest::qWait(120);
                    require(doc.objects().size()==1 && doc.selection()==textileId && doc.selectedObject()["catalogId"]=="folded-test" &&
                        qAbs(doc.selectedObject()["w"].toDouble()-.5*textile["w"].toDouble())<.0001,"one variant selected without stacking or stale dimensions");
                    doc.undo.undo();require(doc.selectedObject()==textile,"Undo variant restores flat item");
                    QString reason;
                    require(doc.hangSelection(0,false,&reason) && doc.selectedObject()["hung"].toBool() &&
                        doc.selectedObject()["asset"]==textile["asset"] && doc.selection()==textileId,"one textile instance hangs by physical dimensions");
                    require(doc.layRug(&reason) && doc.selectedObject()==textile,"same GLB returns to its floor pose");
                    doc.undo.undo();doc.undo.undo();doc.undo.undo();
                    require(doc.data()==rectangle,"surface switching undo chain");
                    dropRow(catalog->count()-1);
                    require(doc.objects().size()==1 && doc.selectedObject()["kind"]=="import","real drag from supplied GLB row places that model");
                    const auto imported=doc.data();
                    const auto id=doc.selection();
                    auto *attach=window.findChild<QPushButton *>("item-attach-light");
                    require(attach && attach->isVisible() && !doc.lightState(id).has_value(),"a plain GLB stays decorative until attached");
                    QTest::mouseClick(attach,Qt::LeftButton);QTest::qWait(120);
                    require(doc.lightState(id).value_or(false),"explicit attachment makes an emitter");
                    auto *power=window.findChild<QDoubleSpinBox *>("emitter-power");
                    power->setValue(3.75);QTest::qWait(90);
                    auto *sw=window.findChild<QCheckBox *>("item-light-switch");
                    sw->click();require(doc.lightState(id)==false,"new light switches off");
                    doc.undo.undo();frame("attach.png");
                    require(doc.lightState(id)==true && doc.selectedObject()["attachedLight"].toObject()["power"]==3.75,"Undo restores an independently controllable light");
                    const auto savedLight=doc.data();
                    doc.undo.undo();doc.undo.undo();
                    require(doc.data()==imported,"Undo attachment restores original mesh");
                    doc.undo.undo();
                    require(doc.data()==rectangle,"import drop undo removes its embedded bytes");
                    for(int j=0;j<3;++j)doc.undo.redo();
                    require(window.savePath(out.filePath("attached.kriv")) && window.openPath(out.filePath("attached.kriv")) && doc.data()==savedLight && doc.lightState(id)==true,"GLB and attached light survive save/reopen");
                    const int available=catalog->count();
                    for(bool enable:{false,true}){
                        bool verified=false;
                        QTimer::singleShot(150,&window,[&]{
                            auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                            if(!dialog)return;
                            auto *pages=dialog->findChild<QListWidget *>("preferences-categories");
                            auto *packs=dialog->findChild<QListWidget *>("preferences-libraries");
                            auto *preview=dialog->findChild<QListWidget *>("pack-preview");
                            auto *buttons=dialog->findChild<QDialogButtonBox *>();
                            if(!pages || !packs || !preview || !buttons || packs->count()!=1){dialog->reject();return;}
                            pages->setCurrentRow(7);QTest::qWait(100);
                            verified=preview->isVisible() && preview->count()==5 &&
                                packs->currentItem() && (packs->currentItem()->checkState()==Qt::Checked)!=enable;
                            if(!verified){dialog->reject();return;}
                            packs->setFocus();QTest::keyClick(packs,Qt::Key_Space);QTest::qWait(70);
                            if(enable)dialog->grab().save(out.filePath("packs.png"));
                            if(buttons->button(QDialogButtonBox::Ok)->isEnabled())
                                QTest::mouseClick(buttons->button(QDialogButtonBox::Ok),Qt::LeftButton);
                            else dialog->reject();
                        });
                        window.findChild<QAction *>("interface-preferences-action")->trigger();
                        require(verified && catalog->count()==(enable?available:16) && doc.data()==savedLight &&
                                doc.lightState(id)==true && QFileInfo::exists(fixture.filePath("chair.glb")),
                                "pack preview, disable and re-enable preserve placed data and files");
                    }
                    if(qEnvironmentVariableIsSet("KRIV_TABLE_PACK")){
#include "catalog_motion_smoke.inc"
                    }
                }
#endif

            }
            return 0;
        }
        {
            click("final-render");auto *dialog=window.findChild<FinalRenderDialog *>("final-render-dialog");require(dialog&&dialog->isVisible(),"ordinary render button opens native renderer");
            if(auto *advanced=dialog->findChild<QToolButton *>("render-advanced-toggle")){QTest::mouseClick(advanced,Qt::LeftButton);QTest::qWait(40);}
            dialog->findChild<QLineEdit *>("render-output")->setText(out.absoluteFilePath("Workspace frame.png"));
            dialog->findChild<QSpinBox *>("render-width")->setValue(320);dialog->findChild<QSpinBox *>("render-height")->setValue(200);
            if(large)require(dialog->windowTitle()==QString::fromUtf8("Получить изображение")&&dialog->findChild<QPushButton *>("render-start")->text()==QString::fromUtf8("&Получить кадр"),"Russian PNG dialog uses embedded translations");
            dialog->findChild<QSpinBox *>("render-samples")->setValue(8);dialog->findChild<QSpinBox *>("render-threads")->setValue(2);
            QSignalSpy finished(dialog,&FinalRenderDialog::completed);QTest::mouseClick(dialog->findChild<QPushButton *>("render-start"),Qt::LeftButton);
            require(wait([&]{return !finished.isEmpty();},60000),"bounded CPU render completed");
            require(finished[0][0].toBool(),qPrintable(dialog->findChild<QLabel *>("render-status")->text()));
            require(QImage(out.filePath("Workspace frame.png")).size()==QSize(320,200),"real frame is saved and displayed inside kriv");
            require(dialog->grab().save(out.filePath("04-native-render.png")),"actual native render dialog captured");dialog->reject();
        }
        QFile f(out.filePath("result.json"));if(f.open(QIODevice::WriteOnly))f.write(QJsonDocument(QJsonObject{{"passed",true},{"dpr",window.devicePixelRatioF()},{"scope","Linux actual Qt window, public synthetic example; Windows not run"}}).toJson());
        return 0;
    } catch(const std::exception &e) {qCritical().noquote()<<e.what();window.grab().save(out.filePath("failure.png"));return 1;}
}
}

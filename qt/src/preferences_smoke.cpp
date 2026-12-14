#include "window.hpp"
#include "ui_preferences.hpp"
#include "user_settings.hpp"
#include "viewport.hpp"
#include "final_render.hpp"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QJsonDocument>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QWheelEvent>
#include <QWindow>
#include <stdexcept>
namespace kriv {
int runPreferencesSmoke(Window &w,const QString &directory) {
    const QDir out(directory);const auto phase=qEnvironmentVariable("KRIV_PREF_PHASE");
    auto need=[](bool ok,const char *message){if(!ok)throw std::runtime_error(message);qInfo().noquote()<<"PASS"<<message;};
    auto visible=[](QWidget *widget){for(auto *p=widget->parentWidget();p;p=p->parentWidget())if(auto *s=qobject_cast<QScrollArea *>(p))s->ensureWidgetVisible(widget);QTest::qWait(50);};
    try {
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
        QDir().mkpath(directory);w.activateWindow();w.raise();need(QTest::qWaitForWindowActive(&w,1500),"actual editor active");
        const auto document=w.document().data();const auto undo=w.document().undo.index();
        auto *placementDefault=w.findChild<QAction *>("placement-policy");
        auto *densityDefault=w.findChild<QToolButton *>("catalog-tiles");
        auto *quickCatalog=w.findChild<QListWidget *>("catalog-list");
        auto gridActive=[quickCatalog]{return quickCatalog->viewMode()==QListView::IconMode;};
        need(placementDefault && densityDefault && quickCatalog,"real consumer controls exist");
        const bool originalPlacement=placementDefault->isChecked(),originalGrid=gridActive();
        auto exerciseStartupConsumers=[&]{
            // Plan/3D never resets the active layout. Only a new project applies a pinned default.
            w.setViewMode(ViewMode::MaterialPreview);
            densityDefault->click();
            need(!gridActive(),"manual list override applies in Planner");
            w.setViewMode(ViewMode::Plan);
            need(!gridActive(),"switching to Plan keeps the user-selected list");
            QTest::keyClick(&w,Qt::Key_1,Qt::ControlModifier);
            need(w.viewMode()==ViewMode::MaterialPreview && !gridActive(),
                 "Ctrl+1 restores the 3D view without changing the list");
            placementDefault->setChecked(false);
            bool created=false;
            QTimer::singleShot(100,&w,[&]{
                if(auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                   dialog && dialog->objectName()=="new-project-dialog"){
                    auto *create=dialog->findChild<QPushButton *>("create-project");
                    created=create!=nullptr;
                    if(create)create->click();else dialog->reject();
                }
            });
            w.findChild<QAction *>("new-project")->trigger();
            need(created && w.viewMode()==ViewMode::Plan && placementDefault->isChecked() && gridActive(),
                 "New project applies Planner and Grid while leaving the Plan entry intact");
        };
        if(phase=="startup-seed"){
            quickCatalog->setCurrentRow(2);
            auto *selected=quickCatalog->currentItem();
            need(selected,"catalog selection exists before changing profile defaults");
            bool visited=false;
            QTimer::singleShot(100,&w,[&]{
                auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if(!dialog || dialog->objectName()!="interface-preferences")return;
                auto *policy=dialog->findChild<QComboBox *>("preference-viewport/defaultPlacement");
                auto *layout=dialog->findChild<QComboBox *>("preference-catalog/defaultDensity");
                auto *buttons=dialog->findChild<QDialogButtonBox *>();
                if(!policy || !layout || !buttons || !buttons->button(QDialogButtonBox::Ok)){
                    dialog->reject();return;
                }
                policy->setCurrentIndex(policy->findData(QStringLiteral("planner")));
                layout->setCurrentIndex(layout->findData(QStringLiteral("grid")));
                visited=true;buttons->button(QDialogButtonBox::Ok)->click();
            });
            QTest::keyClick(&w,Qt::Key_Comma,Qt::ControlModifier);
            need(visited && userPreference("viewport/defaultPlacement").toString()=="planner" &&
                 userPreference("catalog/defaultDensity").toString()=="grid","ordinary Preferences persist both defaults");
            need(placementDefault->isChecked()==originalPlacement && gridActive()==originalGrid &&
                 quickCatalog->currentItem()==selected &&
                 w.document().data()==document && w.document().undo.index()==undo,
                 "saving defaults preserves active layout, catalog selection, model and Undo");
            return 0;
        }
        if(phase=="startup-check"){
            need(originalPlacement && w.document().plannerPlacement() && originalGrid,
                 "fresh process consumed Planner and Grid defaults");
            exerciseStartupConsumers();
            return 0;
        }
        if(phase=="defaults"){
            for(auto i=preferenceDefaults().begin();i!=preferenceDefaults().end();++i)need(userPreference(i.key()).toString()==i.value().toString(),qPrintable("factory default survives restart: "+i.key()));
            need(w.findChild<QAction *>("file-save")->shortcut()==QKeySequence::Save,"factory shortcut restored after restart");need(QSettings().value("catalog/manifests").toStringList().isEmpty()&&QFileInfo::exists(qEnvironmentVariable("KRIV_PREF_LIBRARY")),"reset removes registration without deleting library files");w.grab().save(out.filePath("factory-restarted.png"));return 0;
        }
        if(phase=="restart") {
            need(UiPreferences::instance().effectiveLanguage()=="ru"&&UiPreferences::instance().theme()=="graphite","language and theme survive process restart");
            need(displayUnitScale()==1000&&displayPrecision()==3&&userPreference("navigation/orbitSensitivity").toDouble()==1.7,"navigation and unit preferences survive restart");
            need(w.findChild<QAction *>("file-save")->shortcut()==QKeySequence("Ctrl+Alt+S"),"custom shortcut restored to real QAction");
            need(originalPlacement && w.document().plannerPlacement() && originalGrid,
                 "Planner and catalog Grid are active consumers after process restart");
        }
        bool visited=false;QString error;
        QTimer::singleShot(100,&w,[&]{
            auto *d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            try {
                need(d&&d->objectName()=="interface-preferences","Ctrl+Comma opens the native general preferences");visited=true;
                auto *categories=d->findChild<QListWidget *>("preferences-categories");auto *search=d->findChild<QLineEdit *>("preferences-search");auto *buttons=d->findChild<QDialogButtonBox *>();
                need(categories&&categories->count()==8&&search&&buttons,"full preferences categories and search available");
                auto select=[&](int index){QTest::mouseClick(categories->viewport(),Qt::LeftButton,{},categories->visualItemRect(categories->item(index)).center());QTest::qWait(90);};
                auto number=[&](const QString &key,double value){auto *field=d->findChild<QDoubleSpinBox *>("preference-"+key);need(field,"preference number exists");visible(field);field->setFocus();QTest::keyClick(field,Qt::Key_A,Qt::ControlModifier);QTest::keyClicks(field,QLocale().toString(value,'f',field->decimals()));QTest::keyClick(field,Qt::Key_Tab);need(std::abs(field->value()-value)<.001,"native numeric edit accepted");};
                auto combo=[&](const QString &key,int index){auto *field=d->findChild<QComboBox *>("preference-"+key);need(field,"preference choice exists");visible(field);field->setFocus();QTest::keyClick(field,Qt::Key_Home);for(int i=0;i<index;++i)QTest::keyClick(field,Qt::Key_Down);};
                d->grab().save(out.filePath("preferences-interface.png"));
                select(1);need(d->findChild<QDoubleSpinBox *>("preference-navigation/orbitSensitivity")->isVisible(),"navigation is a real visible preferences page");
                auto *content=d->findChild<QScrollArea *>("preferences-content");
                need(content,"preferences content area exists");
                const auto bounds=[d](QWidget *widget){return QRect(widget->mapTo(d,QPoint()),widget->size());};
                const auto field=bounds(search),rail=bounds(categories),page=bounds(content);
                need(field.left()==rail.left() && field.right()==page.right() &&
                     rail.top()==page.top() && rail.bottom()==page.bottom() &&
                     rail.top()>field.bottom()+1 && page.left()>rail.right()+1,
                     "Search, category rail and preferences page are aligned with clear gutters");
                const auto frame=d->grab().toImage();
                frame.save(out.filePath("preferences-navigation.png"));
                const auto pixel=[&frame](QPoint p){
                    const auto scale=frame.devicePixelRatio();
                    return frame.pixelColor(int((p.x()+0.5)*scale),int((p.y()+0.5)*scale));
                };
                const auto backdrop=pixel(rail.topLeft()-QPoint(0,1));
                for(const auto corner:{rail.topLeft(),rail.topRight(),rail.bottomLeft(),rail.bottomRight()})
                    need(pixel(corner)==backdrop,"inset category corners reveal the actual dialog background");
                auto row=[&](int i){return categories->visualItemRect(categories->item(i));};
                auto *viewport=categories->viewport();
                const auto grid=categories->gridSize();
                // A compact list must not let repainting Controls erase the bottom of Navigation.
                categories->setGridSize({viewport->width(),qMax(categories->iconSize().height(),categories->fontMetrics().height())+4});
                QTest::qWait(50);
                for(int i:{1,2,3})QTest::mouseMove(d->windowHandle(),viewport->mapTo(d,row(i).center()),25);
                QTest::qWait(50);
                need(row(1).height()==row(3).height() && row(1).bottom()<row(2).top() && row(3).bottom()<row(4).top(),
                     "selected and hovered preference categories fit their slots");
                d->grab().save(out.filePath("preferences-category-hover.png"));
                categories->setGridSize(grid);QTest::qWait(50);
                QTest::keyClick(categories,Qt::Key_Down);
                need(categories->currentRow()==2,"keyboard moves to Controls");
                QTest::keyClick(categories,Qt::Key_Up);
                need(categories->currentRow()==1 && viewport->rect().contains(row(1)),"keyboard returns to a visible Navigation row");
                d->grab().save(out.filePath("preferences-category-focus.png"));
                const auto zoom=QCoreApplication::translate("kriv::PreferencesDialog","Zoom sensitivity");search->setText(zoom);QTest::qWait(80);
                need(d->findChild<QDoubleSpinBox *>("preference-navigation/zoomSensitivity")->isVisible()&&!d->findChild<QDoubleSpinBox *>("preference-navigation/orbitSensitivity")->isVisible(),"search reveals matching settings across groups");d->grab().save(out.filePath("preferences-search.png"));search->setText("zzzz-no-settings");QTest::qWait(50);need(d->findChild<QLabel *>("preferences-no-results")->isVisible(),"search has an explicit empty state");search->clear();
                if(phase=="save") {
                    select(1);number("navigation/orbitSensitivity",2.0);QTest::mouseClick(d->findChild<QPushButton *>("preferences-reset-section"),Qt::LeftButton);need(d->findChild<QDoubleSpinBox *>("preference-navigation/orbitSensitivity")->value()==1,"reset section restores staged defaults");
                    number("navigation/orbitSensitivity",1.7);combo("navigation/orbitScheme",1);auto *invert=d->findChild<QCheckBox *>("preference-navigation/invertY");visible(invert);QTest::mouseClick(invert,Qt::LeftButton,{},QPoint(8,invert->height()/2));need(invert->isChecked(),"native inversion checkbox changes state");d->grab().save(out.filePath("preferences-navigation.png"));
                    select(3);combo("display/units",1);number("display/precision",3);number("snapping/furnitureStepMm",50);number("snapping/captureRadius",15);d->grab().save(out.filePath("preferences-units.png"));
                    select(4);number("recovery/idleMs",1000);
                    select(5);combo("viewport/defaultPlacement",1);
                    select(6);number("render/width",960);number("render/height",600);number("render/samples",32);number("render/threads",2);
                    auto *file=d->findChild<QLineEdit *>("preference-render/fileName");file->setText("review.png");d->grab().save(out.filePath("preferences-render.png"));
                    select(2);auto *save=d->findChild<QKeySequenceEdit *>("shortcut-file-save");need(save,"actual save action is remappable");visible(save);save->setFocus();QTest::keyClick(save,Qt::Key_S,Qt::ControlModifier|Qt::ShiftModifier);QTest::qWait(1100);
                    need(!buttons->button(QDialogButtonBox::Ok)->isEnabled(),"duplicate shortcut blocks saving");d->grab().save(out.filePath("preferences-conflict.png"));save->clear();save->setFocus();QTest::keyClick(save,Qt::Key_S,Qt::ControlModifier|Qt::AltModifier);QTest::qWait(1100);need(buttons->button(QDialogButtonBox::Ok)->isEnabled(),qPrintable(d->findChild<QLabel *>("preferences-status")->text()));
                    select(7);combo("catalog/defaultDensity",2);auto *libraries=d->findChild<QListWidget *>("preferences-libraries");
                    bool picked=false;QTimer::singleShot(120,d,[&]{if(auto *fileDialog=qobject_cast<QFileDialog *>(QApplication::activeModalWidget())){picked=true;auto *name=fileDialog->findChild<QLineEdit *>("fileNameEdit");if(name){name->setFocus();QTest::keyClick(name,Qt::Key_A,Qt::ControlModifier);QTest::keyClicks(name,qEnvironmentVariable("KRIV_PREF_LIBRARY"));}auto *box=fileDialog->findChild<QDialogButtonBox *>();if(box&&box->button(QDialogButtonBox::Open))QTest::mouseClick(box->button(QDialogButtonBox::Open),Qt::LeftButton);else QTest::keyClick(fileDialog,Qt::Key_Escape);}});
                    QTest::mouseClick(d->findChild<QPushButton *>("preferences-library-add"),Qt::LeftButton);need(picked&&libraries->count()==1,"native file picker registers a real public library");
                    select(0);auto *theme=d->findChild<QComboBox *>("interface-theme");theme->setCurrentIndex(theme->findData("graphite"));auto *language=d->findChild<QComboBox *>("interface-language");language->setCurrentIndex(language->findData("ru"));
                    QTest::mouseClick(buttons->button(QDialogButtonBox::Ok),Qt::LeftButton);
                } else {
                    // Inspect the Russian dialog at 200%, then exercise a full staged reset and Cancel.
                    select(3);d->grab().save(out.filePath("preferences-units.png"));select(6);d->grab().save(out.filePath("preferences-render.png"));
                    QTest::mouseClick(d->findChild<QPushButton *>("preferences-reset-all"),Qt::LeftButton);need(d->findChild<QDoubleSpinBox *>("preference-render/width")->value()==1280,"full reset changes staged controls");
                    QTest::mouseClick(buttons->button(QDialogButtonBox::Cancel),Qt::LeftButton);
                }
            }catch(const std::exception &e){error=QString::fromUtf8(e.what());if(d){d->grab().save(out.filePath("failure-dialog.png"));d->reject();}}
        });
        QTest::keyClick(&w,Qt::Key_Comma,Qt::ControlModifier);need(visited,"ordinary keyboard preferences entry handled");need(error.isEmpty(),qPrintable(error));
        need(w.document().data()==document&&w.document().undo.index()==undo,"general preferences do not edit scene or Undo");
        need(displayUnitScale()==1000&&displayPrecision()==3,"saved units apply without restart and Cancel preserves them");
        need(w.findChild<QAction *>("file-save")->shortcut()==QKeySequence("Ctrl+Alt+S"),"shortcut mapping is connected to actual save action");
        if(phase=="save") {
            need(userPreference("viewport/defaultPlacement").toString()=="planner" &&
                 userPreference("catalog/defaultDensity").toString()=="grid",
                 "default preferences saved through the native form");
            need(placementDefault->isChecked()==originalPlacement && gridActive()==originalGrid,
                 "saving startup defaults leaves the active workspace untouched");
            need(QSettings().value("catalog/manifests").toStringList().contains(qEnvironmentVariable("KRIV_PREF_LIBRARY")),"library registration persisted");
            auto *tree=w.findChild<QTreeWidget *>("scene-tree");QTreeWidgetItem *item=nullptr;const auto object=w.document().objects().first().toObject();for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString()==object.value("id").toString()){item=*it;break;}need(item,"existing object available for property units");tree->scrollToItem(item);QTest::qWait(40);QTest::mouseClick(tree->viewport(),Qt::LeftButton,{},tree->visualItemRect(item).center());
            auto *x=w.findChild<QDoubleSpinBox *>("item-transform-x");need(x&&std::abs(x->value()-object.value("x").toDouble()*1000)<.001,"property input displays selected millimetre units without rescaling the object");
            auto *placement=w.findChild<QAction *>("placement-policy");
            need(placement && !placement->isChecked(),"fresh workspace defaults to Free");
            const auto free=w.document().moved({.123,.234});
            need(std::abs(free.value("x").toDouble()-.123)<.0001,"free placement leaves coordinates unsnapped");
            placement->trigger();
            const auto snapped=w.document().moved({.123,.234});
            need(std::abs(snapped.value("x").toDouble()-.1)<.0001&&std::abs(snapped.value("z").toDouble()-.25)<.0001,"saved furniture grid changes existing placement controller");
            placement->trigger();
            need(w.document().data()==document && w.document().undo.index()==undo,"switching policy leaves scene and history intact");
            auto *material=w.findChild<QAction *>("view-material");material->trigger();QTest::qWait(200);
            const auto camera=w.viewport()->cameraPosition();const auto point=w.viewport()->rect().center();QTest::mousePress(w.viewport(),Qt::MiddleButton,{},point);QTest::mouseMove(w.viewport(),point+QPoint(25,15));QTest::mouseRelease(w.viewport(),Qt::MiddleButton,{},point+QPoint(25,15));QTest::qWait(150);need((w.viewport()->cameraPosition()-camera).length()>.01,"configured middle-button orbit moves the actual camera");
            const auto before=w.viewport()->cameraPosition();QWheelEvent wheel(point,w.viewport()->mapToGlobal(point),QPoint(),QPoint(0,120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(w.viewport(),&wheel);QTest::qWait(100);need((w.viewport()->cameraPosition()-before).length()>.01,"wheel zoom remains connected to actual camera");
            w.enableRecovery();need(w.findChild<QTimer *>("recovery-timer")&&w.findChild<QTimer *>("recovery-timer")->interval()==1000,"recovery idle preference configures the real timer");
            w.findChild<QAction *>("final-render")->trigger();auto *render=w.findChild<FinalRenderDialog *>("final-render-dialog");need(render&&render->findChild<QSpinBox *>("render-width")->value()==960&&render->findChild<QSpinBox *>("render-height")->value()==600&&render->findChild<QSpinBox *>("render-samples")->value()==32,"saved render defaults populate the real PNG dialog");need(render->findChild<QLineEdit *>("render-output")->text().endsWith("review.png"),"PNG file-name default connected");render->grab().save(out.filePath("configured-png.png"));render->reject();
        } else {
            need(userPreference("render/width").toInt()==960&&UiPreferences::instance().theme()=="graphite","Cancel rolls back reset and palette preview");
            exerciseStartupConsumers();
            // Re-activate the editor after modal palette/style preview before keyboard input.
            w.activateWindow();w.raise();need(QTest::qWaitForWindowActive(&w,1500),"editor active again after Cancel");
            bool resetVisited=false;
            // Second ordinary entry commits factory defaults, checked in the next process.
            QTimer::singleShot(100,&w,[&]{if(auto *d=qobject_cast<QDialog *>(QApplication::activeModalWidget())){resetVisited=true;QTest::mouseClick(d->findChild<QPushButton *>("preferences-reset-all"),Qt::LeftButton);QTest::mouseClick(d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok),Qt::LeftButton);}});
            QTest::keyClick(&w,Qt::Key_Comma,Qt::ControlModifier);QTest::qWait(150);need(resetVisited,"second ordinary preferences entry handled");need(displayUnitScale()==1&&userPreference("render/width").toInt()==1280,"confirmed factory reset applies real defaults");
        }
        w.grab().save(out.filePath("actual-editor.png"));QFile f(out.filePath("result.json"));if(f.open(QIODevice::WriteOnly))f.write(QJsonDocument(QJsonObject{{"passed",true},{"phase",phase},{"dpr",w.devicePixelRatioF()},{"privateDataUsed",false}}).toJson());return 0;
    }catch(const std::exception &e){qCritical().noquote()<<e.what();w.grab().save(out.filePath("failure.png"));return 1;}
}
}

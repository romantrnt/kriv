#include "window.hpp"
#include "plan.hpp"
#include "viewport.hpp"
#include "final_render.hpp"
#include "KoTriangleColorSelector.h"
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QLineEdit>
#include <QLabel>
#include <QMenu>
#include <QComboBox>
#include <QTimer>
#include <QPushButton>
#include <QScreen>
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
#include <stdexcept>
namespace kriv {
int runPreferencesSmoke(Window &,const QString &);
int runPublicQualityFrame(Window &,const QString &);
int runDirectLightSmoke(Window &,const QString &);
int runWorkspaceSmoke(Window &window,const QString &directory) {
    auto require=[](bool ok,const char *message){if(!ok)throw std::runtime_error(message);qInfo().noquote()<<"PASS"<<message;};
    auto wait=[](const std::function<bool()> &fn,int ms){QElapsedTimer t;t.start();while(!fn()&&t.elapsed()<ms)QTest::qWait(20);return fn();};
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
        auto click=[&](const char *id){auto *a=window.findChild<QAction *>(id);require(a,"existing action found");for(auto *b:window.findChildren<QToolButton *>())if(b->defaultAction()==a&&b->isVisible()){for(auto *p=b->parentWidget();p;p=p->parentWidget())if(auto *scroll=qobject_cast<QScrollArea *>(p))scroll->ensureWidgetVisible(b);QTest::qWait(60);require(b->visibleRegion().contains(b->rect().center()),"tool remains reachable by scrolling");QTest::mouseClick(b,Qt::LeftButton);QTest::qWait(100);return;}throw std::runtime_error("Action has no reachable visible tool button");};
        auto *tabs=window.findChild<QTabBar *>("workspace-tabs");require(tabs,"workspace tabs are native Qt controls");
        frame("01-planning.png");
        auto *search=window.findChild<QLineEdit *>("catalog-search");require(search,"library search remains available");
        const auto original=window.document().data();search->setFocus();QTest::keyClicks(search,"dvpq12345");
        require(search->text()=="dvpq12345"&&window.viewMode()==ViewMode::Plan&&window.document().data()==original,"plain typing does not fire canvas shortcuts");search->clear();QTest::qWait(100);
        auto *catalog=window.findChild<QListWidget *>("catalog-list");
        auto *details=window.findChild<QLabel *>("catalog-details");
        require(catalog&&details&&catalog->count()>0,"catalogue preview controls available");
        const auto catalogueUndo=window.document().undo.index();
        QTest::mouseClick(catalog->viewport(),Qt::LeftButton,{},catalog->visualItemRect(catalog->item(0)).center());QTest::qWait(80);
        require(details->text().section('(',0,0).count(QChar(0x00d7))==2&&details->text().contains(QLocale().toString(::kriv::catalog().first().height,'f',2)),"builtin preview shows width, depth and height before placement");
        require(window.document().data()==original&&window.document().undo.index()==catalogueUndo,"preview does not change scene or Undo");
        qInfo()<<"catalogue geometry"<<catalog->size()<<"viewport"<<catalog->viewport()->size()<<"row"<<catalog->sizeHintForRow(0)<<"minimum"<<catalog->minimumSize()<<"hint"<<catalog->minimumSizeHint()<<"parent"<<catalog->parentWidget()->size();
        require(catalog->viewport()->height()>=catalog->sizeHintForRow(0)*4,"catalogue has at least four visible item rows");
        if(catalog->count()>16) {
            auto *external=catalog->item(catalog->count()-1);catalog->scrollToItem(external);QTest::qWait(80);
            QTest::mouseClick(catalog->viewport(),Qt::LeftButton,{},catalog->visualItemRect(external).center());QTest::qWait(350);
            require(details->text().section('(',0,0).count(QChar(0x00d7))==2,"external public GLB keeps all three measured dimensions");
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
        const auto selection=window.document().selection();QTest::mouseClick(tabs,Qt::LeftButton,{},tabs->tabRect(2).center());
        require(window.document().selection()==selection&&window.viewMode()==ViewMode::MaterialPreview,"materials preserves document and selection");
        auto *tint=window.findChild<QLineEdit *>("furniture-tint");require(tint&&tint->isVisible(),"selected material control is visible");
        tint->setFocus();QTest::keyClick(tint,Qt::Key_A,Qt::ControlModifier);QTest::keyClicks(tint,"#b8a58b");QTest::keyClick(tint,Qt::Key_Return);QTest::qWait(200);
        require(window.document().selectedObject().value("furnitureFinish").toObject().value("tint")=="#b8a58b","native material input updates the selected object");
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
        auto *sceneSearch=window.findChild<QLineEdit *>("scene-search");require(sceneSearch,"native scene filter is available");sceneSearch->setText(object.value("name").toString());QTest::qWait(80);frame("03-scene-search.png");sceneSearch->clear();
        auto *shading=window.findChild<QToolButton *>("viewport-shading-settings");require(shading&&shading->isVisible()&&shading->visibleRegion().contains(shading->rect().center()),"shading settings reachable in editor header");
        bool popupChecked=false;
        QTimer::singleShot(120,[&]{auto *menu=shading->menu();popupChecked=menu&&menu->isVisible()&&menu->findChild<QComboBox *>("shading-lighting");if(menu){menu->grab().save(out.filePath("shading-popup.png"));menu->close();}});
        QTest::mouseClick(shading,Qt::LeftButton);QTest::qWait(180);require(popupChecked,"real shading popover exposes lighting controller");
        auto *palette=window.findChild<QAction *>("open-wall-palette");require(palette&&!palette->isEnabled(),"radial palette unavailable outside painting");
        click("paint-wall-side");click("open-wall-palette");
        auto *popup=window.viewport()->findChild<QWidget *>("wall-palette");require(popup&&popup->isVisible(),"native circular palette opens in active wall paint");
        auto *selector=popup->findChild<KoTriangleColorSelector *>("wall-colour-triangle");require(selector,"real LGPL Krita selector is instantiated");
        require(popup->grab().save(out.filePath("radial-palette.png")),"radial palette actual frame captured");QTest::keyClick(popup,Qt::Key_Escape);click("paint-wall-side");
        require(window.savePath(out.filePath("edited-public-example.kriv")),"edited public example saved separately");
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

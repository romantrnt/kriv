#include "ui_smoke.hpp"
#include "window.hpp"
#include "ui_preferences.hpp"
#include "cad.hpp"
#include "area_zones.hpp"
#include <QApplication>
#include <QAction>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSet>
#include <QTest>
#include <QTimer>
#include <QTreeWidget>

namespace kriv {
int runInterfaceSmoke(Window &window,const QString &directory) {
    if(!QDir().mkpath(directory))return 2;
    const QDir out(directory);
    const bool russian=UiPreferences::instance().effectiveLanguage()=="ru";
    int failures=0;
    QJsonArray checks;
    auto check=[&](bool ok,const char *name){qInfo().noquote()<<(ok?"PASS":"FAIL")<<name;checks.append(QJsonObject{{"name",name},{"passed",ok}});if(!ok)++failures;};
    auto frame=[&](const QString &name){QTest::qWait(160);check(window.grab().save(out.filePath(name+".png")),"real QWidget frame saved");};
    check(UiPreferences::instance().translationsLoaded(),"embedded Qt translation catalog loaded");
    const auto model=QJsonDocument(window.document().room()).toJson(QJsonDocument::Compact);
    if(russian)window.resize(QSize(820,600).boundedTo(window.screen()->availableGeometry().size()-QSize(24,80)));
    QTest::qWait(160);
    auto *library=window.libraryDock();auto *properties=window.propertiesDock();
    auto *tree=window.findChild<QDockWidget *>("outliner");
    check(library->isVisible()&&properties->isVisible()&&tree->isVisible(),"library, properties and scene tree visible on ordinary startup");
    for(auto *dock:{library,properties,tree}) {
        const QRect bounds(dock->mapTo(&window,QPoint()),dock->size());
        check(window.rect().contains(bounds)&&bounds.width()>120,"native dock inside the available window");
    }
    auto *fileMenu=window.menuBar()->actions().first()->menu();
    check(fileMenu->title()==(russian?QString::fromUtf8("&Файл"):QStringLiteral("&File")),"menu language applied before window construction");
    if(russian) {
        check(library->windowTitle()==QCoreApplication::translate("kriv::Window","Library")&&properties->windowTitle()==QString::fromUtf8("Свойства")&&tree->windowTitle()==QCoreApplication::translate("kriv::Window","Scene"),"Russian dock names");
        check(QCoreApplication::translate("kriv::Window","%n object(s)",nullptr,1)==QString::fromUtf8("1 объект")&&QCoreApplication::translate("kriv::Window","%n object(s)",nullptr,2)==QString::fromUtf8("2 объекта")&&QCoreApplication::translate("kriv::Window","%n object(s)",nullptr,5)==QString::fromUtf8("5 объектов"),"Russian Qt numerus forms");
        for(const auto &value:window.document().objects()) {
            const auto item=value.toObject();if(isCad(item)){window.document().select(item.value("id").toString());break;}
        }
    }
    auto *metrics=window.findChild<QLabel *>("finished-area-metrics");
    check(metrics && metrics->text().startsWith(areazones::description(areazones::report(window.document().room()))),"translated finished-floor report is retained in room properties");
    check(QCoreApplication::translate("kriv::AreaZones","Finished floor: %1 m²")==QString::fromUtf8(russian?"Чистовая площадь: %1 м²":"Finished floor: %1 m²"),"area report uses the active embedded translation");
    frame(russian?"ru-graphite-narrow":"en-system");
    fileMenu->popup(window.menuBar()->mapToGlobal(QPoint(0,window.menuBar()->height())));
    QTest::qWait(80);check(fileMenu->isVisible(),"real native menu popup");
    check(fileMenu->grab().save(out.filePath(russian?"menu-ru.png":"menu-en.png")),"menu frame saved");
    QTest::keyClick(fileMenu,Qt::Key_Escape);
    fileMenu->close();
    window.activateWindow();
    window.raise();
    check(QTest::qWaitForWindowActive(&window,1000),"application window active for native shortcuts");
    const auto original=UiPreferences::instance().theme();
    bool dialogVisited=false;
    QTimer::singleShot(100,&window,[&] {
        auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if(!dialog){check(false,"preferences opened through keyboard");return;}
        dialogVisited=true;
        auto *theme=dialog->findChild<QComboBox *>("interface-theme");
        auto *language=dialog->findChild<QComboBox *>("interface-language");
        check(theme&&language,"native preferences controls");
        if(!theme||!language){dialog->reject();return;}
        theme->setFocus();QTest::keyClick(theme,russian?Qt::Key_Home:Qt::Key_End);QTest::qWait(100);
        check(UiPreferences::instance().theme()==(russian?"system":"graphite"),"theme preview changed immediately");
        check(QApplication::focusWidget()==theme,"theme preview keeps keyboard focus");
        QSet<QWidget *> focus;
        for(int i=0;i<8;++i){QTest::keyClick(dialog,Qt::Key_Tab);focus.insert(QApplication::focusWidget());}
        check(focus.size()>=4&&!focus.contains(nullptr),"Tab traverses native preferences without a trap");
        theme->setFocus();QTest::keyClick(theme,Qt::Key_Down,Qt::AltModifier);QTest::qWait(40);
        auto *popup=QApplication::activePopupWidget();check(popup!=nullptr,"native theme popup opens by keyboard");
        if(popup)QTest::keyClick(popup,Qt::Key_Escape);
        check(dialog->isVisible(),"Escape closes the popup before the dialog");
        if(!russian){language->setFocus();QTest::keyClick(language,Qt::Key_End);}
        QTest::qWait(80);check(dialog->grab().save(out.filePath(russian?"preferences-ru.png":"preferences-en.png")),"preferences frame saved");
        if(russian)QTest::keyClick(dialog,Qt::Key_Escape);
        else QTest::mouseClick(dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok),Qt::LeftButton);
    });
    QTest::keyClick(&window,Qt::Key_Comma,Qt::ControlModifier);
    check(dialogVisited,"preferences accessible through Ctrl+Comma");
    if(russian)check(UiPreferences::instance().theme()==original,"Cancel restores the original palette");
    QSettings settings;settings.sync();
    check(settings.value("interface/theme")==QStringLiteral("graphite")&&settings.value("interface/language")==QStringLiteral("ru"),"saved interface choice retained");
    check(QJsonDocument(window.document().room()).toJson(QJsonDocument::Compact)==model&&!window.document().dirty(),"appearance and language do not modify the document");
    QJsonObject result{{"passed",failures==0},{"checks",checks},{"language",russian?"ru":"en"},{"theme",UiPreferences::instance().theme()},{"devicePixelRatio",window.devicePixelRatioF()},{"windowWidth",window.width()},{"windowHeight",window.height()},{"scope","Actual Qt Widgets application, synthetic public example, private compositor. Windows runtime not tested."}};
    QFile report(out.filePath("result.json"));if(report.open(QIODevice::WriteOnly))report.write(QJsonDocument(result).toJson());
    return failures?1:0;
}
}

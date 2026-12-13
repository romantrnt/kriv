#include "ui_preferences.hpp"
#include <QApplication>
#include <QDBusInterface>
#include <QLabel>
#include <QSettings>
#include <QStyleHints>
#include <QTest>
#include <QTimer>
#include <QVBoxLayout>

// This target links the actual application preferences and stylesheet only.
namespace kriv { void showGeneralPreferences(UiPreferences &,QWidget *) {} }
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    if(argc!=4 || qEnvironmentVariableIsEmpty("XDG_CONFIG_HOME"))return 2;
    app.setOrganizationName("kriv-qa");
    app.setApplicationName("theme-test");
    const auto initial=QString::fromUtf8(argv[1]).toInt();
    const bool rawDark=QString::fromUtf8(argv[2])=="dark";
    const auto override=QString::fromUtf8(argv[3]);
    QPalette raw(app.palette());
    raw.setColor(QPalette::Window,rawDark?QColor("#141a22"):QColor("#eeeeee"));
    raw.setColor(QPalette::WindowText,rawDark?Qt::white:Qt::black);
    app.setPalette(raw);
    QSettings settings;
    if(!override.isEmpty())settings.setValue("interface/theme",override);
    kriv::UiPreferences prefs(app);
    auto exercise=[&]() -> int {
    QWidget view;
    auto *layout=new QVBoxLayout(&view);
    layout->addWidget(new QLabel("Room   3.80 m × 2.80 m",&view));
    view.show();
    qInfo()<<"portal slot"<<prefs.metaObject()->indexOfSlot("settingChanged(QString,QString,QDBusVariant)");
    auto observe=[&](bool dark,const char *event) {
        for(int i=0;i<30 && (prefs.effectiveTheme()=="graphite")!=dark;++i)QTest::qWait(20);
        QTest::qWait(80);
        const auto palette=view.palette();
        const auto bg=palette.color(QPalette::Window);
        const auto fg=palette.color(QPalette::WindowText);
        qInfo()<<event<<qVersion()<<prefs.theme()<<prefs.effectiveTheme()<<bg.name()<<fg.name();
        if(prefs.effectiveTheme()!=(dark?"graphite":"light") ||
           (dark && (bg!=QColor("#2c2c2c") || app.styleSheet().isEmpty())) ||
           (!dark && !app.styleSheet().isEmpty()) ||
           (dark ? fg.lightness()-bg.lightness() : bg.lightness()-fg.lightness())<100)
            qFatal("Wrong effective theme");
    };
    auto change=[&](uint value) {
        QDBusInterface fixture("org.freedesktop.portal.Desktop","/org/freedesktop/portal/desktop",
                               "org.kriv.AppearanceFixture");
        qInfo()<<"Request scheme"<<value;
        if(fixture.call("Set",value).type()!=QDBusMessage::ReplyMessage)qFatal("Fixture unavailable");
    };
    const bool pinned=override=="graphite" || override=="light";
    const bool dark=pinned?override=="graphite":initial?initial==1:rawDark;
    observe(dark,"start");
    if(override.isEmpty() && (prefs.theme()!="system" || settings.contains("interface/theme")))return 3;
    change(dark?2:1);
    observe(pinned?dark:!dark,"changed");
    if(!prefs.save("light","en"))return 4;
    change(1);observe(false,"manual light");
    if(!prefs.save("graphite","en"))return 5;
    change(2);observe(true,"manual graphite");
    if(settings.value("interface/theme")!="graphite")return 6;
    prefs.applyTheme("system");observe(false,"system preview");
    change(1);observe(true,"system live");
    change(0);
#if QT_VERSION >= QT_VERSION_CHECK(6,5,0)
    const auto hint=app.styleHints()->colorScheme();
    observe(hint==Qt::ColorScheme::Unknown?rawDark:hint==Qt::ColorScheme::Dark,"no preference");
#else
    observe(rawDark,"no preference");
#endif
    return 0;
    };
    app.setQuitOnLastWindowClosed(false);
    QTimer::singleShot(0,&app,[&]{app.exit(exercise());});
    return app.exec();
}

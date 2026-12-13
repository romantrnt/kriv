#include "ui_preferences.hpp"
#include <QApplication>
#include <QCoreApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFormLayout>
#include <QFile>
#include <QLabel>
#include <QMessageBox>
#include <QLibraryInfo>
#include <QLocale>
#include <QPushButton>
#include <QSettings>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <QTimer>
#include <QVBoxLayout>

namespace kriv {
namespace {
UiPreferences *preferences=nullptr;
QString validTheme(const QString &value) { return value=="graphite"?value:"system"; }
QString validLanguage(const QString &value) { return value=="ru"||value=="en"?value:"system"; }
QPalette graphite() {
    QPalette p;
    p.setColor(QPalette::Window,QColor("#2c2c2c"));
    p.setColor(QPalette::WindowText,QColor("#e8e8e8"));
    p.setColor(QPalette::Base,QColor("#242424"));
    p.setColor(QPalette::AlternateBase,QColor("#303030"));
    p.setColor(QPalette::Text,QColor("#e8e8e8"));
    p.setColor(QPalette::Button,QColor("#383838"));
    p.setColor(QPalette::ButtonText,QColor("#e8e8e8"));
    p.setColor(QPalette::ToolTipBase,QColor("#e8e8e8"));
    p.setColor(QPalette::ToolTipText,QColor("#242424"));
    p.setColor(QPalette::Highlight,QColor("#515151"));
    p.setColor(QPalette::HighlightedText,QColor("#ffffff"));
    p.setColor(QPalette::PlaceholderText,QColor("#aaaaaa"));
    p.setColor(QPalette::Light,QColor("#606060"));
    p.setColor(QPalette::Midlight,QColor("#444444"));
    p.setColor(QPalette::Mid,QColor("#606060"));
    p.setColor(QPalette::Dark,QColor("#222222"));
    p.setColor(QPalette::Shadow,QColor("#181818"));
    p.setColor(QPalette::Link,QColor("#d0d0d0"));
    p.setColor(QPalette::LinkVisited,QColor("#b5b5b5"));
    for (const auto role : {QPalette::WindowText,QPalette::Text,QPalette::ButtonText})
        p.setColor(QPalette::Disabled,role,QColor("#929292"));
    p.setColor(QPalette::Disabled,QPalette::Highlight,QColor("#454545"));
    p.setColor(QPalette::Disabled,QPalette::HighlightedText,QColor("#cccccc"));
    return p;
}
}
UiPreferences &UiPreferences::instance() { return *preferences; }
UiPreferences::UiPreferences(QApplication &application):QObject(&application),m_application(application),
    m_systemStyle(application.style()->objectName()) {
    preferences=this;
    QSettings settings;
    m_theme=validTheme(settings.value("interface/theme","system").toString());
    m_language=validLanguage(settings.value("interface/language","system").toString());
    const auto language=effectiveLanguage();
    QLocale::setDefault(QLocale(language));
    m_translationsLoaded=m_translation.load(":/i18n/kriv_"+language+".qm");
    if(m_translationsLoaded)application.installTranslator(&m_translation);
    if(language=="ru"&&(m_qtTranslation.load("qtbase_ru",QCoreApplication::applicationDirPath()+"/translations")||m_qtTranslation.load("qtbase_ru",QLibraryInfo::path(QLibraryInfo::TranslationsPath))))
        application.installTranslator(&m_qtTranslation);
    applyTheme(m_theme);
#if QT_VERSION >= QT_VERSION_CHECK(6,5,0)
    connect(application.styleHints(),&QStyleHints::colorSchemeChanged,this,[this] {
        if(m_applying)return;
        if(m_theme=="graphite")QTimer::singleShot(0,this,[this]{applyTheme(m_theme);});
    });
#endif
}
QString UiPreferences::effectiveLanguage() const {
    if(m_language!="system")return m_language;
    return QLocale::system().language()==QLocale::Russian?QStringLiteral("ru"):QStringLiteral("en");
}
void UiPreferences::applyTheme(const QString &value) {
    if(m_applying)return;
    m_applying=true;
    m_theme=validTheme(value);
    const auto style=m_theme=="graphite"?QStringLiteral("Fusion"):m_systemStyle;
    if(m_application.style()->objectName().compare(style,Qt::CaseInsensitive)!=0)
        if(auto *native=QStyleFactory::create(style))m_application.setStyle(native);
#if QT_VERSION >= QT_VERSION_CHECK(6,8,0)
    m_application.styleHints()->setColorScheme(m_theme=="graphite"?Qt::ColorScheme::Dark:Qt::ColorScheme::Unknown);
#endif
    QPalette system;
    system.setResolveMask(0); // No application roles: keep following the platform palette.
    m_application.setPalette(m_theme=="graphite"?graphite():system);
    if(m_theme=="graphite") {
        QFile flat(":/interface/graphite.qss");
        if(flat.open(QIODevice::ReadOnly))m_application.setStyleSheet(QString::fromUtf8(flat.readAll()));
    } else m_application.setStyleSheet({});
    m_applying=false;
}
bool UiPreferences::save(const QString &theme,const QString &language) {
    QSettings settings;
    settings.setValue("interface/theme",validTheme(theme));
    settings.setValue("interface/language",validLanguage(language));
    settings.sync();
    if(settings.status()!=QSettings::NoError)return false;
    m_language=validLanguage(language);
    applyTheme(theme);
    // The existing hand-written panels have no retranslateUi(). Apply language on
    // the next normal launch rather than rebuilding a live editor/document.
    emit changed();
    return true;
}
void showGeneralPreferences(UiPreferences &,QWidget *);
void UiPreferences::showDialog(QWidget *parent) {showGeneralPreferences(*this,parent);}
}

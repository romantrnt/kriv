#include "editor_colors.hpp"
#include "ui_preferences.hpp"
#include <QApplication>
#include <QCoreApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QMenu>
#include <QRegion>
#include "editor_shapes.hpp"
#include <QDockWidget>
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
#if defined(Q_OS_LINUX)
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDBusServiceWatcher>
#endif
#include <QTimer>
#include <QVBoxLayout>

namespace kriv {
namespace {
UiPreferences *preferences=nullptr;
QString validTheme(const QString &value) { return value=="graphite" || value=="light"?value:"system"; }
QString validLanguage(const QString &value) { return value=="ru"||value=="en"?value:"system"; }
bool prefersDark(const QPalette &palette) {
    return palette.color(QPalette::Active,QPalette::Window).lightness() <
           palette.color(QPalette::Active,QPalette::WindowText).lightness();
}
QPalette light(const QPalette &native) {
    // Keep native surface and text roles when the desktop is light. Avoid a
    // competing blue selection on the shelf, the outliner and library tiles.
    auto neutral=[](QPalette p) {
        p.setColor(QPalette::Highlight,QColor("#b5b5b5"));
        p.setColor(QPalette::HighlightedText,QColor(editor::desktop));
#if QT_VERSION >= QT_VERSION_CHECK(6,6,0)
        p.setColor(QPalette::Accent,QColor("#666666"));
#endif
        p.setColor(QPalette::Disabled,QPalette::Highlight,QColor("#dcdcdc"));
        p.setColor(QPalette::Disabled,QPalette::HighlightedText,QColor("#656565"));
        return p;
    };
    if(!prefersDark(native))return neutral(native);
    // Explicit Light must remain legible even on an entirely dark desktop.
    QPalette p(QColor("#ededed"));
    for(auto role:{QPalette::WindowText,QPalette::Text,QPalette::ButtonText})
        p.setColor(role,QColor("#232323"));
    p.setColor(QPalette::Base,Qt::white);
    p.setColor(QPalette::AlternateBase,QColor("#f4f4f4"));
    p.setColor(QPalette::ToolTipBase,QColor("#ffffff"));
    p.setColor(QPalette::ToolTipText,QColor("#232323"));
    p.setColor(QPalette::PlaceholderText,QColor("#686868"));
    for(auto role:{QPalette::WindowText,QPalette::Text,QPalette::ButtonText})
        p.setColor(QPalette::Disabled,role,QColor("#858585"));
    return neutral(p);
}
QPalette graphite() {
    QPalette p;
    p.setColor(QPalette::Window,QColor("#2c2c2c"));
    p.setColor(QPalette::WindowText,QColor(editor::ink));
    p.setColor(QPalette::Base,QColor("#242424"));
    p.setColor(QPalette::AlternateBase,QColor("#303030"));
    p.setColor(QPalette::Text,QColor(editor::ink));
    p.setColor(QPalette::Button,QColor("#383838"));
    p.setColor(QPalette::ButtonText,QColor(editor::ink));
    p.setColor(QPalette::ToolTipBase,QColor(editor::ink));
    p.setColor(QPalette::ToolTipText,QColor("#242424"));
    p.setColor(QPalette::Highlight,QColor(editor::highlight));
#if QT_VERSION >= QT_VERSION_CHECK(6,6,0)
    p.setColor(QPalette::Accent,QColor("#a0a0a0"));
#endif
    p.setColor(QPalette::HighlightedText,QColor("#ffffff"));
    p.setColor(QPalette::PlaceholderText,QColor("#aaaaaa"));
    p.setColor(QPalette::Light,QColor("#606060"));
    p.setColor(QPalette::Midlight,QColor("#444444"));
    p.setColor(QPalette::Mid,QColor("#606060"));
    p.setColor(QPalette::Dark,QColor("#222222"));
    p.setColor(QPalette::Shadow,QColor(editor::desktop));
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
    m_systemPalette(application.palette()),m_systemStyle(application.style()->objectName()) {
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
#if defined(Q_OS_LINUX)
    const auto service=QStringLiteral("org.freedesktop.portal.Desktop");
    auto bus=QDBusConnection::sessionBus();
    if(bus.isConnected()) {
        if(!bus.connect(service,"/org/freedesktop/portal/desktop","org.freedesktop.portal.Settings",
                    "SettingChanged",this,SLOT(portalChange(QDBusMessage))))
            qWarning("Could not subscribe to desktop appearance changes");
        auto *watch=new QDBusServiceWatcher(service,bus,QDBusServiceWatcher::WatchForOwnerChange,this);
        connect(watch,&QDBusServiceWatcher::serviceOwnerChanged,this,[this](const QString &,const QString &,const QString &owner) {
            m_portalScheme=0;
            if(!owner.isEmpty())readPortal();
            scheduleRefresh();
        });
        readPortal();
    }
#endif
    applyTheme(m_theme);
    application.installEventFilter(this);
#if QT_VERSION >= QT_VERSION_CHECK(6,5,0)
    connect(application.styleHints(),&QStyleHints::colorSchemeChanged,this,[this] {
        // Qt delivers the signal before it finishes updating platform roles.
        scheduleRefresh();
    });
#endif
}
#if defined(Q_OS_LINUX)
void UiPreferences::readPortal() {
    auto request=QDBusMessage::createMethodCall("org.freedesktop.portal.Desktop",
        "/org/freedesktop/portal/desktop","org.freedesktop.portal.Settings","Read");
    request<<QStringLiteral("org.freedesktop.appearance")<<QStringLiteral("color-scheme");
    const auto reply=QDBusConnection::sessionBus().call(request,QDBus::Block,250);
    if(reply.type()==QDBusMessage::ReplyMessage && !reply.arguments().isEmpty())
        updateScheme(reply.arguments().first());
}
void UiPreferences::portalChange(const QDBusMessage &message) {
    const auto args=message.arguments();
    if(args.size()!=3 || args.at(0).toString()!="org.freedesktop.appearance" ||
       args.at(1).toString()!="color-scheme")return;
    updateScheme(args.at(2));
}
void UiPreferences::updateScheme(QVariant unwrapped) {
    // Read can return a nested variant, SettingChanged a single variant.
    while(unwrapped.userType()==qMetaTypeId<QDBusVariant>())
        unwrapped=unwrapped.value<QDBusVariant>().variant();
    const auto scheme=unwrapped.toUInt();
    m_portalScheme=scheme==1 || scheme==2?int(scheme):0;
    if(m_theme=="system")scheduleRefresh();
}
#endif
QString UiPreferences::effectiveTheme() const {
    if(m_theme!="system")return m_theme;
#if defined(Q_OS_LINUX)
    if(m_portalScheme)return m_portalScheme==1?"graphite":"light";
#endif
#if QT_VERSION >= QT_VERSION_CHECK(6,5,0)
    const auto hint=m_application.styleHints()->colorScheme();
    if(hint!=Qt::ColorScheme::Unknown)return hint==Qt::ColorScheme::Dark?"graphite":"light";
#endif
    return prefersDark(m_systemPalette)?"graphite":"light";
}
void UiPreferences::scheduleRefresh() {
    if(m_applying || m_refreshPending)return;
    m_refreshPending=true;
    QTimer::singleShot(0,this,[this]{
        m_refreshPending=false;
        applyTheme(m_theme);
    });
}
bool UiPreferences::eventFilter(QObject *object,QEvent *event) {
    // Match Qt's actual dropdown window, not the closed combo box, its
    // item view or a custom delegate. This includes condensed headers,
    // object properties and value pickers inside a QWidgetAction.
    const auto popup=[](QObject *candidate)->QWidget *{
        auto *widget=qobject_cast<QWidget *>(candidate);
        if(!widget || !widget->isWindow())return nullptr;
        if(qobject_cast<QMenu *>(widget))return widget;
        if(widget->windowType()==Qt::Popup && qobject_cast<QComboBox *>(widget->parentWidget()))
            return widget;
        return nullptr;
    };
    // Wayland masks define input, not the surface's alpha. Ask for an
    // alpha channel before the first native handle exists; QSS can then
    // expose the scene at the curve instead of an opaque rectangular
    // backing. Keep an integer window shape on non-composited X11.
    if(event->type()==QEvent::Polish && QGuiApplication::platformName()!="xcb") {
        if(auto *menu=popup(object))
            menu->setAttribute(Qt::WA_TranslucentBackground);
    }
    // The native popup surface can remain rectangular underneath styled
    // contents. Clip only widget menus and embedded dock frames. Floating
    // docks retain their platform-managed resize border and window shape.
    if(event->type()==QEvent::Show || event->type()==QEvent::Resize) {
        auto *menu=popup(object);
        auto *dock=qobject_cast<QDockWidget *>(object);
        // EditorEdge owns clipping for its host including fractional DPI.
        // Don't install a competing integer mask on the same resize event.
        if(menu || (dock && !dock->findChild<QWidget *>("editor-edge",Qt::FindDirectChildrenOnly))) {
            QWidget *widget=menu?menu:dock;
            if(dock && dock->isFloating()) {
                if(!dock->mask().isEmpty())dock->clearMask();
            } else if(widget->width()>20 && widget->height()>20) {
                const int r=menu?editor::menuRadius:6;
                const auto shape=editor::popupShape(widget->size(),r);
                if(widget->mask()!=shape)widget->setMask(shape);
            }
        }
    }
    if(!m_applying && object==&m_application && event->type()==QEvent::ApplicationPaletteChange) {
        const auto incoming=m_application.palette();
        if(incoming!=m_installedPalette) {
            m_systemPalette=incoming;
            scheduleRefresh();
        }
    }
    return false;
}
QString UiPreferences::effectiveLanguage() const {
    if(m_language!="system")return m_language;
    return QLocale::system().language()==QLocale::Russian?QStringLiteral("ru"):QStringLiteral("en");
}
void UiPreferences::applyTheme(const QString &value) {
    if(m_applying)return;
    m_applying=true;
    m_theme=validTheme(value);
    const bool dark=effectiveTheme()=="graphite";
    const auto style=dark || prefersDark(m_systemPalette)?QStringLiteral("Fusion"):m_systemStyle;
    if(m_currentStyle.compare(style,Qt::CaseInsensitive)!=0) {
        if(auto *native=QStyleFactory::create(style)) {
            m_application.setStyle(native);
            m_currentStyle=style;
        }
    }
    // Never override QStyleHints. It must continue reporting the desktop scheme.
    m_application.setPalette(dark?graphite():light(m_systemPalette));
    auto sheet=[](const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly)?QString::fromUtf8(file.readAll()):QString();
    };
    auto rules=dark?sheet(":/interface/graphite.qss"):QString();
    rules+=editor::style(sheet(":/interface/dropdowns.qss"),dark);
    if(m_application.styleSheet()!=rules)m_application.setStyleSheet(rules);
    m_installedPalette=m_application.palette();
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

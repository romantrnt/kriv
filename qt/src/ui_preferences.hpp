#pragma once
#include <QObject>
#include <QPalette>
#include <QString>
#include <QTranslator>
#if defined(Q_OS_LINUX)
#include <QDBusMessage>
#endif
class QApplication;
class QWidget;
namespace kriv {
// User preferences are separate from document geometry, lighting and materials.
class UiPreferences final : public QObject {
    Q_OBJECT
public:
    explicit UiPreferences(QApplication &application);
    static UiPreferences &instance();
    QString theme() const { return m_theme; }
    QString effectiveTheme() const;
    QString language() const { return m_language; }
    QString effectiveLanguage() const;
    void showDialog(QWidget *parent);
    void applyTheme(const QString &theme);
    bool save(const QString &theme,const QString &language);
    bool translationsLoaded() const { return m_translationsLoaded; }
signals:
    void changed();
private:
    void scheduleRefresh();
    bool eventFilter(QObject *object,QEvent *event) override;
#if defined(Q_OS_LINUX)
    void readPortal();
    Q_SLOT void portalChange(const QDBusMessage &message);
    void updateScheme(QVariant value);
    int m_portalScheme=0;
#endif
    QApplication &m_application;
    QPalette m_systemPalette,m_installedPalette;
    bool m_refreshPending=false;
    QString m_systemStyle,m_theme,m_language,m_currentStyle=m_systemStyle;
    QTranslator m_translation,m_qtTranslation;
    bool m_applying=false,m_translationsLoaded=true;
};
}

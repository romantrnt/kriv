#pragma once
#include <QObject>
#include <QPalette>
#include <QString>
#include <QTranslator>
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
    QString language() const { return m_language; }
    QString effectiveLanguage() const;
    void showDialog(QWidget *parent);
    void applyTheme(const QString &theme);
    bool save(const QString &theme,const QString &language);
    bool translationsLoaded() const { return m_translationsLoaded; }
signals:
    void changed();
private:
    QApplication &m_application;
    QString m_systemStyle,m_theme,m_language;
    QTranslator m_translation,m_qtTranslation;
    bool m_applying=false,m_translationsLoaded=true;
};
}

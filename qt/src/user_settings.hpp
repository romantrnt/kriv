#pragma once
#include <QMap>
#include <QVariant>
#include <QString>
class QWidget;
namespace kriv {
const QMap<QString,QVariant> &preferenceDefaults();
QVariant userPreference(const QString &key);
double preferenceNumber(const QString &key,double minimum,double maximum);
double displayUnitScale();
int displayPrecision();
QString displayUnitSuffix();
QString displayLength(double metres);
void applyUserShortcuts(QWidget *window);
}

#pragma once
#include <QMap>
#include <QVariant>
#include <QString>
class QWidget;
class QDoubleSpinBox;
namespace kriv {
const QMap<QString,QVariant> &preferenceDefaults();
QVariant userPreference(const QString &key);
double preferenceNumber(const QString &key,double minimum,double maximum);
// Movement constraints are contextual, never window-global shortcuts.
int moveAxisForKey(int key);
double displayUnitScale();
void setupTransformInput(QDoubleSpinBox *input,double metres);
int displayPrecision();
QString displayUnitSuffix();
QString displayLength(double metres);
void applyUserShortcuts(QWidget *window);
}

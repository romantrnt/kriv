#include "user_settings.hpp"
#include <QAction>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QSignalBlocker>
#include <QKeySequence>
#include <QLocale>
#include <QSettings>
#include <QWidget>
#include <QThread>
#include <algorithm>
#include <cmath>
namespace kriv {
const QMap<QString,QVariant> &preferenceDefaults() {
    static const QMap<QString,QVariant> values{
        {"navigation/reveal",true},{"navigation/turnWheel",true},{"navigation/turnDegrees",15},
        {"interface/welcome",true},{"interface/reduceMotion",false},{"navigation/orbitScheme","middle"},{"navigation/orbitSensitivity",1.0},
        {"controls/axisX","X"},{"controls/axisY","Y"},{"controls/axisZ","Z"},
        {"navigation/invertX",false},{"navigation/invertY",false},
        {"navigation/zoomSensitivity",1.0},{"navigation/invertZoom",false},{"navigation/planZoomAnchor","cursor"},
        {"display/units","m"},{"display/precision",2},
        {"snapping/furnitureStepMm",100.0},{"snapping/captureRadius",11},
        {"recovery/idleMs",450},{"viewport/defaultMode","plan"},{"viewport/defaultPlacement","free"},
        {"viewport/grid",true},{"viewport/datums",true},{"catalog/defaultDensity","auto"},
        {"render/width",1280},{"render/height",720},{"render/samples",256},{"render/threads",std::min(4,std::max(1,QThread::idealThreadCount()))},
        {"render/outputDirectory",QString()},{"render/fileName","kriv-render.png"}
    };return values;
}
QVariant userPreference(const QString &key) {return QSettings().value("preferences/"+key,preferenceDefaults().value(key));}
double preferenceNumber(const QString &key,double minimum,double maximum) {
    bool ok=false;double n=userPreference(key).toDouble(&ok);
    if(!ok||!std::isfinite(n))n=preferenceDefaults().value(key).toDouble();
    return std::clamp(n,minimum,maximum);
}
int moveAxisForKey(int key) {
    if(key<Qt::Key_A || key>Qt::Key_Z)return -1;
    const QSettings s;
    for(int i=0;i<3;++i) {
        const auto name=QStringLiteral("preferences/controls/axis")+QStringLiteral("XYZ").at(i);
        const auto bound=s.value(name,QStringLiteral("XYZ").mid(i,1)).toString();
        if(bound.size()==1 && bound.at(0).toUpper().unicode()==key)return i;
    }
    return -1;
}
double displayUnitScale(){return userPreference("display/units")==QStringLiteral("mm")?1000.:1.;}
int displayPrecision(){return int(preferenceNumber("display/precision",0,4));}
QString displayUnitSuffix(){if(displayUnitScale()>1)return QCoreApplication::translate("Units"," mm");return QCoreApplication::translate("Units"," m");}
void setupTransformInput(QDoubleSpinBox *input,double metres) {
    const QSignalBlocker block(input);
    const auto scale=displayUnitScale();
    // Keep sub-millimetre entry available even with coarse drawing labels.
    input->setDecimals(std::max(displayPrecision(),scale>1?1:4));
    const auto extent=std::max(60.,std::abs(metres))*scale;
    input->setRange(-extent,extent);
    input->setSingleStep(.01*scale);
    input->setSuffix(displayUnitSuffix());
    input->setValue(metres*scale);
}
QString displayLength(double metres){return QLocale().toString(metres*displayUnitScale(),'f',displayPrecision())+displayUnitSuffix();}
void applyUserShortcuts(QWidget *window) {
    QSettings s;
    for(auto *a:window->findChildren<QAction *>())if(!a->objectName().isEmpty()) {
        if(!a->property("factoryShortcut").isValid())a->setProperty("factoryShortcut",a->shortcut().toString(QKeySequence::PortableText));
        if(!a->property("factoryShortcuts").isValid()){QStringList values;for(const auto &v:a->shortcuts())values.append(v.toString(QKeySequence::PortableText));a->setProperty("factoryShortcuts",values);}
        const auto key="preferences/shortcuts/"+a->objectName();
        if(s.contains(key)){
            QList<QKeySequence> keys;
            for(const auto &v:{key,key+"-alt"}){
                const auto seq=QKeySequence(s.value(v).toString(),QKeySequence::PortableText);
                if(!seq.isEmpty())keys.append(seq);
            }
            a->setShortcuts(keys);
        }
        else {QList<QKeySequence> values;for(const auto &v:a->property("factoryShortcuts").toStringList())values.append(QKeySequence(v,QKeySequence::PortableText));a->setShortcuts(values);}
    }
}
}

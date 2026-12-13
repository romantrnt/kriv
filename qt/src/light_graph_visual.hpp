#pragma once
#include <QJsonObject>
#include <functional>
class QWidget;
class QObject;
namespace QtNodes {class BasicGraphicsScene;}
namespace kriv {
QWidget *makeLightNodeControls(const QJsonObject &node,QObject *context,
                              std::function<void(const QString &,QJsonValue)> changed);
void updateLightNodeControls(QWidget *widget,const QJsonObject &node);
void installLightGraphVisuals(QtNodes::BasicGraphicsScene &scene);
}

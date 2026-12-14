#include "render_presets.hpp"

#include <QApplication>
#include <QDir>
#include <QTemporaryFile>

using namespace kriv;

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    QJsonObject settings{{"width",1280},{"height",800},{"samples",32},{"style",0},
        {"compensation",0.35},{"fov",55.0},{"dof",true},{"focusMm",1500.0},{"fStop",2.8}};
    QJsonObject preset{{"schema","kriv.render-preset"},{"version",1},{"name","Evening"},
        {"lighting",2},{"interior",true},{"windowLook",defaultWindowLook()},{"render",settings}};
    const auto valid=QJsonDocument(preset).toJson();
    if(!readRenderPreset(valid) || *readRenderPreset(valid)!=preset)return 1;
    auto bad=preset;bad["schema"]="kriv.asset-library";
    if(readRenderPreset(QJsonDocument(bad).toJson()))return 2;
    bad=preset;bad["version"]=2;
    if(readRenderPreset(QJsonDocument(bad).toJson()))return 3;
    settings["samples"]=1.5;
    bad=preset;bad["render"]=settings;
    if(readRenderPreset(QJsonDocument(bad).toJson()))return 4;
    if(readRenderPreset("{broken") || readRenderPreset(QByteArray(65537,' ')))return 5;
    bad=preset;auto look=defaultWindowLook();look["sky"]=5;bad["windowLook"]=look;
    if(readRenderPreset(QJsonDocument(bad).toJson()))return 6;

    QTemporaryFile json(QDir::tempPath()+"/kriv-preset-XXXXXX.json");
    if(!json.open() || json.write(valid)!=valid.size() || !json.flush())return 7;
    QString dropped;
    LocalJsonDropTarget<QWidget> target(nullptr,[&](const QString &path){dropped=path;});
    QMimeData mime;
    mime.setUrls({QUrl("https://example.com/test.json")});
    QDragEnterEvent remote(QPoint(5,5),Qt::CopyAction,&mime,Qt::NoButton,Qt::NoModifier);
    QApplication::sendEvent(&target,&remote);
    if(remote.isAccepted())return 8;
    mime.setUrls({QUrl::fromLocalFile(json.fileName()),QUrl::fromLocalFile(json.fileName())});
    QDragEnterEvent multiple(QPoint(5,5),Qt::CopyAction,&mime,Qt::NoButton,Qt::NoModifier);
    QApplication::sendEvent(&target,&multiple);
    if(multiple.isAccepted())return 9;
    mime.setUrls({QUrl::fromLocalFile(json.fileName())});
    QDragEnterEvent local(QPoint(5,5),Qt::CopyAction|Qt::MoveAction,&mime,Qt::NoButton,Qt::NoModifier);
    QApplication::sendEvent(&target,&local);
    if(!local.isAccepted()||local.dropAction()!=Qt::CopyAction)return 10;
    QDropEvent drop(QPointF(5,5),Qt::CopyAction|Qt::MoveAction,&mime,Qt::NoButton,Qt::NoModifier);
    QApplication::sendEvent(&target,&drop);
    if(!drop.isAccepted()||drop.dropAction()!=Qt::CopyAction||dropped!=json.fileName())return 11;
    return 0;
}

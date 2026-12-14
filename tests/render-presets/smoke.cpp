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

    const auto parse=[](const QJsonObject &o){return readRenderPreset(QJsonDocument(o).toJson());};
    auto lighting=preset;lighting.remove("render");
    if(parse(lighting)!=lighting)return 12;
    const auto scene=[](const QJsonObject &o){
        return readRenderPreset(QJsonDocument(o).toJson(),Document::PresetScope::SceneLighting);
    };
    if(scene(lighting)!=lighting || scene(preset))return 19;
    auto foreign=lighting;foreign["lightGraph"]=defaultLightGraph();
    if(scene(foreign))return 20;
    lighting["version"]=2;
    if(parse(lighting))return 13;
    for(bool ceiling:{false,true})for(bool grain:{false,true}){
        auto current=preset;current["version"]=2;
        auto render=preset["render"].toObject();
        render["interiorCeiling"]=ceiling;render["reduceGrain"]=grain;
        current["render"]=render;
        if(parse(current)!=current || scene(current))return 14;
        for(const auto *key:{"interiorCeiling","reduceGrain"}){
            auto missing=render;missing.remove(key);current["render"]=missing;
            if(parse(current))return 15;
            auto numeric=render;numeric[key]=1;current["render"]=numeric;
            if(parse(current))return 16;
        }
        current["render"]=render;
        for(int version:{1,3}){
            current["version"]=version;
            if(parse(current))return 17;
        }
        current["version"]=2;
        render["output"]="not-a-portable-setting";current["render"]=render;
        if(parse(current))return 18;
    }
    return 0;
}

#pragma once

#include "document.hpp"
#include "light_graph.hpp"
#include "local_json_drop.hpp"

#include <QCoreApplication>
#include <QDialog>
#include <QFileDialog>
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QInputDialog>
#include <QJsonDocument>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QVBoxLayout>

#include <functional>
#include <optional>
#include <utility>

namespace kriv {
inline std::optional<QJsonObject> readRenderPreset(const QByteArray &bytes,
        Document::PresetScope scope=Document::PresetScope::Photo) {
    if(bytes.size()>65536)return {};
    const auto p=QJsonDocument::fromJson(bytes).object();
    const auto name=p["name"].toString().trimmed();
    const auto lighting=p["lighting"].toInt(-1);
    const auto look=p["windowLook"].toObject();
    const int version=p["version"].toInt();
    if(scope==Document::PresetScope::SceneLighting && p.contains("render"))return {};
    if((version!=1 && version!=2) || (version==2 && !p.contains("render"))
        ||p.size()!=(p.contains("render")?7:6) || p["schema"]!="kriv.render-preset"
        ||name.isEmpty()||name.size()>80||lighting<0||lighting>2||!p["interior"].isBool()
        ||!validWindowLook(look))return {};
    for(auto it=look.begin();it!=look.end();++it)
        if(!defaultWindowLook().contains(it.key()))return {};
    if(p.contains("render")) {
        const auto r=p["render"].toObject();
        const auto range=[&](const char *key,double min,double max,bool integer=false){
            const auto v=r[key];const auto n=v.toDouble();
            return v.isDouble()&&n>=min&&n<=max&&(!integer||v.toInt(-1)==n);
        };
        if(version==2 && (!r["interiorCeiling"].isBool() || !r["reduceGrain"].isBool()))return {};
        if(r.size()!=(version==2?11:9)||!r["dof"].isBool()||!range("width",32,8192,true)
           ||!range("height",32,8192,true)||!range("samples",1,4096,true)||!range("style",0,2,true)
           ||!range("compensation",-3,3)||!range("fov",15,100)||!range("focusMm",50,1000000)
           ||!range("fStop",.7,32))return {};
    }
    return p;
}

inline void openPresetShelf(QWidget *parent,Document &document,Document::PresetScope scope,
    const std::function<QJsonObject()> &capture={},const std::function<void(const QJsonObject &)> &applyRender={},
    int photoLighting=-1,const std::function<void()> &didApply={}) {
    const bool scene=scope==Document::PresetScope::SceneLighting;
    if(!scene && (!capture || !applyRender))return;
    const auto title=scene?QObject::tr("Lighting presets"):QObject::tr("Render presets");
    auto presetWarning=[&](const QString &reason) {
        QMessageBox::warning(parent,title,reason.toHtmlEscaped());
    };
    QSettings settings;
    const QLatin1String key(scene?"lightingPresets/itemsV1":"renderPresets/itemsV1");
    auto entries=settings.value(key).toList();
    QListWidget *list=nullptr;
    const auto selected=[&]() -> std::optional<QJsonObject> {
        const auto row=list->currentRow();
        return row>=0 && row<entries.size()?readRenderPreset(entries[row].toByteArray(),scope):std::nullopt;
    };
    const auto append=[&](QJsonObject preset) {
        // Imports are copies. Never overwrite an existing profile merely
        // because the sender happened to use the same display name.
        const auto base=preset["name"].toString();
        QString name=base;
        for(int n=2;!list->findItems(name,Qt::MatchFixedString).isEmpty();++n){
            const auto suffix=QString(" (%1)").arg(n);
            name=base.left(80-suffix.size())+suffix;
        }
        preset["name"]=name;
        if(entries.size()>=100){presetWarning(QObject::tr("A maximum of 100 presets may be saved."));return false;}
        const auto previous=settings.value(key);
        entries.append(QJsonDocument(preset).toJson(QJsonDocument::Compact));
        settings.setValue(key,entries);
        settings.sync();
        if(settings.status()!=QSettings::NoError){
            entries.removeLast();
            if(previous.isValid())settings.setValue(key,previous);
            else settings.remove(key);
            presetWarning(QObject::tr("Could not save presets to your profile."));
            return false;
        }
        list->addItem(preset["name"].toString());
        list->setCurrentRow(list->count()-1);
        return true;
    };
    const auto import=[&](const QString &path) {
        QFile file(path);
        if(!file.open(QIODevice::ReadOnly)){presetWarning(file.errorString());return false;}
        const auto preset=readRenderPreset(file.read(65537),scope);
        if(!preset || file.error()!=QFileDevice::NoError){
            presetWarning(scene?QObject::tr("Choose a Kriv lighting preset. Import full render presets in Photo."):
                QObject::tr("Expected a valid Kriv render preset (JSON, version 1 or 2). Furniture manifests belong in the library."));
            return false;
        }
        return append(*preset);
    };
    LocalJsonDropTarget<QDialog> dialog(parent,import);
    dialog.setWindowTitle(title);
    auto *layout=new QVBoxLayout(&dialog);
    auto *hint=new QLabel(scene?QObject::tr("Save current lighting or drop a lighting preset here. Only Apply changes the scene."):
        QObject::tr("Drop a render preset here or use Import. Imported presets are not applied automatically."),&dialog);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    list=new QListWidget(&dialog);
    list->setObjectName(scene?"lighting-preset-list":"render-preset-list");
    list->setAcceptDrops(false);
    list->viewport()->setAcceptDrops(false);
    layout->addWidget(list);
    auto *details=new QLabel(&dialog);
    details->setTextFormat(Qt::PlainText);details->setWordWrap(true);
    layout->addWidget(details);
    for(auto it=entries.begin();it!=entries.end();) {
        if(const auto preset=readRenderPreset(it->toByteArray(),scope)){list->addItem((*preset)["name"].toString());++it;}
        else it=entries.erase(it);
    }
    auto *actions=new QHBoxLayout;
    layout->addLayout(actions);
    const auto button=[&](const QString &label,const char *id,auto action) {
        auto *b=new QPushButton(label,&dialog);
        b->setObjectName(QString::fromLatin1(id)+(scene?"-lighting-preset":"-render-preset"));
        b->setAutoDefault(false);
        actions->addWidget(b);
        QObject::connect(b,&QPushButton::clicked,&dialog,action);
        return b;
    };
    auto *store=button(QObject::tr("Save current…"),"save",[&]{
        bool ok=false;
        const auto name=QInputDialog::getText(&dialog,scene?QObject::tr("Save lighting preset"):QObject::tr("Save render preset"),QObject::tr("Name"),
            QLineEdit::Normal,{},&ok).trimmed();
        if(!ok)return;
        const auto room=document.room();
        const bool interior=room["renderStyle"]=="interior";
        const auto current=scene && !interior?QJsonObject{}:room["windowLook"].toObject();
        auto look=current.isEmpty()?defaultWindowLook():QJsonObject{};
        const auto known=defaultWindowLook();
        for(auto it=current.begin();it!=current.end();++it)if(known.contains(it.key()))look.insert(it.key(),it.value());
        // The existing v1 lighting-only exchange format carries no Photo or file settings.
        QJsonObject data{{"schema","kriv.render-preset"},{"version",scene?1:2},{"name",name},
            {"lighting",scene || photoLighting<0?room["lighting"].toInt():photoLighting},
            {"interior",interior},{"windowLook",look}};
        if(!scene)data["render"]=capture();
        const auto preset=readRenderPreset(QJsonDocument(data).toJson(QJsonDocument::Compact),scope);
        if(preset)append(*preset);
        else presetWarning(QObject::tr("Enter a preset name of 1–80 characters and check the current lighting values."));
    });
    // Bare Interior lighting has no window controls. The exchange format
    // requires them: inventing defaults would change the light on recall.
    if(scene && document.room().value("renderStyle")=="interior" && !document.room().contains("windowLook")){
        store->setEnabled(false);
        hint->setText(QObject::tr("To save a preset, choose Neutral or Window light under Look. You can still import or apply a preset."));
    }
    auto *apply=button(QObject::tr("Apply"),"apply",[&]{
        const auto p=selected();
        if(!p)return;
        if(!document.applyRenderPreset((*p)["lighting"].toInt(),(*p)["interior"].toBool(),(*p)["windowLook"].toObject(),scope)){
            presetWarning(scene?QObject::tr("Open or create a room before applying a lighting preset."):
                QObject::tr("Open or create a room before applying a render preset."));return;
        }
        if(!scene){
            if(p->contains("render"))applyRender((*p)["render"].toObject());
            if(didApply)didApply();
        }
        dialog.accept();
    });
    button(QObject::tr("Import…"),"import",[&]{
        const auto path=QFileDialog::getOpenFileName(&dialog,scene?QObject::tr("Import lighting preset"):QObject::tr("Import render preset"),
            {},QObject::tr("JSON (*.json)"));
        if(!path.isEmpty())import(path);
    });
    auto *save=button(QObject::tr("Export…"),"export",[&]{
        const auto p=selected();
        if(!p)return;
        auto path=QFileDialog::getSaveFileName(&dialog,scene?QObject::tr("Export lighting preset"):QObject::tr("Export render preset"),
            scene?QStringLiteral("lighting-preset.json"):QStringLiteral("render-preset.json"),QObject::tr("JSON (*.json)"));
        if(path.isEmpty())return;
        if(!path.endsWith(".json",Qt::CaseInsensitive)) {
            presetWarning(QObject::tr("The export filename must end in .json."));
            return;
        }
        QSaveFile file(path);
        const auto bytes=QJsonDocument(*p).toJson();
        if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())presetWarning(file.errorString());
    });
    auto *remove=button(QObject::tr("Remove…"),"remove",[&]{
        const auto p=selected();if(!p)return;
        auto question=QMessageBox(QMessageBox::Question,title,
            QObject::tr("Remove “%1” from this profile? The JSON file and project will not change.").arg((*p)["name"].toString()),
            QMessageBox::Yes|QMessageBox::No,&dialog);
        question.setTextFormat(Qt::PlainText);question.setDefaultButton(QMessageBox::No);
        if(question.exec()!=QMessageBox::Yes)return;
        const int row=list->currentRow();
        entries.removeAt(row);settings.setValue(key,entries);settings.sync();
        delete list->takeItem(row);
        if(settings.status()!=QSettings::NoError)presetWarning(QObject::tr("Could not save presets to your profile."));
    });
    if(!scene)QObject::connect(list,&QListWidget::itemActivated,apply,&QPushButton::click);
    const auto update=[&](int row){
        remove->setEnabled(row>=0);
        apply->setEnabled(row>=0);save->setEnabled(row>=0);
        const auto p=selected();
        if(!p){details->clear();return;}
        if(scene){
            const int mood=(*p)["lighting"].toInt();
            const bool interior=(*p)["interior"].toBool();
            const auto label=[](const char *id){return QCoreApplication::translate("kriv::Window",id);};
            auto text=label(mood==2?"Evening":mood==1?"Overcast":"Daylight")+
                QStringLiteral("  /  ")+label(interior?"Window light":"Neutral");
            if(interior){
                const auto look=(*p)["windowLook"].toObject();
                const auto value=[&](const char *id){return dialog.locale().toString(look[id].toDouble(),'f',2);};
                text+=QLatin1Char('\n')+QObject::tr("Exposure: %1 EV    Windows: %2    Lamps: %3")
                    .arg(value("exposure"),value("windows"),value("lamps"));
            }
            details->setText(text);
            return;
        }
        const auto r=(*p)["render"].toObject();
        auto text=r.isEmpty()?QObject::tr("Applies scene lighting only."):
            QObject::tr("Applies scene lighting, %1 × %2, %3 samples, exposure trim, field of view and depth of field.")
                .arg(r["width"].toInt()).arg(r["height"].toInt()).arg(r["samples"].toInt());
        if((*p)["version"]==2){
            const auto state=[](bool enabled){return enabled?QObject::tr("on"):QObject::tr("off");};
            text+=QLatin1Char('\n')+QObject::tr("Interior ceiling: %1    Reduce grain: %2")
                .arg(state(r["interiorCeiling"].toBool()),state(r["reduceGrain"].toBool()));
        }
        details->setText(text);
    };
    QObject::connect(list,&QListWidget::currentRowChanged,&dialog,update);
    list->setCurrentRow(0);
    update(list->currentRow());
    dialog.exec();
}
}

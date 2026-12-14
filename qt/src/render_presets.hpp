#pragma once

#include "document.hpp"
#include "light_graph.hpp"
#include "local_json_drop.hpp"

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
inline std::optional<QJsonObject> readRenderPreset(const QByteArray &bytes) {
    if(bytes.size()>65536)return {};
    const auto p=QJsonDocument::fromJson(bytes).object();
    const auto name=p["name"].toString().trimmed();
    const auto lighting=p["lighting"].toInt(-1);
    const auto look=p["windowLook"].toObject();
    const int version=p["version"].toInt();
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

inline void openRenderPresets(QWidget *parent,Document &document,
    const std::function<QJsonObject()> &capture,const std::function<void(const QJsonObject &)> &applyRender,int photoLighting=-1,const std::function<void()> &didApply={}) {
    auto presetWarning=[&](const QString &reason) {
        QMessageBox::warning(parent,QObject::tr("Render presets"),reason.toHtmlEscaped());
    };
    QSettings settings;
    const QLatin1String key("renderPresets/itemsV1");
    auto entries=settings.value(key).toList();
    QListWidget *list=nullptr;
    const auto selected=[&]() -> std::optional<QJsonObject> {
        const auto row=list->currentRow();
        return row>=0 && row<entries.size()?readRenderPreset(entries[row].toByteArray()):std::nullopt;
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
        const auto preset=readRenderPreset(file.read(65537));
        if(!preset || file.error()!=QFileDevice::NoError){
            presetWarning(QObject::tr("Expected a valid Kriv render preset (JSON, version 1 or 2). Furniture manifests belong in the library."));
            return false;
        }
        return append(*preset);
    };
    LocalJsonDropTarget<QDialog> dialog(parent,import);
    dialog.setWindowTitle(QObject::tr("Render presets"));
    auto *layout=new QVBoxLayout(&dialog);
    auto *hint=new QLabel(QObject::tr("Drop a render preset here or use Import. Imported presets are not applied automatically."),&dialog);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    list=new QListWidget(&dialog);
    list->setObjectName("render-preset-list");
    list->setAcceptDrops(false);
    list->viewport()->setAcceptDrops(false);
    layout->addWidget(list);
    auto *details=new QLabel(&dialog);
    details->setTextFormat(Qt::PlainText);details->setWordWrap(true);
    layout->addWidget(details);
    for(auto it=entries.begin();it!=entries.end();) {
        if(const auto preset=readRenderPreset(it->toByteArray())){list->addItem((*preset)["name"].toString());++it;}
        else it=entries.erase(it);
    }
    auto *actions=new QHBoxLayout;
    layout->addLayout(actions);
    const auto button=[&](const QString &label,const char *id,auto action) {
        auto *b=new QPushButton(label,&dialog);
        b->setObjectName(QLatin1String(id));
        b->setAutoDefault(false);
        actions->addWidget(b);
        QObject::connect(b,&QPushButton::clicked,&dialog,action);
        return b;
    };
    button(QObject::tr("Save current…"),"save-render-preset",[&]{
        bool ok=false;
        const auto name=QInputDialog::getText(&dialog,QObject::tr("Save render preset"),QObject::tr("Name"),
            QLineEdit::Normal,{},&ok).trimmed();
        if(!ok)return;
        const auto room=document.room();
        const auto current=room["windowLook"].toObject();
        auto look=current.isEmpty()?defaultWindowLook():QJsonObject{};
        const auto known=defaultWindowLook();
        for(auto it=current.begin();it!=current.end();++it)if(known.contains(it.key()))look.insert(it.key(),it.value());
        const auto preset=readRenderPreset(QJsonDocument(QJsonObject{{"schema","kriv.render-preset"},{"version",2},
            {"name",name},{"lighting",photoLighting<0?room["lighting"].toInt():photoLighting},{"interior",room["renderStyle"]=="interior"},
            {"windowLook",look},{"render",capture()}}).toJson(QJsonDocument::Compact));
        if(preset)append(*preset);
        else presetWarning(QObject::tr("Enter a preset name of 1–80 characters and check the current lighting values."));
    });
    auto *apply=button(QObject::tr("Apply"),"apply-render-preset",[&]{
        const auto p=selected();
        if(!p)return;
        if(!document.applyRenderPreset((*p)["lighting"].toInt(),(*p)["interior"].toBool(),(*p)["windowLook"].toObject())){
            presetWarning(QObject::tr("Open or create a room before applying a render preset."));return;
        }
        if(p->contains("render"))applyRender((*p)["render"].toObject());
        if(didApply)didApply();
        dialog.accept();
    });
    button(QObject::tr("Import…"),"import-render-preset",[&]{
        const auto path=QFileDialog::getOpenFileName(&dialog,QObject::tr("Import render preset"),{},QObject::tr("JSON (*.json)"));
        if(!path.isEmpty())import(path);
    });
    auto *save=button(QObject::tr("Export…"),"export-render-preset",[&]{
        const auto p=selected();
        if(!p)return;
        auto path=QFileDialog::getSaveFileName(&dialog,QObject::tr("Export render preset"),QStringLiteral("render-preset.json"),QObject::tr("JSON (*.json)"));
        if(path.isEmpty())return;
        if(!path.endsWith(".json",Qt::CaseInsensitive)) {
            presetWarning(QObject::tr("The export filename must end in .json."));
            return;
        }
        QSaveFile file(path);
        const auto bytes=QJsonDocument(*p).toJson();
        if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())presetWarning(file.errorString());
    });
    auto *remove=button(QObject::tr("Remove…"),"remove-render-preset",[&]{
        const auto p=selected();if(!p)return;
        auto question=QMessageBox(QMessageBox::Question,QObject::tr("Render presets"),
            QObject::tr("Remove “%1” from this profile? The JSON file and project will not change.").arg((*p)["name"].toString()),
            QMessageBox::Yes|QMessageBox::No,&dialog);
        question.setTextFormat(Qt::PlainText);question.setDefaultButton(QMessageBox::No);
        if(question.exec()!=QMessageBox::Yes)return;
        const int row=list->currentRow();
        entries.removeAt(row);settings.setValue(key,entries);settings.sync();
        delete list->takeItem(row);
        if(settings.status()!=QSettings::NoError)presetWarning(QObject::tr("Could not save presets to your profile."));
    });
    QObject::connect(list,&QListWidget::itemActivated,apply,&QPushButton::click);
    const auto update=[&](int row){
        remove->setEnabled(row>=0);
        apply->setEnabled(row>=0);save->setEnabled(row>=0);
        const auto p=selected();
        if(!p){details->clear();return;}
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

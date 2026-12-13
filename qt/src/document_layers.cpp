// SPDX-License-Identifier: MIT
#include "document.hpp"
#include "wall_layers.hpp"
namespace kriv {
bool Document::setWallLayers(int wall,bool positive,const QJsonArray &layers,QString *error) {
    const int count=outline(room()).size()+room().value("partitions").toArray().size();
    if(wall<0 || wall>=count){if(error)*error="Select an existing wall first.";return false;}
    const auto side=positive?"positive":"negative";auto nextRoom=room();auto assignments=nextRoom.value("wallLayers").toArray();
    int existing=-1;
    for(int i=0;i<assignments.size();++i) {
        const auto entry=assignments[i].toObject();
        if(entry.value("wall").toInt()==wall && entry.value("side").toString()==side){existing=i;break;}
    }
    if(layers.isEmpty()) {if(existing>=0)assignments.removeAt(existing);}
    else {
        const QJsonObject replacement{{"wall",wall},{"side",side},{"layers",layers}};
        if(existing>=0)assignments[existing]=replacement;else assignments.append(replacement);
    }
    if(assignments.isEmpty())nextRoom.remove("wallLayers");else nextRoom.insert("wallLayers",assignments);
    if(!walllayers::validate(nextRoom,error) || !checkRoomEdit(nextRoom,error))return false;
    auto next=data();next.insert("room",nextRoom);if(!layers.isEmpty())next.insert("version",std::max(5,next.value("version").toInt()));
    edit(next,"Set wall layers",selection());return true;
}
}

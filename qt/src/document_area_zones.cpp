// SPDX-License-Identifier: MIT
#include "document.hpp"
#include "area_zones.hpp"
#include <algorithm>
namespace kriv {
bool Document::setAreaZones(const QJsonArray &zones,QString *error){
    auto nextRoom=room();if(zones.isEmpty())nextRoom.remove("areaZones");else nextRoom.insert("areaZones",zones);
    if(!areazones::validate(nextRoom,error) || !checkRoomEdit(nextRoom,error))return false;
    auto next=data();next.insert("room",nextRoom);if(!zones.isEmpty())next.insert("version",std::max(5,next.value("version").toInt()));edit(next,"Set area zones",selection());return true;
}
}

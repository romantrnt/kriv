#pragma once
#include <QJsonObject>
#include <QLineF>
#include <QPainterPath>
#include <QVector>

namespace kriv {
struct OpeningRef {
    int wall=-1;
    int index=-1;
    bool window=false;
    bool operator==(const OpeningRef &) const=default;
};
struct RoomOpening { OpeningRef ref; QJsonObject data; };
struct DoorCheck {
    bool exists=false;
    double degrees=90;
    QString blockedBy;
    QPointF hinge,leaf;
};
struct PassageCheck {
    bool entry=false;
    QVector<QPointF> reachable;
    int free=0;
    double spacing=.15;
};
QVector<RoomOpening> roomOpenings(const QJsonObject &room,int wall=-1);
QLineF wallAxis(const QJsonObject &room,int wall);
QPointF inwardNormal(const QJsonObject &room,int wall);
QPointF doorTip(const QJsonObject &room,const RoomOpening &opening,double angle,QPointF *hinge=nullptr);
DoorCheck checkDoor(const QJsonObject &room,const QJsonArray &objects,const RoomOpening &door);
PassageCheck checkPassage(const QJsonObject &room,const QJsonArray &objects,double width);
bool updateOpening(QJsonObject &room,OpeningRef reference,QJsonObject value,QString *error);
}

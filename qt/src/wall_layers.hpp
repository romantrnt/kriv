#pragma once
// SPDX-License-Identifier: MIT
#include <QJsonArray>
#include <QJsonObject>
#include <QPainterPath>
#include <QPolygonF>
#include <QVector>
namespace kriv::walllayers {
struct Piece {
    int wall=-1;
    bool core=false;
    QString id,name;
    QJsonObject material;
    QPainterPath footprint;
    double bottom=0,top=0;
};
bool enabled(const QJsonObject &room);
bool validate(const QJsonObject &room,QString *error);
QJsonArray stack(const QJsonObject &room,int wall,bool positive);
double total(const QJsonObject &room,int wall,bool positive);
QPolygonF offsetOutline(const QJsonObject &room,bool outside,bool finished);
QVector<Piece> section(const QJsonObject &room,double elevation);
QVector<Piece> geometry(const QJsonObject &room);
QPainterPath solidFootprint(const QJsonObject &room,double elevation,bool partitionsOnly=false);
QPainterPath obstacle(const QJsonObject &room,int wall,double bottom,double top);
double pathArea(const QPainterPath &path);
}

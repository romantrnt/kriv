#pragma once
// SPDX-License-Identifier: MIT
// Original construction-datum model. Existing drafting.hpp vector helpers are
// the attributed MIT CADCraft adaptation already shipped by kriv.
#include <QJsonArray>
#include <QJsonObject>
#include <QLineF>
#include <QRectF>
#include <QStringList>
#include <optional>
namespace kriv::datums {
bool validate(const QJsonObject &document,QString *error);
QJsonObject state(const QJsonObject &document);
QPointF origin(const QJsonObject &axis);
QPointF direction(const QJsonObject &axis);
std::optional<QLineF> clippedAxis(const QJsonObject &axis,QRectF bounds);
struct Hit { QPointF point; QStringList ids,names; bool intersection=false; };
std::optional<Hit> snap(const QJsonArray &axes,QPointF cursor,double aperture);
}

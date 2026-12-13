#pragma once
// SPDX-License-Identifier: MIT
#include <QJsonObject>
namespace kriv::areazones {
struct Report {double total=0,interior=0,balcony=0,unclassified=0;bool classified=false;};
bool validate(const QJsonObject &room,QString *error);
Report report(const QJsonObject &room);
QString description(const Report &report,int precision=2);
}

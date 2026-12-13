#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QPointF>
#include <QString>

namespace kriv::cadcraft {
QString validate(const QJsonArray &entities);
QJsonObject evaluate(const QJsonArray &entities, QPointF cursor, double aperture, bool snap);
}

#include "cadcraft.hpp"
#include "../cadcraft/cadcraft.h"
#include <QJsonDocument>
#include <QJsonParseError>

namespace kriv::cadcraft {
namespace {
QJsonObject request(const QJsonObject &input)
{
    const auto bytes = QJsonDocument(input).toJson(QJsonDocument::Compact);
    char *raw = kriv_cadcraft_evaluate(bytes.constData(), size_t(bytes.size()));
    if (!raw) return {{"error", "CADCraft returned no response"}};
    const QByteArray response(raw);
    kriv_cadcraft_free(raw);
    QJsonParseError error;
    const auto doc = QJsonDocument::fromJson(response, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return {{"error", "Invalid CADCraft response"}};
    return doc.object();
}
}
QString validate(const QJsonArray &entities)
{
    return request({{"entities", entities}, {"validate", true}}).value("error").toString();
}
QJsonObject evaluate(const QJsonArray &entities, QPointF cursor, double aperture, bool snap)
{
    return request({{"entities", entities}, {"cursor", QJsonArray{cursor.x(), cursor.y()}},
                    {"aperture", aperture}, {"snap", snap}});
}
}

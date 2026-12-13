#include "document.hpp"
#include "cadcraft.hpp"
#include <QUuid>

namespace kriv {
QJsonObject Document::selectedDrafting() const {
    for (const auto &entry : drafting()) {
        const auto entity=entry.toObject();
        if (entity.value("id").toString()==selection()) return entity;
    }
    return {};
}
bool Document::addDrafting(QJsonObject entity,QString *error) {
    entity.insert("id","draft-"+QUuid::createUuid().toString(QUuid::WithoutBraces));
    auto entities=drafting();
    entities.append(entity);
    const auto reason=cadcraft::validate(entities);
    if (!reason.isEmpty()) { if (error) *error=reason; return false; }
    auto next=data();
    next.insert("version",4);
    next.insert("drafting",entities);
    edit(next,"Draw "+entity.value("type").toString(),entity.value("id").toString());
    return true;
}
bool Document::editDrafting(QJsonObject entity,QString *error) {
    const auto id=entity.value("id").toString();
    auto entities=drafting();
    for (qsizetype i=0;i<entities.size();++i) {
        if (entities[i].toObject().value("id").toString()!=id) continue;
        entities.replace(i,entity);
        const auto reason=cadcraft::validate(entities);
        if (!reason.isEmpty()) { if (error) *error=reason; return false; }
        auto next=data();
        next.insert("drafting",entities);
        edit(next,"Edit "+entity.value("type").toString(),id);
        return true;
    }
    if (error) *error="The drafting entity no longer exists.";
    return false;
}
}

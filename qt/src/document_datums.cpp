#include "document.hpp"
#include "datums.hpp"
#include <QUuid>
#include <cmath>
namespace kriv {
namespace {
QJsonObject prepared(const QJsonObject &document) {
 auto d=datums::state(document);if(!d.contains("axes"))d.insert("axes",QJsonArray{});if(!d.contains("levels"))d.insert("levels",QJsonArray{});return d;
}
bool failDatum(QString *error,const QString &text) {if(error)*error=text;return false;}
}
QJsonArray Document::constructionAxes() const {return datums::state(data()).value("axes").toArray();}
QJsonArray Document::elevationLevels() const {return datums::state(data()).value("levels").toArray();}
QString Document::workingLevelId() const {return datums::state(data()).value("activeLevel").toString();}
double Document::constructionElevation() const {
 for(const auto &v:elevationLevels()) {const auto l=v.toObject();if(l.value("id").toString()==workingLevelId())return l.value("elevation").toDouble();}return 0;
}
bool Document::editDatums(QJsonObject datumState,const QString &label,QString *error) {
 auto next=data();next.insert("version",std::max(4,next.value("version").toInt()));next.insert("datums",datumState);
 if(!datums::validate(next,error))return false;
 edit(next,label,selection());return true;
}
bool Document::setConstructionAxis(QString id,QString name,QPointF originMm,double angle,bool visible,QString *error) {
 if(!std::isfinite(angle) || !std::isfinite(originMm.x()) || !std::isfinite(originMm.y()))return failDatum(error,"Axis coordinates and angle must be finite.");
 auto d=prepared(data());auto axes=d.value("axes").toArray();qsizetype index=-1;
 if(!id.isEmpty()) {for(qsizetype i=0;i<axes.size();++i)if(axes[i].toObject().value("id").toString()==id)index=i;if(index<0)return failDatum(error,"Select an existing axis.");}
 auto axis=index>=0?axes[index].toObject():QJsonObject{};
 if(id.isEmpty())id=QUuid::createUuid().toString(QUuid::WithoutBraces);
 angle=std::fmod(angle,180.0);if(angle<0)angle+=180.0;
 axis.insert("id",id);axis.insert("name",name.trimmed());axis.insert("origin",jsonPoint(originMm/1000));axis.insert("angle",angle);axis.insert("visible",visible);
 if(index<0)axes.append(axis);else axes[index]=axis;d.insert("axes",axes);
 return editDatums(d,index<0?"Add construction axis":"Edit construction axis",error);
}
bool Document::removeConstructionAxis(const QString &id,QString *error) {
 auto d=prepared(data());auto axes=d.value("axes").toArray();
 for(qsizetype i=0;i<axes.size();++i)if(axes[i].toObject().value("id").toString()==id){axes.removeAt(i);d.insert("axes",axes);return editDatums(d,"Delete construction axis",error);}
 return failDatum(error,"Select an existing axis.");
}
bool Document::setElevationLevel(QString id,QString name,double elevationMm,QString *error) {
 if(!std::isfinite(elevationMm))return failDatum(error,"Level elevation must be finite.");
 auto d=prepared(data());auto levels=d.value("levels").toArray();qsizetype index=-1;
 if(!id.isEmpty()){for(qsizetype i=0;i<levels.size();++i)if(levels[i].toObject().value("id").toString()==id)index=i;if(index<0)return failDatum(error,"Select an existing level.");}
 auto level=index>=0?levels[index].toObject():QJsonObject{};if(id.isEmpty())id=QUuid::createUuid().toString(QUuid::WithoutBraces);
 level.insert("id",id);level.insert("name",name.trimmed());level.insert("elevation",elevationMm/1000);
 if(index<0)levels.append(level);else levels[index]=level;d.insert("levels",levels);
 return editDatums(d,index<0?"Add elevation level":"Edit elevation level",error);
}
bool Document::removeElevationLevel(const QString &id,QString *error) {
 auto d=prepared(data());auto levels=d.value("levels").toArray();
 for(qsizetype i=0;i<levels.size();++i)if(levels[i].toObject().value("id").toString()==id){levels.removeAt(i);d.insert("levels",levels);if(d.value("activeLevel").toString()==id)d.remove("activeLevel");return editDatums(d,"Delete elevation level",error);}
 return failDatum(error,"Select an existing level.");
}
bool Document::setWorkingLevel(const QString &id,QString *error) {
 if(id==workingLevelId())return true;
 auto d=prepared(data());d.insert("activeLevel",id);return editDatums(d,"Set working level",error);
}
}

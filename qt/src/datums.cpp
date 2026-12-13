#include "datums.hpp"
#include "drafting.hpp"
#include <QSet>
#include <cmath>
#include <numbers>
#include <limits>
namespace kriv::datums {
namespace {
bool fail(QString *error,const QString &text) { if(error)*error=text; return false; }
bool numeric(const QJsonObject &o,const char *key,double maximum) {
 const auto value=o.value(key);return value.isDouble() && std::isfinite(value.toDouble()) && std::abs(value.toDouble())<=maximum;
}
}
QJsonObject state(const QJsonObject &document) { return document.value("datums").toObject(); }
QPointF origin(const QJsonObject &axis) {
 const auto p=axis.value("origin").toArray();return p.size()==2?QPointF(p[0].toDouble(),p[1].toDouble()):QPointF{};
}
QPointF direction(const QJsonObject &axis) {
 const double a=axis.value("angle").toDouble()*std::numbers::pi/180.0;return {std::cos(a),std::sin(a)};
}
bool validate(const QJsonObject &document,QString *error) {
 if(!document.contains("datums"))return true;
 if(document.value("version").toInt()<4 || !document.value("datums").isObject())return fail(error,"Construction datums require a version 4 .kriv document.");
 const auto d=state(document);
 if(!d.value("axes").isArray() || !d.value("levels").isArray())return fail(error,"Construction axes and levels must be arrays.");
 const auto axes=d.value("axes").toArray(),levels=d.value("levels").toArray();
 if(axes.size()>128 || levels.size()>128)return fail(error,"A document supports up to 128 axes and 128 levels.");
 QSet<QString> ids,levelIds;
 for(const auto &collection:{axes,levels}) {
  QSet<QString> names;
  for(const auto &entry:collection) {
   if(!entry.isObject())return fail(error,"A datum must be an object.");
   const auto o=entry.toObject();const auto id=o.value("id").toString(),name=o.value("name").toString();
   if(id.isEmpty() || id.size()>80 || ids.contains(id))return fail(error,"Datum identities must be nonempty and unique.");
   if(!o.value("name").isString() || name.trimmed().isEmpty() || name.size()>32 || name!=name.trimmed() || name.contains('\n') || name.contains('\r') || names.contains(name.toCaseFolded()))return fail(error,"Datum names must be unique, single-line and 1–32 characters.");
   ids.insert(id);names.insert(name.toCaseFolded());
  }
 }
 for(const auto &entry:axes) {
  const auto o=entry.toObject();const auto p=o.value("origin").toArray();
  if(!o.value("origin").isArray() || p.size()!=2 || !p[0].isDouble() || !p[1].isDouble() || !std::isfinite(p[0].toDouble()) || !std::isfinite(p[1].toDouble()) || std::abs(p[0].toDouble())>1000 || std::abs(p[1].toDouble())>1000 || !numeric(o,"angle",180) || o.value("angle").toDouble()<0 || o.value("angle").toDouble()>=180 || !o.value("visible").isBool())return fail(error,"An axis needs finite X/Z coordinates within 1000 m, an angle from 0 to 180 degrees, and visibility.");
 }
 for(const auto &entry:levels) {
  const auto o=entry.toObject();if(!numeric(o,"elevation",1000))return fail(error,"Level elevations must be finite and within ±1000 m.");levelIds.insert(o.value("id").toString());
 }
 if(d.contains("activeLevel") && (!d.value("activeLevel").isString() || (!d.value("activeLevel").toString().isEmpty() && !levelIds.contains(d.value("activeLevel").toString()))))return fail(error,"The working level does not exist.");
 return true;
}
std::optional<QLineF> clippedAxis(const QJsonObject &axis,QRectF bounds) {
 const auto p=origin(axis),v=direction(axis);double lo=-std::numeric_limits<double>::infinity(),hi=-lo;
 for(int dim=0;dim<2;++dim) {
  const double x=dim?p.y():p.x(),d=dim?v.y():v.x(),a=dim?bounds.top():bounds.left(),b=dim?bounds.bottom():bounds.right();
  if(std::abs(d)<1e-12) {if(x<a || x>b)return {};}
  else {const double t0=(a-x)/d,t1=(b-x)/d;lo=std::max(lo,std::min(t0,t1));hi=std::min(hi,std::max(t0,t1));}
 }
 if(!std::isfinite(lo) || !std::isfinite(hi) || lo>hi)return {};
 return QLineF(p+v*lo,p+v*hi);
}
std::optional<Hit> snap(const QJsonArray &axes,QPointF cursor,double aperture) {
 if(!std::isfinite(cursor.x()) || !std::isfinite(cursor.y()) || !std::isfinite(aperture) || aperture<=0)return {};
 std::optional<Hit> best;double score=std::numeric_limits<double>::infinity();
 const auto consider=[&](Hit hit) {
  const double distance=drafting::length(hit.point-cursor);if(!std::isfinite(distance) || distance>aperture)return;
  const double candidate=distance-(hit.intersection?aperture*.15:0.0);
  if(candidate<score) {score=candidate;best=std::move(hit);}
 };
 for(qsizetype i=0;i<axes.size();++i) {
  const auto a=axes[i].toObject();if(!a.value("visible").toBool())continue;
  const auto p=origin(a),v=direction(a);
  consider({p+v*QPointF::dotProduct(cursor-p,v),{a.value("id").toString()},{a.value("name").toString()},false});
  for(auto j=i+1;j<axes.size();++j) {
   const auto b=axes[j].toObject();if(!b.value("visible").toBool())continue;
   const auto q=origin(b),w=direction(b);const double denominator=drafting::cross(v,w);
   if(std::abs(denominator)<1e-10)continue;
   const auto at=p+v*(drafting::cross(q-p,w)/denominator);
   consider({at,{a.value("id").toString(),b.value("id").toString()},{a.value("name").toString(),b.value("name").toString()},true});
  }
 }
 return best;
}
}

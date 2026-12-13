#include "sketch.hpp"
#include "bridge.hpp"
#include <QJsonObject>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace kriv {
QPolygonF readSketchPoints(const QJsonArray &data) {
    QPolygonF points;
    if (data.size()<3 || data.size()>32) return points;
    for (const auto &value : data) {
        const auto pair=value.toArray();
        if (pair.size()!=2 || !pair[0].isDouble() || !pair[1].isDouble()) return {};
        const QPointF p(pair[0].toDouble(),pair[1].toDouble());
        if (!std::isfinite(p.x()) || !std::isfinite(p.y()) || std::abs(p.x())>60000 || std::abs(p.y())>60000)
            return {};
        points.append(p);
    }
    return points;
}
QJsonArray writeSketchPoints(const QPolygonF &points) {
    QJsonArray data;
    for (const auto &p : points) data.append(QJsonArray{p.x(),p.y()});
    return data;
}
std::optional<SolvedSketch> solveSketch(const QPolygonF &points,const QJsonArray &constraints,QString *error) {
    using namespace kriv_gcs;
    auto fail=[error](const QString &message)->std::optional<SolvedSketch> {
        if (error) *error=message;
        return std::nullopt;
    };
    if (points.size()<3 || points.size()>32 || constraints.size()>96)
        return fail("Use 3–32 sketch vertices and at most 96 constraints.");
    std::vector<Point> positions;
    for (const auto &p : points) positions.push_back({p.x(),p.y()});
    std::vector<Constraint> input;
    const std::array kinds{"horizontal","vertical","length","parallel","perpendicular","equal","fix"};
    for (const auto &value : constraints) {
        const auto c=value.toObject();
        const auto type=c.value("type").toString();
        const auto kind=std::find_if(kinds.cbegin(),kinds.cend(),[&](const char *name){return type==name;});
        if (kind==kinds.cend()) return fail("The sketch contains an unsupported constraint.");
        Constraint source{static_cast<Kind>(kind-kinds.cbegin()),c.value("a").toInt(-1),c.value("b").toInt(-1),
                          c.value("x").toDouble(),c.value("y").toDouble()};
        if (source.kind==Kind::Length && (!c.value("x").isDouble() || source.x<.02 || source.x>60000))
            return fail("Set a driving length between 0.02 and 60,000 mm.");
        if (source.kind==Kind::Fix && (!c.value("x").isDouble() || !c.value("y").isDouble() ||
                                     std::abs(source.x)>60000 || std::abs(source.y)>60000))
            return fail("Set a valid fixed point in the sketch frame.");
        input.push_back(source);
    }
    const auto result=kriv_planegcs_v1(positions.data(),positions.size(),input.data(),input.size());
    if (result.status!=Status::Solved) {
        const auto row=result.constraint>0?QString(" (check row %1)").arg(result.constraint):QString();
        if (result.status==Status::Redundant) return fail("Redundant constraint"+row+".");
        if (result.status==Status::Inconsistent) return fail("Constraints have no consistent solution"+row+".");
        return fail("Invalid sketch constraint"+row+".");
    }
    QPolygonF solved;
    for (const auto &p : positions) {
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || std::abs(p.x)>60000 || std::abs(p.y)>60000)
            return fail("The solved sketch lies outside the supported coordinate range.");
        solved.append({p.x,p.y});
    }
    return SolvedSketch{solved,result.degreesOfFreedom};
}
}

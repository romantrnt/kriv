// SPDX-License-Identifier: LGPL-2.1-or-later
#include "bridge.hpp"
#include "GCS.h"
#include <cmath>
#include <vector>

using namespace kriv_gcs;

Result kriv_planegcs_v1(Point *points,std::size_t count,
                       const Constraint *constraints,std::size_t size) noexcept {
    if (!points || count<3 || count>32 || size>96 || (size && !constraints))
        return {Status::Invalid,-1,0};
    if (!size) return {Status::Solved,static_cast<int>(count*2),0};
    try {
        std::vector<Point> solution(points,points+count);
        std::vector<Constraint> targets(constraints,constraints+size);
        std::vector<GCS::Point> vertices(count);
        GCS::VEC_pD unknowns;
        for (std::size_t i=0;i<count;++i) {
            auto &[x,y]=solution[i];
            if (!std::isfinite(x) || !std::isfinite(y)) return {Status::Invalid,-1,0};
            vertices[i].x=&x;
            vertices[i].y=&y;
            unknowns.push_back(&x);
            unknowns.push_back(&y);
        }
        std::vector<GCS::Line> edges(count);
        for (std::size_t i=0;i<count;++i) {
            edges[i].p1=vertices[i];
            edges[i].p2=vertices[(i+1)%count];
        }
        GCS::System system;
        system.debugMode=GCS::NoDebug;
        for (std::size_t i=0;i<size;++i) {
            auto &c=targets[i];
            const int tag=i+1;
            if (c.first<0 || std::size_t(c.first)>=count)
                return {Status::Invalid,-1,tag};
            auto &edge=edges[c.first];
            switch (c.kind) {
            case Kind::Horizontal: system.addConstraintHorizontal(edge,tag); break;
            case Kind::Vertical: system.addConstraintVertical(edge,tag); break;
            case Kind::Length:
                if (!std::isfinite(c.x) || c.x<=0) return {Status::Invalid,-1,tag};
                system.addConstraintP2PDistance(edge.p1,edge.p2,&c.x,tag);
                break;
            case Kind::Fix:
                if (!std::isfinite(c.x) || !std::isfinite(c.y)) return {Status::Invalid,-1,tag};
                system.addConstraintCoordinateX(vertices[c.first],&c.x,tag);
                system.addConstraintCoordinateY(vertices[c.first],&c.y,tag);
                break;
            case Kind::Parallel:
            case Kind::Perpendicular:
            case Kind::Equal: {
                if (c.second<0 || std::size_t(c.second)>=count || c.second==c.first)
                    return {Status::Invalid,-1,tag};
                auto &other=edges[c.second];
                if (c.kind==Kind::Parallel) system.addConstraintParallel(edge,other,tag);
                if (c.kind==Kind::Perpendicular) system.addConstraintPerpendicular(edge,other,tag);
                if (c.kind==Kind::Equal) system.addConstraintEqualLength(edge,other,tag);
                break;
            }
            default: return {Status::Invalid,-1,tag};
            }
        }
        system.declareUnknowns(unknowns);
        system.initSolution(GCS::DogLeg);
        const auto status=system.solve();
        system.applySolution();
        for (std::size_t i=0;i<size;++i) {
            const auto error=system.calculateConstraintErrorByTag(i+1);
            if (!std::isfinite(error) || std::abs(error)>1e-5)
                return {Status::Inconsistent,-1,static_cast<int>(i+1)};
        }
        if (status!=GCS::Success && status!=GCS::Converged)
            return {Status::Inconsistent,-1,0};
        GCS::VEC_I tags;
        system.getConflicting(tags);
        if (!tags.empty()) return {Status::Inconsistent,-1,tags.front()};
        system.getRedundant(tags);
        if (!tags.empty()) return {Status::Redundant,-1,tags.front()};
        system.getPartiallyRedundant(tags);
        if (!tags.empty()) return {Status::Redundant,-1,tags.front()};
        std::copy(solution.begin(),solution.end(),points);
        return {Status::Solved,system.dofsNumber(),0};
    } catch (...) {
        return {Status::Invalid,-1,0};
    }
}

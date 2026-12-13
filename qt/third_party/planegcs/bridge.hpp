// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include <cstddef>
#include "kriv_planegcs_export.hpp"

namespace kriv_gcs {
struct Point {
    double x, y;
};
enum class Kind : int { Horizontal, Vertical, Length, Parallel, Perpendicular, Equal, Fix };
struct Constraint {
    Kind kind;
    int first, second;
    double x, y;
};
enum class Status : int { Solved, Inconsistent, Redundant, Invalid };
struct Result {
    Status status;
    int degreesOfFreedom;
    int constraint; // One-based tag, zero when the solver cannot isolate one constraint.
};
}

extern "C" KRIV_PLANEGCS_EXPORT kriv_gcs::Result
kriv_planegcs_v1(kriv_gcs::Point *points, std::size_t count,
                const kriv_gcs::Constraint *constraints, std::size_t size) noexcept;

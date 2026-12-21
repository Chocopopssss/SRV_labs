#pragma once

#include "position.hpp"

#include <cmath>
#include <string>
#include <vector>

struct ValidationResult {
    bool ok{ true };
    std::string reason;
    double dx{ 0.0 };
    double expected_dx{ 0.0 };
};

inline ValidationResult validate_snapshot(
    const std::vector<Position>& snap,
    double h,
    double eps = 1e-9) {
    if (snap.empty()) {
        return { true, "", 0.0, 0.0 };
    }

    const double x_min = -eps;
    const double x_max = 4.0 + eps;

    for (std::size_t i = 0; i < snap.size(); ++i) {
        const Position& p = snap[i];
        if (!std::isfinite(p.x) || !std::isfinite(p.y)) {
            return { false, "Non-finite coordinates", 0.0, 0.0 };
        }
        if (p.x < x_min || p.x > x_max) {
            return { false, "X out of range [0, 4]", 0.0, 0.0 };
        }
        const double expected_y = parabola_y(p.x);
        if (std::fabs(p.y - expected_y) > eps) {
            return { false, "Parabola mismatch", 0.0, 0.0 };
        }
        if (i > 0) {
            const double dx = p.x - snap[i - 1].x;
            const double expected_dx = -h;
            if (std::fabs(dx - expected_dx) > eps) {
                return { false, "Step mismatch", dx, expected_dx };
            }
        }
    }

    return { true, "", 0.0, 0.0 };
}
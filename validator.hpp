#pragma once
#include "position.hpp"
#include <cmath>
#include <string>
#include <vector>

struct ValidationResult {
    bool ok = true;
    std::string reason;
};

inline ValidationResult validate_snapshot(
    const std::vector<Position>& snap,
    double step_h,
    double eps = 1e-9
) {
    if (snap.empty()) {
        return { true, "" };
    }

    for (size_t idx = 0; idx < snap.size(); ++idx) {
        const auto& p = snap[idx];
        if (!std::isfinite(p.x) || !std::isfinite(p.y)) {
            return { false, "Non-finite coordinate at index " + std::to_string(idx) };
        }
        if (p.x < -eps || p.x > 4.0 + eps) {
            return { false, "x out of [0, 4] at index " + std::to_string(idx) };
        }
        double expected_y = -(p.x * p.x) + 4.0 * p.x;
        if (std::fabs(p.y - expected_y) > eps) {
            return { false, "Parabola equation mismatch at index " + std::to_string(idx) };
        }
        if (idx > 0) {
            double dx = p.x - snap[idx - 1].x; // в LIFO-стеке ожидается -step_h
            if (std::fabs(dx - (-step_h)) > eps) {
                return { false, "Step mismatch dx=" + std::to_string(dx) +
                                " expected=" + std::to_string(-step_h) };
            }
        }
    }
    return { true, "" };
}
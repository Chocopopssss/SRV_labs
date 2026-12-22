#pragma once

#include "position.hpp"

#include <cmath>
#include <cstddef>
#include <string>

struct ValidationResult {
    bool ok{ true };
    std::string reason;
    double dx{ 0.0 };
    double expected_dx{ 0.0 };
};

// Потоковая проверка цепочки узлов без копирования снимка в std::vector.
template <typename Node>
inline ValidationResult validate_chain(
    const Node* head,
    double h,
    double eps = 1e-9) {
    if (head == nullptr) {
        return { true, "", 0.0, 0.0 };
    }

    const double x_min = -eps;
    const double x_max = 4.0 + eps;
    const double expected_dx = -h;

    bool has_prev = false;
    double prev_x = 0.0;

    for (const Node* cur = head; cur != nullptr; cur = cur->next) {
        const Position& p = cur->value;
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
        if (has_prev) {
            const double dx = p.x - prev_x;
            if (std::fabs(dx - expected_dx) > eps) {
                return { false, "Step mismatch", dx, expected_dx };
            }
        }
        prev_x = p.x;
        has_prev = true;
    }

    return { true, "", 0.0, 0.0 };
}
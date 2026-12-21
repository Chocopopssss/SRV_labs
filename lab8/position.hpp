#pragma once

#include <cmath>

struct Position {
    double x{ 0.0 };
    double y{ 0.0 };
};

inline double parabola_y(double x) noexcept {
    return -(x * x) + 4.0 * x;
}
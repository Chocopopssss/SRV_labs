#pragma once
#include <cmath>

struct Position {
    double x = 0.0;
    double y = 0.0;
};

inline Position make_parabola_point(int i, int N) {
    double x = (4.0 * static_cast<double>(i)) / static_cast<double>(N);
    double y = -(x * x) + 4.0 * x;
    return Position{ x, y };
}
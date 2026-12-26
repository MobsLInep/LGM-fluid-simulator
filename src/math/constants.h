#pragma once
#include <array>
#include "math/vector.h"

namespace lbm {

inline constexpr double cs2 = 1.0 / 3.0;
inline constexpr std::array<double, 9> w = {4.0 / 9.0,
                                             1.0 / 9.0, 1.0 / 9.0, 1.0 / 9.0, 1.0 / 9.0,
                                             1.0 / 36.0, 1.0 / 36.0, 1.0 / 36.0, 1.0 / 36.0};

inline constexpr std::array<Vector2D, 9> c = {
    Vector2D{0.0, 0.0},
    Vector2D{1.0, 0.0}, Vector2D{0.0, 1.0}, Vector2D{-1.0, 0.0}, Vector2D{0.0, -1.0},
    Vector2D{1.0, 1.0}, Vector2D{-1.0, 1.0}, Vector2D{-1.0, -1.0}, Vector2D{1.0, -1.0}
};

inline constexpr std::array<int, 9> opposite = {0, 3, 4, 1, 2, 7, 8, 5, 6};

// The 3D lattice: rest, the 6 faces and the 12 edges of a cube. Each direction
// is followed by its opposite.
namespace d3q19 {

inline constexpr std::array<double, 19> w = {
    1.0 / 3.0,
    1.0 / 18.0, 1.0 / 18.0, 1.0 / 18.0, 1.0 / 18.0, 1.0 / 18.0, 1.0 / 18.0,
    1.0 / 36.0, 1.0 / 36.0, 1.0 / 36.0, 1.0 / 36.0, 1.0 / 36.0, 1.0 / 36.0,
    1.0 / 36.0, 1.0 / 36.0, 1.0 / 36.0, 1.0 / 36.0, 1.0 / 36.0, 1.0 / 36.0};

inline constexpr std::array<Vector3D, 19> c = {
    Vector3D{0.0, 0.0, 0.0},
    Vector3D{1.0, 0.0, 0.0}, Vector3D{-1.0, 0.0, 0.0},
    Vector3D{0.0, 1.0, 0.0}, Vector3D{0.0, -1.0, 0.0},
    Vector3D{0.0, 0.0, 1.0}, Vector3D{0.0, 0.0, -1.0},
    Vector3D{1.0, 1.0, 0.0}, Vector3D{-1.0, -1.0, 0.0},
    Vector3D{1.0, -1.0, 0.0}, Vector3D{-1.0, 1.0, 0.0},
    Vector3D{1.0, 0.0, 1.0}, Vector3D{-1.0, 0.0, -1.0},
    Vector3D{1.0, 0.0, -1.0}, Vector3D{-1.0, 0.0, 1.0},
    Vector3D{0.0, 1.0, 1.0}, Vector3D{0.0, -1.0, -1.0},
    Vector3D{0.0, 1.0, -1.0}, Vector3D{0.0, -1.0, 1.0}
};

inline constexpr std::array<int, 19> opposite = {0, 2, 1, 4, 3, 6, 5, 8, 7, 10, 9, 12, 11, 14, 13, 16, 15, 18, 17};

}

}


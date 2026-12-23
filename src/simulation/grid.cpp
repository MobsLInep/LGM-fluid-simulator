#include "simulation/grid.h"

namespace lbm {

std::array<double, 9> equilibrium(double rho, const Vector2D& u) {
    std::array<double, 9> feq{};
    const double uu = u.dot(u);
    for (std::size_t k = 0; k < 9; ++k) {
        const double cu = c[k].dot(u);
        feq[k] = w[k] * rho * (1.0 + cu / cs2 + 0.5 * (cu * cu) / (cs2 * cs2) - 0.5 * uu / cs2);
    }
    return feq;
}

LBMGrid::LBMGrid(int width_, int height_) : W(width_), H(height_) {
    const std::size_t cells = static_cast<std::size_t>(W) * static_cast<std::size_t>(H);
    fA.assign(cells * 9, 0.0);
    fB.assign(cells * 9, 0.0);
    is_wall.assign(cells, 0);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) setCell(x, y, 1.0, {});
}

void LBMGrid::setCell(int x, int y, double rho, const Vector2D& u) {
    const auto feq = equilibrium(rho, u);
    for (int k = 0; k < 9; ++k) fA[idx(x, y, k)] = fB[idx(x, y, k)] = feq[static_cast<std::size_t>(k)];
}

void LBMGrid::setWall(int x, int y, bool wall) { is_wall[cell(x, y)] = wall ? 1 : 0; }

double LBMGrid::density(int x, int y) const {
    double rho = 0.0;
    for (int k = 0; k < 9; ++k) rho += fA[idx(x, y, k)];
    return rho;
}

Vector2D LBMGrid::momentum(int x, int y) const {
    Vector2D j;
    for (int k = 0; k < 9; ++k) j += c[static_cast<std::size_t>(k)] * fA[idx(x, y, k)];
    return j;
}

}

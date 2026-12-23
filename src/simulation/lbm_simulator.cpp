#include "simulation/lbm_simulator.h"
#include <string>

namespace lbm {

namespace {

// Below this many cells, starting threads costs more than it saves.
constexpr int kParallelCells = 32768;

}

std::array<double, 9> equilibrium(double rho, const Vector2D& u) {
    std::array<double, 9> feq{};
    const double uu = u.dot(u);
    for (std::size_t k = 0; k < 9; ++k) {
        const double cu = c[k].dot(u);
        feq[k] = w[k] * rho * (1.0 + cu / cs2 + 0.5 * (cu * cu) / (cs2 * cs2) - 0.5 * uu / cs2);
    }
    return feq;
}

bool LBMSimulator::initialize(const SimulationConfig& cfg) {
    std::string error;
    if (!cfg.validate(error)) return false;
    config = cfg;
    force = {};
    stride = static_cast<std::size_t>(cfg.width) + 2;
    const std::size_t cells = stride * (static_cast<std::size_t>(cfg.height) + 2);
    // The gap keeps the nine arrays from landing on the same cache sets.
    spacing = cells + 72;
    now.assign(9 * spacing, 0.0);
    for (std::size_t k = 0; k < 9; ++k)
        for (std::size_t i = 0; i < cells; ++i) now[slot(i, k)] = w[k];
    next = now;
    walls.assign(cells, 0);
    wallVelocity.assign(cells, Vector2D{});
    wallsChanged = true;

    if (!cfg.periodicY) {
        for (int x = 0; x < cfg.width; ++x) {
            setWall(x, 0, true);
            setWall(x, cfg.height - 1, true);
        }
    }
    if (cfg.inflow > 0.0) {
        // The inflow column is a wall moving at the inflow velocity: its
        // bounce-back adds exactly the momentum of the entering fluid.
        for (int y = 0; y < cfg.height; ++y)
            if (!isWall(0, y)) setWall(0, y, true, {cfg.inflow, 0.0});
    }
    return true;
}

bool LBMSimulator::isEditable(int x, int y) const {
    const int mx = config.inflow > 0.0 ? 1 : 0, my = config.periodicY ? 0 : 1;
    return x >= mx && x < width() - mx && y >= my && y < height() - my;
}

void LBMSimulator::setBodyForce(const Vector2D& f) { force = f; }

void LBMSimulator::setWall(int x, int y, bool wall, const Vector2D& velocity) {
    if (x < 0 || y < 0 || x >= width() || y >= height()) return;
    if (isWall(x, y) != wall) setCell(x, y, 1.0, {});
    walls[cell(x, y)] = wall ? 1 : 0;
    wallVelocity[cell(x, y)] = wall ? velocity : Vector2D{};
    wallsChanged = true;
}

void LBMSimulator::addObstacle(int cx, int cy, int r) {
    for (int y = cy - r; y <= cy + r; ++y)
        for (int x = cx - r; x <= cx + r; ++x)
            if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r) setWall(x, y, true);
}

void LBMSimulator::setCell(int x, int y, double rho, const Vector2D& u) {
    const auto feq = equilibrium(rho, u);
    for (std::size_t k = 0; k < 9; ++k) now[slot(cell(x, y), k)] = feq[k];
}

void LBMSimulator::addImpulse(int x, int y, const Vector2D& du) {
    if (x < 0 || y < 0 || x >= width() || y >= height() || isWall(x, y)) return;
    setCell(x, y, density(x, y), velocity(x, y) + du);
}

double LBMSimulator::density(int x, int y) const {
    double rho = 0.0;
    for (std::size_t k = 0; k < 9; ++k) rho += now[slot(cell(x, y), k)];
    return rho;
}

Vector2D LBMSimulator::velocity(int x, int y) const {
    if (isWall(x, y)) return wallVelocity[cell(x, y)];
    Vector2D j;
    for (std::size_t k = 0; k < 9; ++k) j += c[k] * now[slot(cell(x, y), k)];
    return j / density(x, y);
}

double LBMSimulator::totalMass() const {
    double mass = 0.0;
    for (int y = 0; y < height(); ++y)
        for (int x = 0; x < width(); ++x)
            if (!isWall(x, y)) mass += density(x, y);
    return mass;
}

// Collides every cell and writes the results straight into its neighbours. Wall
// cells are treated like fluid here, which keeps the loop free of branches;
// bounceBack() then replaces what they sent out.
void LBMSimulator::collideAndStream() {
    const double omega = 1.0 / config.tau;
    std::array<double, 9> F;
    for (std::size_t k = 0; k < 9; ++k) F[k] = w[k] / cs2 * c[k].dot(force);
    const double F0 = F[0], F1 = F[1], F2 = F[2], F3 = F[3], F4 = F[4], F5 = F[5], F6 = F[6], F7 = F[7], F8 = F[8];
    const auto row = static_cast<std::ptrdiff_t>(stride);
    const int W = width(), H = height();

#ifdef _OPENMP
#pragma omp parallel for schedule(static) if (W * H >= kParallelCells)
#endif
    for (int y = 0; y < H; ++y) {
        const std::size_t first = cell(0, y);
        const double* __restrict s0 = &now[slot(first, 0)];
        const double* __restrict s1 = &now[slot(first, 1)];
        const double* __restrict s2 = &now[slot(first, 2)];
        const double* __restrict s3 = &now[slot(first, 3)];
        const double* __restrict s4 = &now[slot(first, 4)];
        const double* __restrict s5 = &now[slot(first, 5)];
        const double* __restrict s6 = &now[slot(first, 6)];
        const double* __restrict s7 = &now[slot(first, 7)];
        const double* __restrict s8 = &now[slot(first, 8)];
        // Where each direction lands: one cell along c[k].
        double* __restrict d0 = &next[slot(first, 0)];
        double* __restrict d1 = &next[slot(first, 1)] + 1;
        double* __restrict d2 = &next[slot(first, 2)] + row;
        double* __restrict d3 = &next[slot(first, 3)] - 1;
        double* __restrict d4 = &next[slot(first, 4)] - row;
        double* __restrict d5 = &next[slot(first, 5)] + row + 1;
        double* __restrict d6 = &next[slot(first, 6)] + row - 1;
        double* __restrict d7 = &next[slot(first, 7)] - row - 1;
        double* __restrict d8 = &next[slot(first, 8)] - row + 1;
#ifdef LBM_SIMD
#pragma omp simd
#endif
        for (int x = 0; x < W; ++x) {
            const double f0 = s0[x], f1 = s1[x], f2 = s2[x], f3 = s3[x], f4 = s4[x], f5 = s5[x], f6 = s6[x], f7 = s7[x], f8 = s8[x];
            const double rho = f0 + f1 + f2 + f3 + f4 + f5 + f6 + f7 + f8;
            const double inverse = 1.0 / rho;
            const double ux = (f1 - f3 + f5 - f6 - f7 + f8) * inverse;
            const double uy = (f2 - f4 + f5 + f6 - f7 - f8) * inverse;
            const double rest = 1.0 - 1.5 * (ux * ux + uy * uy);
            const double r0 = rho * (4.0 / 9.0), r1 = rho * (1.0 / 9.0), r2 = rho * (1.0 / 36.0);
            const double p = ux + uy, m = ux - uy;
            const double ex = rest + 4.5 * ux * ux, ey = rest + 4.5 * uy * uy;
            const double ep = rest + 4.5 * p * p, em = rest + 4.5 * m * m;
            const auto relax = [omega](double f, double feq, double push) { return f - omega * (f - feq) + push; };
            d0[x] = relax(f0, r0 * rest, F0);
            d1[x] = relax(f1, r1 * (ex + 3.0 * ux), F1);
            d2[x] = relax(f2, r1 * (ey + 3.0 * uy), F2);
            d3[x] = relax(f3, r1 * (ex - 3.0 * ux), F3);
            d4[x] = relax(f4, r1 * (ey - 3.0 * uy), F4);
            d5[x] = relax(f5, r2 * (ep + 3.0 * p), F5);
            d6[x] = relax(f6, r2 * (em - 3.0 * m), F6);
            d7[x] = relax(f7, r2 * (ep - 3.0 * p), F7);
            d8[x] = relax(f8, r2 * (em + 3.0 * m), F8);
        }
    }
}

// Moves what left through one edge back in through the opposite one. Where an
// edge is a wall, an inflow or an outflow, the later passes overwrite it.
void LBMSimulator::wrapEdges() {
    const auto W = static_cast<std::size_t>(width()), H = static_cast<std::size_t>(height());
    for (std::size_t k = 1; k < 9; ++k) {
        double* f = &next[slot(0, k)];
        if (c[k].x > 0) for (std::size_t y = 0; y < H + 2; ++y) f[y * stride + 1] = f[y * stride + W + 1];
        if (c[k].x < 0) for (std::size_t y = 0; y < H + 2; ++y) f[y * stride + W] = f[y * stride];
        if (c[k].y > 0) for (std::size_t x = 1; x <= W; ++x) f[stride + x] = f[(H + 1) * stride + x];
        if (c[k].y < 0) for (std::size_t x = 1; x <= W; ++x) f[H * stride + x] = f[x];
    }
}

// Halfway bounce-back: whatever entered a wall cell returns to where it came
// from, in the opposite direction.
void LBMSimulator::bounceBack() {
    for (const Link& link : links) next[link.to] = next[link.from] + link.push;
    for (const std::size_t i : wallCells)
        for (std::size_t k = 0; k < 9; ++k) next[slot(i, k)] = w[k];
}

void LBMSimulator::findLinks() {
    links.clear();
    wallCells.clear();
    for (int y = 0; y < height(); ++y)
        for (int x = 0; x < width(); ++x) {
            if (!isWall(x, y)) continue;
            const std::size_t wall = cell(x, y);
            wallCells.push_back(wall);
            for (std::size_t k = 1; k < 9; ++k) {
                const int fx = (x - static_cast<int>(c[k].x) + width()) % width();
                const int fy = (y - static_cast<int>(c[k].y) + height()) % height();
                if (isWall(fx, fy)) continue;
                const auto back = static_cast<std::size_t>(opposite[k]);
                links.push_back({slot(wall, k), slot(cell(fx, fy), back), 2.0 * w[back] / cs2 * c[back].dot(wallVelocity[wall])});
            }
        }
    wallsChanged = false;
}

// The last column is held at a fixed pressure, with the velocity of the column
// before it.
void LBMSimulator::updateOutflow() {
    if (config.inflow <= 0.0) return;
    for (int y = 0; y < height(); ++y)
        if (!isWall(width() - 1, y)) setCell(width() - 1, y, 1.0, velocity(width() - 2, y));
}

void LBMSimulator::step(int n) {
    if (wallsChanged) findLinks();
    updateOutflow();
    for (int s = 0; s < n; ++s) {
        collideAndStream();
        wrapEdges();
        bounceBack();
        now.swap(next);
        updateOutflow();
    }
}

}

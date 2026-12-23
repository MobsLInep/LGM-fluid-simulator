#include "simulation/lbm_simulator.h"
#include <algorithm>
#include <cstdlib>
#include <string>
#include <utility>
#ifdef _OPENMP
#include <omp.h>
#endif

namespace lbm {

namespace {

// Below this many cells, starting threads costs more than it saves.
[[maybe_unused]] constexpr int kParallelCells = 32768;

// A strip of rows is advanced several steps while it stays in the processor's
// cache. This is how much memory a strip may use, and the most steps per strip.
constexpr std::size_t kStripBytes = 1200000;
constexpr int kMaxStripSteps = 16;

}

int threadsUsed() {
#ifdef _OPENMP
    static const int threads = std::getenv("OMP_NUM_THREADS") ? omp_get_max_threads() : std::min(4, omp_get_max_threads());
    return threads;
#else
    return 1;
#endif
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
    if (isWall(x, y)) return 1.0;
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

// Collides one row and writes the results straight into the neighbouring cells.
// Wall cells are treated like fluid here, which keeps the loop free of branches.
// What they send out is meaningless, and finishRow() replaces it.
void LBMSimulator::processRow(int y, std::vector<double>& from, std::vector<double>& to) {
    const double omega = 1.0 / config.tau;
    std::array<double, 9> F;
    for (std::size_t k = 0; k < 9; ++k) F[k] = w[k] / cs2 * c[k].dot(force);
    const double F0 = F[0], F1 = F[1], F2 = F[2], F3 = F[3], F4 = F[4], F5 = F[5], F6 = F[6], F7 = F[7], F8 = F[8];
    const auto up = static_cast<std::ptrdiff_t>(stride);
    const int W = width();
    const double* __restrict s0 = row(from, y, 0);
    const double* __restrict s1 = row(from, y, 1);
    const double* __restrict s2 = row(from, y, 2);
    const double* __restrict s3 = row(from, y, 3);
    const double* __restrict s4 = row(from, y, 4);
    const double* __restrict s5 = row(from, y, 5);
    const double* __restrict s6 = row(from, y, 6);
    const double* __restrict s7 = row(from, y, 7);
    const double* __restrict s8 = row(from, y, 8);
    // Where each direction lands: one cell along c[k].
    double* __restrict d0 = row(to, y, 0);
    double* __restrict d1 = row(to, y, 1) + 1;
    double* __restrict d2 = row(to, y, 2) + up;
    double* __restrict d3 = row(to, y, 3) - 1;
    double* __restrict d4 = row(to, y, 4) - up;
    double* __restrict d5 = row(to, y, 5) + up + 1;
    double* __restrict d6 = row(to, y, 6) + up - 1;
    double* __restrict d7 = row(to, y, 7) - up - 1;
    double* __restrict d8 = row(to, y, 8) - up + 1;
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

// Completes a row after it and both its neighbours have been processed: brings
// in what crossed a periodic edge, and reflects what entered a wall.
void LBMSimulator::finishRow(int y, std::vector<double>& f) {
    const int W = width(), H = height();
    for (std::size_t k = 1; k < 9; ++k) {
        double* r = row(f, y, k);
        if (c[k].y > 0 && y == 0) std::copy_n(row(f, H, k) - 1, W + 2, r - 1);
        if (c[k].y < 0 && y == H - 1) std::copy_n(row(f, -1, k) - 1, W + 2, r - 1);
        if (c[k].x > 0) r[0] = r[W];
        if (c[k].x < 0) r[W - 1] = r[-1];
    }
    // Halfway bounce-back: whatever entered a wall cell returns to where it
    // came from, in the opposite direction.
    for (std::size_t i = firstLink[static_cast<std::size_t>(y)]; i < firstLink[static_cast<std::size_t>(y) + 1]; ++i)
        f[links[i].to] = f[links[i].from] + links[i].push;
    applyOutflow(y, f);
}

// The last column is held at a fixed pressure, with the velocity of the column
// before it.
void LBMSimulator::applyOutflow(int y, std::vector<double>& f) {
    const int x = width() - 1;
    if (config.inflow <= 0.0 || isWall(x, y)) return;
    double rho = 0.0;
    Vector2D u;
    if (isWall(x - 1, y)) {
        u = wallVelocity[cell(x - 1, y)];
    } else {
        for (std::size_t k = 0; k < 9; ++k) {
            const double value = f[slot(cell(x - 1, y), k)];
            rho += value;
            u += c[k] * value;
        }
        u /= rho;
    }
    const auto feq = equilibrium(1.0, u);
    for (std::size_t k = 0; k < 9; ++k) f[slot(cell(x, y), k)] = feq[k];
}

// Lists every place where a population passes from fluid into a wall.
void LBMSimulator::findLinks() {
    links.clear();
    firstLink.assign(1, 0);
    for (int y = 0; y < height(); ++y) {
        for (int x = 0; x < width(); ++x) {
            if (isWall(x, y)) continue;
            for (std::size_t k = 1; k < 9; ++k) {
                const int dx = static_cast<int>(c[k].x), dy = static_cast<int>(c[k].y);
                const std::size_t wall = cell((x + dx + width()) % width(), (y + dy + height()) % height());
                if (!walls[wall]) continue;
                // Read it where it landed, which is in a ghost cell if it
                // crossed an edge on the way.
                const std::size_t landed = cell(x + dx, y + dy);
                const auto back = static_cast<std::size_t>(opposite[k]);
                links.push_back({slot(landed, k), slot(cell(x, y), back), 2.0 * w[back] / cs2 * c[back].dot(wallVelocity[wall])});
            }
        }
        firstLink.push_back(links.size());
    }
    wallsChanged = false;
}

// Advances every row by `steps`. A row can take a step once it and both its
// neighbours have finished the step before. So each strip first does all it can
// alone, losing a row at either end with every step. That leaves a gap between
// strips which widens by the same amount, and a second pass fills the gaps.
// Strips never touch each other's data within a pass, so both run in parallel.
//
//     step 3        . . a . . . . b . .
//     step 2        . a a a . . b b b .      a, b: first pass, two strips
//     step 1        a a a a a b b b b b      . : second pass
void LBMSimulator::advance(int steps) {
    const int H = height();
    const int strips = std::max(1, H / std::max(2 * steps, static_cast<int>(kStripBytes / (2 * 9 * sizeof(double) * stride))));
    const auto start = [&](int strip) { return static_cast<int>(static_cast<long long>(H) * strip / strips); };
    const auto advanceRow = [&](int y, int s) {
        auto& from = s % 2 ? next : now;
        auto& to = s % 2 ? now : next;
        if (s > 0) finishRow(y, from);
        processRow(y, from, to);
    };
#ifdef _OPENMP
#pragma omp parallel num_threads(threadsUsed()) if (width() * H >= kParallelCells)
#endif
    {
#ifdef _OPENMP
#pragma omp for schedule(dynamic)
#endif
        for (int i = 0; i < strips; ++i)
            for (int s = 0; s < steps; ++s)
                for (int y = start(i) + s; y < start(i + 1) - s; ++y) advanceRow(y, s);
#ifdef _OPENMP
#pragma omp for schedule(dynamic)
#endif
        for (int i = 0; i < strips; ++i)
            for (int s = 1; s < steps; ++s)
                for (int y = start(i) - s; y < start(i) + s; ++y) advanceRow((y + H) % H, s);
#ifdef _OPENMP
#pragma omp for schedule(static)
#endif
        for (int y = 0; y < H; ++y) finishRow(y, steps % 2 ? next : now);
    }
    if (steps % 2) now.swap(next);
}

void LBMSimulator::step(int n) {
    if (wallsChanged) findLinks();
    for (int y = 0; y < height(); ++y) applyOutflow(y, now);
    const int most = std::clamp(height() / 2, 1, kMaxStripSteps);
    while (n > 0) {
        const int steps = std::min(n, most);
        advance(steps);
        n -= steps;
    }
}

}

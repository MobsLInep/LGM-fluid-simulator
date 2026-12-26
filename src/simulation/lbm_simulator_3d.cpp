#include "simulation/lbm_simulator_3d.h"
#include <algorithm>
#include <string>
#include "simulation/lbm_simulator.h"

namespace lbm {

namespace {

// Below this many cells, starting threads costs more than it saves.
[[maybe_unused]] constexpr std::size_t kParallelCells = 65536;

}

std::array<double, 19> equilibrium3D(double rho, const Vector3D& u) {
    std::array<double, 19> feq{};
    const double uu = u.dot(u);
    for (std::size_t k = 0; k < 19; ++k) {
        const double cu = d3q19::c[k].dot(u);
        feq[k] = d3q19::w[k] * rho * (1.0 + cu / cs2 + 0.5 * (cu * cu) / (cs2 * cs2) - 0.5 * uu / cs2);
    }
    return feq;
}

bool LBMSimulator3D::initialize(const SimulationConfig3D& cfg) {
    std::string error;
    if (!cfg.validate(error)) return false;
    config = cfg;
    force = {};
    odd = false;
    stride = static_cast<std::size_t>(cfg.width) + 2;
    rows = static_cast<std::size_t>(cfg.height) + 2;
    const std::size_t cells = stride * rows * (static_cast<std::size_t>(cfg.depth) + 2);
    // The gap keeps the nineteen arrays from landing on the same cache sets.
    spacing = cells + 144;
    for (std::size_t k = 0; k < 19; ++k) {
        const auto& c = d3q19::c[k];
        offset[k] = static_cast<std::ptrdiff_t>(c.x) +
                    static_cast<std::ptrdiff_t>(stride) * (static_cast<std::ptrdiff_t>(c.y) + static_cast<std::ptrdiff_t>(rows) * static_cast<std::ptrdiff_t>(c.z));
    }
    f.assign(19 * spacing, Real{0});  // fluid at rest with density 1
    walls.assign(cells, 0);
    wallVelocity.assign(cells, Vector3D{});
    wallsChanged = true;

    for (int z = 0; z < cfg.depth; ++z)
        for (int y = 0; y < cfg.height; ++y) {
            const bool closed = (!cfg.periodicY && (y == 0 || y == cfg.height - 1)) || (!cfg.periodicZ && (z == 0 || z == cfg.depth - 1));
            if (closed)
                for (int x = 0; x < cfg.width; ++x) setWall(x, y, z, true);
            else if (cfg.inflow > 0.0)
                // As in 2D, the inflow is a wall moving at the inflow velocity.
                setWall(0, y, z, true, {cfg.inflow, 0.0, 0.0});
        }
    return true;
}

bool LBMSimulator3D::isEditable(int x, int y, int z) const {
    const int mx = config.inflow > 0.0 ? 1 : 0, my = config.periodicY ? 0 : 1, mz = config.periodicZ ? 0 : 1;
    return x >= mx && x < width() - mx && y >= my && y < height() - my && z >= mz && z < depth() - mz;
}

void LBMSimulator3D::setBodyForce(const Vector3D& f_) { force = f_; }

void LBMSimulator3D::setWall(int x, int y, int z, bool wall, const Vector3D& velocity) {
    if (x < 0 || y < 0 || z < 0 || x >= width() || y >= height() || z >= depth()) return;
    if (isWall(x, y, z) != wall) setCell(x, y, z, 1.0, {});
    walls[cell(x, y, z)] = wall ? 1 : 0;
    wallVelocity[cell(x, y, z)] = wall ? velocity : Vector3D{};
    wallsChanged = true;
}

void LBMSimulator3D::addObstacle(int cx, int cy, int cz, int r) {
    for (int z = cz - r; z <= cz + r; ++z)
        for (int y = cy - r; y <= cy + r; ++y)
            for (int x = cx - r; x <= cx + r; ++x)
                if ((x - cx) * (x - cx) + (y - cy) * (y - cy) + (z - cz) * (z - cz) <= r * r) setWall(x, y, z, true);
}

void LBMSimulator3D::setCell(int x, int y, int z, double rho, const Vector3D& u) {
    const auto feq = equilibrium3D(rho, u);
    for (std::size_t k = 0; k < 19; ++k) f[incoming(cell(x, y, z), k)] = static_cast<Real>(feq[k] - d3q19::w[k]);
}

void LBMSimulator3D::addImpulse(int x, int y, int z, const Vector3D& du) {
    if (x < 0 || y < 0 || z < 0 || x >= width() || y >= height() || z >= depth() || isWall(x, y, z)) return;
    setCell(x, y, z, density(x, y, z), velocity(x, y, z) + du);
}

double LBMSimulator3D::density(int x, int y, int z) const {
    if (isWall(x, y, z)) return 1.0;
    double excess = 0.0;
    for (std::size_t k = 0; k < 19; ++k) excess += f[incoming(cell(x, y, z), k)];
    return 1.0 + excess;
}

Vector3D LBMSimulator3D::velocity(int x, int y, int z) const {
    if (isWall(x, y, z)) return wallVelocity[cell(x, y, z)];
    double excess = 0.0;
    Vector3D j;
    for (std::size_t k = 0; k < 19; ++k) {
        const double value = f[incoming(cell(x, y, z), k)];
        excess += value;
        j += d3q19::c[k] * value;
    }
    return j / (1.0 + excess);
}

void LBMSimulator3D::velocityRow(int y, int z, float* __restrict ux, float* __restrict uy, float* __restrict uz) const {
    const int W = width();
    const std::size_t first = cell(0, y, z);
    std::array<const Real*, 19> p;
    for (std::size_t k = 0; k < 19; ++k) p[k] = &f[incoming(first, k)];
#ifdef LBM_SIMD
#pragma omp simd
#endif
    for (int x = 0; x < W; ++x) {
        const Real f1 = p[1][x], f2 = p[2][x], f3 = p[3][x], f4 = p[4][x], f5 = p[5][x], f6 = p[6][x];
        const Real f7 = p[7][x], f8 = p[8][x], f9 = p[9][x], f10 = p[10][x], f11 = p[11][x], f12 = p[12][x];
        const Real f13 = p[13][x], f14 = p[14][x], f15 = p[15][x], f16 = p[16][x], f17 = p[17][x], f18 = p[18][x];
        const Real excess = p[0][x] + f1 + f2 + f3 + f4 + f5 + f6 + f7 + f8 + f9 + f10 + f11 + f12 + f13 + f14 + f15 + f16 + f17 + f18;
        const Real inverse = Real{1} / (Real{1} + excess);
        ux[x] = inverse * (f1 - f2 + f7 - f8 + f9 - f10 + f11 - f12 + f13 - f14);
        uy[x] = inverse * (f3 - f4 + f7 - f8 - f9 + f10 + f15 - f16 + f17 - f18);
        uz[x] = inverse * (f5 - f6 + f11 - f12 - f13 + f14 + f15 - f16 - f17 + f18);
    }
    for (int x = 0; x < W; ++x) {
        const std::size_t i = first + static_cast<std::size_t>(x);
        if (!walls[i]) continue;
        ux[x] = static_cast<float>(wallVelocity[i].x);
        uy[x] = static_cast<float>(wallVelocity[i].y);
        uz[x] = static_cast<float>(wallVelocity[i].z);
    }
}

double LBMSimulator3D::totalMass() const {
    double mass = 0.0;
    for (int z = 0; z < depth(); ++z)
        for (int y = 0; y < height(); ++y)
            for (int x = 0; x < width(); ++x)
                if (!isWall(x, y, z)) mass += density(x, y, z);
    return mass;
}

// Collides one row in place. This is the "AA pattern" of Bailey et al. (2009).
// Every cell reads its nineteen incoming populations and writes its nineteen
// results back to those same places, each into the place that held its
// opposite. No two cells share a place, so rows can run in any order.
//
// It works because the places alternate. On the first step they are the cell's
// own slots, so a result that is about to move along c[k] stays home, in slot
// opposite[k]. That is just where the neighbour along c[k] looks on the second
// step, when incoming() points at the neighbours. What that step writes back
// lands in the neighbours' own slots, and the first case applies again.
//
// Wall cells are treated like fluid, as in 2D, and the links correct it.
void LBMSimulator3D::collideRow(int y, int z) {
    const Real omega = static_cast<Real>(1.0 / config.tau), keep = Real{1} - omega;
    const Real omegaOdd = static_cast<Real>(1.0 / config.oddRelaxation()), keepOdd = Real{1} - omegaOdd;
    std::array<Real, 19> F;
    for (std::size_t k = 0; k < 19; ++k) F[k] = static_cast<Real>(d3q19::w[k] / cs2 * d3q19::c[k].dot(force));
    const int W = width();
    std::array<Real*, 19> p;
    for (std::size_t k = 0; k < 19; ++k) p[k] = &f[incoming(cell(0, y, z), k)];
    Real* const p0 = p[0];
    Real* const p1 = p[1], * const p2 = p[2], * const p3 = p[3], * const p4 = p[4], * const p5 = p[5], * const p6 = p[6];
    Real* const p7 = p[7], * const p8 = p[8], * const p9 = p[9], * const p10 = p[10], * const p11 = p[11], * const p12 = p[12];
    Real* const p13 = p[13], * const p14 = p[14], * const p15 = p[15], * const p16 = p[16], * const p17 = p[17], * const p18 = p[18];
    const Real F1 = F[1], F3 = F[3], F5 = F[5], F7 = F[7], F9 = F[9], F11 = F[11], F13 = F[13], F15 = F[15], F17 = F[17];
#ifdef LBM_SIMD
#pragma omp simd
#endif
    for (int x = 0; x < W; ++x) {
        const Real f0 = p0[x], f1 = p1[x], f2 = p2[x], f3 = p3[x], f4 = p4[x], f5 = p5[x], f6 = p6[x];
        const Real f7 = p7[x], f8 = p8[x], f9 = p9[x], f10 = p10[x], f11 = p11[x], f12 = p12[x];
        const Real f13 = p13[x], f14 = p14[x], f15 = p15[x], f16 = p16[x], f17 = p17[x], f18 = p18[x];
        const Real excess = f0 + f1 + f2 + f3 + f4 + f5 + f6 + f7 + f8 + f9 + f10 + f11 + f12 + f13 + f14 + f15 + f16 + f17 + f18;
        const Real rho = Real{1} + excess, inverse = Real{1} / rho;
        const Real ux = inverse * (f1 - f2 + f7 - f8 + f9 - f10 + f11 - f12 + f13 - f14);
        const Real uy = inverse * (f3 - f4 + f7 - f8 - f9 + f10 + f15 - f16 + f17 - f18);
        const Real uz = inverse * (f5 - f6 + f11 - f12 - f13 + f14 + f15 - f16 - f17 + f18);
        const Real rest = excess - Real{1.5} * rho * (ux * ux + uy * uy + uz * uz);
        const Real swell = omega * Real{4.5} * rho, drift = omegaOdd * Real{3} * rho, still = omega * rest;
        // Two opposite directions at once: `a` moves along the velocity
        // component `u` and `b` against it. The results swap places.
        const auto pair = [=](Real* a, Real* b, Real fa, Real fb, Real weight, Real u, Real push) {
            const Real even = keep * Real{0.5} * (fa + fb) + weight * (still + swell * u * u);
            const Real skew = keepOdd * Real{0.5} * (fa - fb) + weight * drift * u + push;
            b[x] = even + skew;
            a[x] = even - skew;
        };
        constexpr Real r1 = Real{1} / Real{18}, r2 = Real{1} / Real{36};
        p0[x] = keep * f0 + still / Real{3};
        pair(p1, p2, f1, f2, r1, ux, F1);
        pair(p3, p4, f3, f4, r1, uy, F3);
        pair(p5, p6, f5, f6, r1, uz, F5);
        pair(p7, p8, f7, f8, r2, ux + uy, F7);
        pair(p9, p10, f9, f10, r2, ux - uy, F9);
        pair(p11, p12, f11, f12, r2, ux + uz, F11);
        pair(p13, p14, f13, f14, r2, ux - uz, F13);
        pair(p15, p16, f15, f16, r2, uy + uz, F15);
        pair(p17, p18, f17, f18, r2, uy - uz, F17);
    }
}

// Periodic edges. On every second step results land in the ghost cells and have
// to be brought back in. On the others the next step will look for them in the
// ghost cells, so they have to be copied out. Either way only directions that
// point out of the grid are involved. Going out, the ghost layers are filled in
// the order x, y, z, and coming in they are emptied in the order z, y, x, which
// takes care of the edges where two of them meet.
void LBMSimulator3D::wrapX(int y, int z) {
    const int W = width();
    for (std::size_t k = 1; k < 19; ++k) {
        Real* const r = &f[slot(cell(0, y, z), k)];
        if (d3q19::c[k].x > 0) { if (odd) r[W] = r[0]; else r[0] = r[W]; }
        if (d3q19::c[k].x < 0) { if (odd) r[-1] = r[W - 1]; else r[W - 1] = r[-1]; }
    }
}

void LBMSimulator3D::wrapY(int z) {
    const int H = height();
    for (std::size_t k = 1; k < 19; ++k) {
        const double cy = d3q19::c[k].y;
        if (cy == 0) continue;
        Real* const ghost = &f[slot(cell(-1, cy > 0 ? H : -1, z), k)];
        Real* const inner = &f[slot(cell(-1, cy > 0 ? 0 : H - 1, z), k)];
        std::copy_n(odd ? inner : ghost, stride, odd ? ghost : inner);
    }
}

void LBMSimulator3D::wrapZ() {
    const int D = depth();
    for (std::size_t k = 1; k < 19; ++k) {
        const double cz = d3q19::c[k].z;
        if (cz == 0) continue;
        Real* const ghost = &f[slot(cell(-1, -1, cz > 0 ? D : -1), k)];
        Real* const inner = &f[slot(cell(-1, -1, cz > 0 ? 0 : D - 1), k)];
        std::copy_n(odd ? inner : ghost, stride * rows, odd ? ghost : inner);
    }
}

// The last cell of a row is held at a fixed pressure, with the velocity of the
// cell before it.
void LBMSimulator3D::applyOutflow(int y, int z) {
    const int x = width() - 1;
    if (config.inflow <= 0.0 || isWall(x, y, z)) return;
    setCell(x, y, z, 1.0, velocity(x - 1, y, z));
}

// Lists every place where a population passes from fluid into a wall.
void LBMSimulator3D::findLinks() {
    links.clear();
    firstLink.assign(1, 0);
    openX = false;
    const int W = width(), H = height(), D = depth();
    for (int z = 0; z < D; ++z) {
        for (int y = 0; y < H; ++y) {
            openX = openX || (config.inflow <= 0.0 && !(isWall(0, y, z) && isWall(W - 1, y, z)));
            for (int x = 0; x < W; ++x) {
                if (isWall(x, y, z)) continue;
                for (std::size_t k = 1; k < 19; ++k) {
                    // The population that comes back along c[k] is the one that
                    // left in the opposite direction.
                    const int fx = x - static_cast<int>(d3q19::c[k].x), fy = y - static_cast<int>(d3q19::c[k].y), fz = z - static_cast<int>(d3q19::c[k].z);
                    const std::size_t wall = cell((fx + W) % W, (fy + H) % H, (fz + D) % D);
                    if (!walls[wall]) continue;
                    // The wall's slot is in a ghost cell if the edge of the
                    // grid is in between.
                    links.push_back({static_cast<std::uint32_t>(slot(cell(x, y, z), k)),
                                     static_cast<std::uint32_t>(slot(cell(fx, fy, fz), static_cast<std::size_t>(d3q19::opposite[k]))),
                                     static_cast<Real>(2.0 * d3q19::w[k] / cs2 * d3q19::c[k].dot(wallVelocity[wall]))});
                }
            }
        }
        firstLink.push_back(links.size());
    }
    wallsChanged = false;
}

// Halfway bounce-back for one layer: whatever entered a wall cell returns to
// where it came from, in the opposite direction.
void LBMSimulator3D::reflect(int z) {
    for (std::size_t i = firstLink[static_cast<std::size_t>(z)]; i < firstLink[static_cast<std::size_t>(z) + 1]; ++i) {
        const Link& link = links[i];
        if (odd) f[link.outside] = f[link.inside] + link.push;
        else f[link.inside] = f[link.outside] + link.push;
    }
}

// The threads wait for each other at the end of every `omp for` and `omp
// single`. That is expensive when other programs need the processor too, so
// there are as few of them as possible.
void LBMSimulator3D::step(int n) {
    if (wallsChanged) findLinks();
    const int H = height(), D = depth();
    const bool wraps = openX || config.periodicY || config.periodicZ;
#ifdef _OPENMP
#pragma omp parallel num_threads(threadsUsed()) if (cellCount() >= kParallelCells)
#endif
    {
#ifdef _OPENMP
#pragma omp for schedule(static)
#endif
        for (int z = 0; z < D; ++z)
            for (int y = 0; y < H; ++y) applyOutflow(y, z);

        for (int s = 0; s < n; ++s) {
#ifdef _OPENMP
#pragma omp for schedule(static)
#endif
            for (int z = 0; z < D; ++z)
                for (int y = 0; y < H; ++y) collideRow(y, z);

#ifdef _OPENMP
#pragma omp single
#endif
            {
                odd = !odd;
                if (!odd && config.periodicZ) wrapZ();
            }
            if (wraps) {
#ifdef _OPENMP
#pragma omp for schedule(static)
#endif
                for (int z = 0; z < D; ++z) {
                    if (!odd && config.periodicY) wrapY(z);
                    if (openX)
                        for (int y = 0; y < H; ++y) wrapX(y, z);
                    if (odd && config.periodicY) wrapY(z);
                }
#ifdef _OPENMP
#pragma omp single
#endif
                {
                    if (odd && config.periodicZ) wrapZ();
                }
            }

            // Both only touch populations on their way into cells of this layer.
#ifdef _OPENMP
#pragma omp for schedule(static)
#endif
            for (int z = 0; z < D; ++z) {
                reflect(z);
                for (int y = 0; y < H; ++y) applyOutflow(y, z);
            }
        }
    }
}

}

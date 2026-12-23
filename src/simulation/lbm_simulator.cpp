#include "simulation/lbm_simulator.h"
#include <algorithm>

namespace lbm {

bool LBMSimulator::initialize(const SimulationConfig& cfg) {
    std::string error;
    if (!cfg.validate(error)) return false;
    config = cfg;
    force = {};
    g = LBMGrid(cfg.width, cfg.height);
    wallVelocity.assign(g.is_wall.size(), Vector2D{});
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
            if (!g.isWall(0, y)) setWall(0, y, true, {cfg.inflow, 0.0});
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
    if (g.isWall(x, y) != wall) g.setCell(x, y, 1.0, {});
    g.setWall(x, y, wall);
    wallVelocity[g.cell(x, y)] = wall ? velocity : Vector2D{};
}

void LBMSimulator::addObstacle(int cx, int cy, int r) {
    for (int y = cy - r; y <= cy + r; ++y)
        for (int x = cx - r; x <= cx + r; ++x)
            if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r) setWall(x, y, true);
}

void LBMSimulator::setCell(int x, int y, double rho, const Vector2D& u) { g.setCell(x, y, rho, u); }

void LBMSimulator::addImpulse(int x, int y, const Vector2D& du) {
    if (x < 0 || y < 0 || x >= width() || y >= height() || g.isWall(x, y)) return;
    g.setCell(x, y, density(x, y), velocity(x, y) + du);
}

Vector2D LBMSimulator::velocity(int x, int y) const {
    if (g.isWall(x, y)) return wallVelocity[g.cell(x, y)];
    return g.momentum(x, y) / g.density(x, y);
}

double LBMSimulator::totalMass() const {
    double mass = 0.0;
    for (int y = 0; y < height(); ++y)
        for (int x = 0; x < width(); ++x)
            if (!g.isWall(x, y)) mass += g.density(x, y);
    return mass;
}

void LBMSimulator::collide() {
    const double omega = 1.0 / config.tau;
    for (int y = 0; y < height(); ++y) {
        for (int x = 0; x < width(); ++x) {
            if (g.isWall(x, y)) continue;
            if (isOutflow(x)) {
                // Fixed pressure, velocity copied from the cell upstream.
                const auto out = equilibrium(1.0, velocity(x - 1, y));
                for (int k = 0; k < 9; ++k) g.fA[g.idx(x, y, k)] = g.fB[g.idx(x, y, k)] = out[static_cast<std::size_t>(k)];
                continue;
            }
            const double rho = g.density(x, y);
            const Vector2D u = g.momentum(x, y) / rho;
            const auto feq = equilibrium(rho, u);
            for (int k = 0; k < 9; ++k) {
                const auto i = static_cast<std::size_t>(k);
                const double fin = g.fA[g.idx(x, y, k)];
                const double forcing = w[i] / cs2 * c[i].dot(force);
                g.fB[g.idx(x, y, k)] = fin - omega * (fin - feq[i]) + forcing;
            }
        }
    }
}

void LBMSimulator::stream() {
    std::vector<double> next(g.fA.size());
    for (int y = 0; y < height(); ++y) {
        for (int x = 0; x < width(); ++x) {
            for (int k = 0; k < 9; ++k) {
                const std::size_t dst = g.idx(x, y, k);
                if (g.isWall(x, y) || isOutflow(x)) { next[dst] = g.fA[dst]; continue; }
                const auto i = static_cast<std::size_t>(k);
                const int nx = (x - static_cast<int>(c[i].x) + width()) % width();
                const int ny = (y - static_cast<int>(c[i].y) + height()) % height();
                if (g.isWall(nx, ny)) {
                    // Halfway bounce-back, plus the momentum a moving wall adds.
                    const double push = 2.0 * w[i] / cs2 * c[i].dot(wallVelocity[g.cell(nx, ny)]);
                    next[dst] = g.fB[g.idx(x, y, opposite[i])] + push;
                } else {
                    next[dst] = g.fB[g.idx(nx, ny, k)];
                }
            }
        }
    }
    g.fA.swap(next);
}

void LBMSimulator::step(int n) {
    for (int s = 0; s < n; ++s) {
        collide();
        stream();
    }
}

}

#pragma once
#include <algorithm>
#include <cmath>
#include "simulation/lbm_simulator.h"

namespace lbm::test {

inline constexpr double kPi = 3.14159265358979323846;

struct ChannelResult {
    double l2Error;    // relative to the exact parabola, nothing rescaled
    double peakRatio;  // measured peak over the exact peak F H^2 / (8 nu)
    bool steady;
};

// Channel with H fluid cells between two walls, driven by a body force chosen
// so that the exact peak speed is `peak`. Runs until the flow stops changing.
inline ChannelResult runChannel(int H, double tau, double peak) {
    SimulationConfig cfg;
    cfg.width = 4;
    cfg.height = H + 2;
    cfg.tau = tau;
    LBMSimulator sim;
    if (!sim.initialize(cfg)) return {1.0, 0.0, false};
    const double force = 8.0 * cfg.viscosity() * peak / (H * H);
    sim.setBodyForce({force, 0.0});

    bool steady = false;
    double last = 0.0;
    for (int block = 0; block < 500 && !steady; ++block) {
        sim.step(1000);
        const double now = sim.velocity(1, cfg.height / 2).x;
        steady = std::abs(now - last) < 1e-10 * std::abs(now);
        last = now;
    }

    double diff = 0.0, ref = 0.0, top = 0.0;
    for (int y = 1; y <= H; ++y) {
        const double d = y - 0.5;  // distance from the wall surface
        const double exact = force * d * (H - d) / (2.0 * cfg.viscosity());
        const double u = sim.velocity(1, y).x;
        diff += (u - exact) * (u - exact);
        ref += exact * exact;
        top = std::max(top, u);
    }
    return {std::sqrt(diff / ref), top / peak, steady};
}

struct VortexResult {
    double viscosity;   // from the decay of the kinetic energy
    double massChange;  // relative
};

// Decaying Taylor-Green vortex on an n x n box, periodic in both directions.
inline VortexResult runTaylorGreen(int n, double tau, double U, int steps) {
    SimulationConfig cfg;
    cfg.width = cfg.height = n;
    cfg.tau = tau;
    cfg.periodicY = true;
    LBMSimulator sim;
    if (!sim.initialize(cfg)) return {0.0, 1.0};
    const double k = 2.0 * kPi / n;
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const double rho = 1.0 - 0.75 * U * U * (std::cos(2 * k * x) + std::cos(2 * k * y));
            sim.setCell(x, y, rho, {-U * std::cos(k * x) * std::sin(k * y), U * std::sin(k * x) * std::cos(k * y)});
        }
    const auto energy = [&] {
        double e = 0.0;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const auto u = sim.velocity(x, y);
                e += u.dot(u);
            }
        return e;
    };
    const double e0 = energy(), m0 = sim.totalMass();
    sim.step(steps);
    // Speed decays as exp(-2 nu k^2 t), so energy decays twice as fast.
    return {std::log(e0 / energy()) / (4.0 * k * k * steps), std::abs(sim.totalMass() - m0) / m0};
}

}

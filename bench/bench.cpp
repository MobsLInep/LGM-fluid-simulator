// Prints solver speed in MLUPS (million cell updates per second) for a channel
// at 256, 512 and 1024 cells square. OMP_NUM_THREADS sets the thread count.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <utility>
#include <vector>
#include "simulation/lbm_simulator.h"

namespace {

double secondsFor(lbm::LBMSimulator& sim, int steps, bool together) {
    const auto start = std::chrono::steady_clock::now();
    if (together) sim.step(steps);
    else for (int i = 0; i < steps; ++i) sim.step();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

}

int main() {
    std::printf("threads: %d\n", lbm::threadsUsed());
    std::printf("%10s %14s %12s\n", "grid", "median MLUPS", "best MLUPS");
    // The last line makes one call per step, which can't reuse the cache.
    for (const auto& [n, together] : {std::pair{256, true}, {512, true}, {1024, true}, {512, false}}) {
        lbm::SimulationConfig cfg;
        cfg.width = cfg.height = n;
        cfg.tau = 0.8;
        lbm::LBMSimulator sim;
        if (!sim.initialize(cfg)) return 1;
        sim.setBodyForce({1e-7, 0.0});

        // Seven runs of about half a second each, after a warm-up.
        const double once = std::max(1e-6, secondsFor(sim, 16, together) / 16);
        const int steps = std::max(3, static_cast<int>(0.5 / once));
        std::vector<double> speed;
        for (int run = 0; run < 7; ++run) speed.push_back(1e-6 * n * n * steps / secondsFor(sim, steps, together));
        std::sort(speed.begin(), speed.end());
        std::printf("%5dx%-4d %14.1f %12.1f%s\n", n, n, speed[3], speed[6], together ? "" : "  (one step per call)");
    }
}

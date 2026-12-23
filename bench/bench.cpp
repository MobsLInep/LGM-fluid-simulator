// Prints solver speed in MLUPS (million cell updates per second) for a channel
// at 256, 512 and 1024 cells square. OMP_NUM_THREADS sets the thread count.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>
#include "simulation/lbm_simulator.h"
#ifdef _OPENMP
#include <omp.h>
#endif

namespace {

double secondsFor(lbm::LBMSimulator& sim, int steps) {
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < steps; ++i) sim.step();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

}

int main() {
#ifdef _OPENMP
    std::printf("threads: %d\n", omp_get_max_threads());
#else
    std::printf("threads: 1 (built without OpenMP)\n");
#endif
    std::printf("%10s %14s %12s\n", "grid", "median MLUPS", "best MLUPS");
    for (const int n : {256, 512, 1024}) {
        lbm::SimulationConfig cfg;
        cfg.width = cfg.height = n;
        cfg.tau = 0.8;
        lbm::LBMSimulator sim;
        if (!sim.initialize(cfg)) return 1;
        sim.setBodyForce({1e-7, 0.0});

        // Seven runs of about half a second each, after a warm-up.
        const double once = std::max(1e-6, secondsFor(sim, 5) / 5);
        const int steps = std::max(3, static_cast<int>(0.5 / once));
        std::vector<double> speed;
        for (int run = 0; run < 7; ++run) speed.push_back(1e-6 * n * n * steps / secondsFor(sim, steps));
        std::sort(speed.begin(), speed.end());
        std::printf("%5dx%-4d %14.1f %12.1f\n", n, n, speed[3], speed[6]);
    }
}

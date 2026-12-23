#include <doctest/doctest.h>
#include "simulation/lbm_simulator.h"

using namespace lbm;

namespace {

enum class Edges { Walls, Periodic, Inflow };

LBMSimulator busyScene(Edges edges, int width, int height) {
    SimulationConfig cfg;
    cfg.width = width;
    cfg.height = height;
    cfg.tau = 0.6;
    cfg.periodicY = edges == Edges::Periodic;
    if (edges == Edges::Inflow) cfg.inflow = 0.08;
    LBMSimulator sim;
    REQUIRE(sim.initialize(cfg));
    if (edges != Edges::Inflow) sim.setBodyForce({1e-5, 3e-6});
    if (edges == Edges::Walls)
        for (int x = 0; x < width; ++x) sim.setWall(x, height - 1, true, {0.05, 0.0});
    sim.addObstacle(width / 2, height / 2, height / 8);
    sim.addObstacle(0, height / 3, height / 10);  // sits on the left edge
    sim.addImpulse(width / 4, height / 4, {0.05, 0.02});
    return sim;
}

int differences(const LBMSimulator& a, const LBMSimulator& b) {
    int n = 0;
    for (int y = 0; y < a.height(); ++y)
        for (int x = 0; x < a.width(); ++x) {
            const auto u = a.velocity(x, y), v = b.velocity(x, y);
            n += !(a.density(x, y) == b.density(x, y) && u.x == v.x && u.y == v.y);
        }
    return n;
}

}

// step(n) works through the grid in strips and on several threads. Neither may
// change the answer by a single bit.
TEST_CASE("many steps at once equal many single steps") {
    for (const Edges edges : {Edges::Walls, Edges::Periodic, Edges::Inflow}) {
        for (const int width : {40, 300}) {
            const int height = width == 40 ? 23 : 260;
            CAPTURE(static_cast<int>(edges));
            CAPTURE(height);
            LBMSimulator together = busyScene(edges, width, height), single = busyScene(edges, width, height);
            for (const int n : {1, 37, 16, 50}) {
                together.step(n);
                for (int i = 0; i < n; ++i) single.step();
                CHECK(differences(together, single) == 0);
                // Edits between calls must be picked up too.
                for (LBMSimulator* sim : {&together, &single}) {
                    sim->setWall(width / 3, n % 20 + 2, true);
                    sim->setWall(width / 2, height / 2, false);
                }
            }
            CHECK(together.velocity(width / 4, height / 4).magnitude() > 1e-6);
        }
    }
}

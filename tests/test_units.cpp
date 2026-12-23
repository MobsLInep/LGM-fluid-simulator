#include <doctest/doctest.h>
#include "simulation/lbm_simulator.h"

using namespace lbm;

TEST_CASE("vector arithmetic") {
    const Vector2D a{3.0, 4.0}, b{1.0, -2.0};
    CHECK((a + b).x == 4.0);
    CHECK((a + b).y == 2.0);
    CHECK((a - b).x == 2.0);
    CHECK((a - b).y == 6.0);
    CHECK((a * 2.0).y == 8.0);
    CHECK((a / 2.0).x == 1.5);
    CHECK(a.dot(b) == -5.0);
    CHECK(a.magnitude() == 5.0);
    CHECK(a.normalize().x == doctest::Approx(0.6));
}

TEST_CASE("config rejects bad values") {
    std::string error;
    SimulationConfig cfg;
    CHECK(cfg.validate(error));
    cfg.tau = 0.5;
    CHECK_FALSE(cfg.validate(error));
    CHECK_FALSE(error.empty());
    CHECK_FALSE(LBMSimulator{}.initialize(cfg));
    cfg.tau = 0.8;
    cfg.width = 0;
    CHECK_FALSE(cfg.validate(error));
}

TEST_CASE("fluid at rest stays at rest") {
    SimulationConfig cfg;
    cfg.width = 24;
    cfg.height = 16;
    LBMSimulator sim;
    REQUIRE(sim.initialize(cfg));
    sim.addObstacle(12, 8, 3);
    sim.step(100);
    for (int y = 0; y < cfg.height; ++y)
        for (int x = 0; x < cfg.width; ++x) CHECK(sim.velocity(x, y).magnitude() < 1e-14);
}

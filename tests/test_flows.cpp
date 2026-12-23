#include <doctest/doctest.h>
#include "test_support.h"

using namespace lbm;
using namespace lbm::test;

TEST_CASE("channel flow matches the exact parabola") {
    const auto r = runChannel(30, 0.8, 0.05);
    INFO("L2 error ", r.l2Error, ", peak/exact ", r.peakRatio);
    MESSAGE("channel H=30: L2 error ", 100 * r.l2Error, " %, peak/exact ", r.peakRatio);
    CHECK(r.steady);
    CHECK(r.l2Error < 0.01);
}

TEST_CASE("channel flow error falls with resolution") {
    // Peak speed scales as 1/H, so the Reynolds number stays the same.
    double previous = 0.0;
    for (const int H : {15, 30, 60}) {
        const auto r = runChannel(H, 0.8, 0.05 * 30 / H);
        MESSAGE("channel H=", H, ": L2 error ", 100 * r.l2Error, " %, drop ", previous / r.l2Error);
        CHECK(r.steady);
        if (previous > 0.0) CHECK(previous / r.l2Error >= 3.5);
        previous = r.l2Error;
    }
}

TEST_CASE("Taylor-Green vortex decays at the right viscosity") {
    const double tau = 0.8, expected = (tau - 0.5) / 3.0;
    const auto r = runTaylorGreen(64, tau, 0.02, 1000);
    MESSAGE("viscosity error ", 100 * (r.viscosity / expected - 1.0), " %");
    CHECK(std::abs(r.viscosity / expected - 1.0) < 0.01);
}

TEST_CASE("mass is conserved") {
    const auto r = runTaylorGreen(64, 0.8, 0.02, 1000);
    MESSAGE("relative mass change ", r.massChange);
    CHECK(r.massChange < 1e-12);
}

TEST_CASE("lid-driven cavity matches Ghia et al. at Re 100") {
    // 129 x 129 fluid cells inside a ring of walls; the top wall is the lid.
    const int N = 129;
    const double U = 0.1, Re = 100.0;
    SimulationConfig cfg;
    cfg.width = cfg.height = N + 2;
    cfg.tau = 0.5 + 3.0 * U * N / Re;
    LBMSimulator sim;
    REQUIRE(sim.initialize(cfg));
    for (int y = 0; y < N + 2; ++y) {
        sim.setWall(0, y, true);
        sim.setWall(N + 1, y, true);
    }
    for (int x = 0; x < N + 2; ++x) sim.setWall(x, N + 1, true, {U, 0.0});
    sim.step(60000);

    // Ghia, Ghia and Shin (1982), J. Comput. Phys. 48, 387: u/U on the
    // vertical centre line.
    const double ghia[][2] = {
        {0.9766, 0.84123},  {0.9688, 0.78871},  {0.9609, 0.73722},  {0.9531, 0.68717},  {0.8516, 0.23151},
        {0.7344, 0.00332},  {0.6172, -0.13641}, {0.5000, -0.20581}, {0.4531, -0.21090}, {0.2813, -0.15662},
        {0.1719, -0.10150}, {0.1016, -0.06434}, {0.0703, -0.04775}, {0.0625, -0.04192}, {0.0547, -0.03717}};
    double worst = 0.0;
    for (const auto& point : ghia) {
        const double height = point[0], expected = point[1];
        // Row y holds the velocity at height (y - 0.5) / N; interpolate.
        const double row = height * N + 0.5;
        const int below = static_cast<int>(row);
        const double t = row - below;
        const double u = ((1.0 - t) * sim.velocity((N + 1) / 2, below).x + t * sim.velocity((N + 1) / 2, below + 1).x) / U;
        CAPTURE(height);
        CHECK(std::abs(u - expected) < 0.02);
        worst = std::max(worst, std::abs(u - expected));
    }
    MESSAGE("largest difference from Ghia: ", worst, " U");
}

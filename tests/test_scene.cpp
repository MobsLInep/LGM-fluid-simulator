#include <doctest/doctest.h>
#include <algorithm>
#include <limits>
#include "core/render.h"
#include "core/scene.h"
#include "core/strouhal.h"

using namespace lbm;
using namespace lbm::core;

namespace {

int brightest(const Frame& f) {
    int m = 0;
    for (const auto& p : f.pixels)
        if (p.r != kWallColour.r || p.g != kWallColour.g || p.b != kWallColour.b) m = std::max<int>({m, p.r, p.g, p.b});
    return m;
}

LBMSimulator box(int width, int height) {
    SimulationConfig cfg;
    cfg.width = width;
    cfg.height = height;
    LBMSimulator sim;
    REQUIRE(sim.initialize(cfg));
    return sim;
}

}

TEST_CASE("slow flow is visible and still fluid is black") {
    LBMSimulator sim = box(64, 48);
    Frame frame;
    render(sim, Field::Speed, frame);
    CHECK(brightest(frame) == 0);
    // The push that used to leave the window black.
    sim.addImpulse(32, 24, {1e-6, 0.0});
    sim.step();
    render(sim, Field::Speed, frame);
    CHECK(brightest(frame) > 200);
    render(sim, Field::Vorticity, frame);
    CHECK(brightest(frame) > 200);
}

TEST_CASE("an unstable simulation is reported") {
    LBMSimulator sim = box(16, 16);
    Frame frame;
    render(sim, Field::Speed, frame);
    CHECK(frame.finite);
    sim.setCell(8, 8, 1.0, {std::numeric_limits<double>::quiet_NaN(), 0.0});
    render(sim, Field::Speed, frame);
    CHECK_FALSE(frame.finite);
}

TEST_CASE("dragging pushes the fluid, up to a limit") {
    LBMSimulator sim = box(64, 48);
    pushFluid(sim, 30, 20, {0.05, 0.0});
    CHECK(sim.velocity(30, 20).x == doctest::Approx(0.05));
    CHECK(sim.velocity(30, 30).x == doctest::Approx(0.0));
    for (int i = 0; i < 50; ++i) pushFluid(sim, 30, 20, {3.0, 1.0});
    CHECK(sim.velocity(30, 20).magnitude() == doctest::Approx(0.2));
    pushFluid(sim, -5, 100, {1.0, 0.0});  // outside the grid: nothing happens
}

TEST_CASE("walls can be drawn and erased, but not the border") {
    LBMSimulator sim = box(64, 48);
    drawWall(sim, 10, 10, 40, 30, true);
    CHECK(sim.isWall(10, 10));
    CHECK(sim.isWall(25, 20));
    CHECK(sim.isWall(40, 30));
    CHECK_FALSE(sim.isWall(40, 10));
    drawWall(sim, 10, 10, 40, 30, false);
    CHECK_FALSE(sim.isWall(25, 20));
    drawWall(sim, 0, 0, 63, 0, false);
    for (int x = 0; x < 64; ++x) CHECK(sim.isWall(x, 0));

    Scene cylinder = makeScene(Preset::Cylinder);
    const int right = cylinder.sim.width() - 1;
    drawWall(cylinder.sim, 0, 50, right, 50, true);
    CHECK_FALSE(cylinder.sim.isWall(right, 50));
    drawWall(cylinder.sim, 0, 50, right, 50, false);
    CHECK(cylinder.sim.isWall(0, 50));
}

TEST_CASE("every preset runs and moves") {
    for (const Preset p : {Preset::Cylinder, Preset::Cavity, Preset::Channel}) {
        Scene s = makeScene(p);
        CAPTURE(s.title);
        s.sim.step(2000);
        Frame frame;
        render(s.sim, Field::Speed, frame);
        CHECK(frame.finite);
        CHECK(frame.scale > 0.1 * s.speed);
        CHECK(frame.scale < 3.0 * s.speed);
    }
}

TEST_CASE("the cylinder sheds vortices at a sensible rate") {
    // About 0.165 is expected without side walls. The preset's walls are 7.6
    // diameters apart, which speeds the flow past the cylinder and raises it.
    const auto r = measureStrouhal(180);
    MESSAGE("Strouhal number ", r.strouhal, " over ", r.cycles, " cycles");
    CHECK(r.drift < 0.01);
    CHECK(r.strouhal > 0.165);
    CHECK(r.strouhal < 0.195);
}

#include <doctest/doctest.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include "core/render_3d.h"
#include "core/scene_3d.h"
#include "core/strouhal.h"

using namespace lbm;
using namespace lbm::core;

namespace {

LBMSimulator3D box(int width, int height, int depth) {
    SimulationConfig3D cfg;
    cfg.width = width;
    cfg.height = height;
    cfg.depth = depth;
    LBMSimulator3D sim;
    REQUIRE(sim.initialize(cfg));
    return sim;
}

// Share of the picture where warm, bright colours show: fast fluid or vortices.
// The lines around the box and the walls are bluish.
double glowing(const Frame& f) {
    int n = 0;
    for (const auto& p : f.pixels) n += p.r > 100 && p.r > p.b;
    return static_cast<double>(n) / static_cast<double>(f.pixels.size());
}

double greyShare(const Frame& f) {
    int n = 0;
    for (const auto& p : f.pixels) n += std::max({p.r, p.g, p.b}) - std::min({p.r, p.g, p.b}) < 14 && p.r > 32;
    return static_cast<double>(n) / static_cast<double>(f.pixels.size());
}

}

TEST_CASE("3D: slow flow is visible and still fluid is dark") {
    LBMSimulator3D sim = box(40, 32, 32);
    const View3D view = defaultView(sim);
    Renderer3D renderer;
    Frame frame;
    for (const Field field : {Field::Speed, Field::Vorticity}) {
        renderer.draw(sim, field, view, 300, 200, frame);
        CHECK(frame.finite);
        CHECK(glowing(frame) == 0.0);
    }
    pushFluid(sim, 20, 16, 16, {1e-4, 0.0, 0.0});
    sim.step(20);
    for (const Field field : {Field::Speed, Field::Vorticity}) {
        renderer.draw(sim, field, view, 300, 200, frame);
        CHECK(glowing(frame) > 0.01);
    }
}

TEST_CASE("3D: plain shear is not drawn as a vortex, a spinning column is") {
    LBMSimulator3D shear = box(32, 32, 32), spin = box(32, 32, 32);
    for (int z = 1; z < 31; ++z)
        for (int y = 1; y < 31; ++y)
            for (int x = 0; x < 32; ++x) {
                shear.setCell(x, y, z, 1.0, {0.002 * y, 0.0, 0.0});
                const double r = std::hypot(x - 16, y - 16), turn = 0.004 * std::exp(-r * r / 40.0);
                spin.setCell(x, y, z, 1.0, {-turn * (y - 16), turn * (x - 16), 0.0});
            }
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x)
            for (const int end : {0, 31}) {  // no edges for the shear to stop at
                shear.setWall(x, y, end, true, {0.002 * y, 0.0, 0.0});
                shear.setWall(x, end, y, true, {0.002 * end, 0.0, 0.0});
            }
    Renderer3D renderer;
    Frame frame;
    renderer.draw(shear, Field::Vorticity, defaultView(shear), 200, 200, frame);
    CHECK(glowing(frame) == 0.0);
    renderer.draw(spin, Field::Vorticity, defaultView(spin), 200, 200, frame);
    CHECK(glowing(frame) > 0.02);
    // For fluid that turns like a solid body, the value is the vorticity.
    CHECK(frame.scale > 0.002);
    CHECK(frame.scale < 0.0081);
}

TEST_CASE("3D: walls inside the box are drawn, and the border is not") {
    LBMSimulator3D sim = box(40, 32, 32);
    const View3D view = defaultView(sim);
    Renderer3D renderer;
    Frame frame;
    renderer.draw(sim, Field::Vorticity, view, 300, 200, frame);
    const double empty = greyShare(frame);
    sim.addObstacle(20, 16, 16, 9);
    renderer.draw(sim, Field::Vorticity, view, 300, 200, frame);
    CHECK(empty < 0.05);
    CHECK(greyShare(frame) > empty + 0.05);
}

TEST_CASE("3D: an unstable simulation is reported") {
    LBMSimulator3D sim = box(16, 16, 16);
    sim.setCell(8, 8, 8, 1.0, {std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0});
    Renderer3D renderer;
    Frame frame;
    for (const Field field : {Field::Speed, Field::Vorticity}) {
        renderer.draw(sim, field, defaultView(sim), 60, 40, frame);
        CHECK_FALSE(frame.finite);
    }
}

TEST_CASE("3D: the mouse finds the cell under it") {
    LBMSimulator3D sim = box(60, 30, 40);
    View3D view = defaultView(sim);
    // From straight ahead, x points right and y points up, as in 2D.
    view.turn = view.tilt = 0.0;
    const auto middle = pick(sim, view, 800, 400, 400, 200);
    REQUIRE(middle);
    CHECK(middle->inside);
    CHECK(middle->point.x == doctest::Approx(30));
    CHECK(middle->point.y == doctest::Approx(15));
    CHECK(middle->point.z == doctest::Approx(20.5));
    const auto corner = pick(sim, view, 800, 400, 500, 150);
    REQUIRE(corner);
    CHECK(corner->point.x > 31);
    CHECK(corner->point.y > 16);
    const auto outside = pick(sim, view, 800, 400, 2, 2);
    REQUIRE(outside);
    CHECK_FALSE(outside->inside);
    view.axis = 0;  // now the cut is seen edge-on
    CHECK_FALSE(pick(sim, view, 800, 400, 400, 200));

    // What is drawn at a pixel is what the mouse finds there: put one fast cell
    // into still fluid, and look for it from an angle.
    view = defaultView(sim);
    sim.setCell(45, 9, 20, 1.0, {0.1, 0.0, 0.0});
    Renderer3D renderer;
    Frame frame;
    renderer.draw(sim, Field::Speed, view, 800, 400, frame);
    double count = 0.0, sumX = 0.0, sumY = 0.0;
    for (int y = 0; y < 400; ++y)
        for (int x = 0; x < 800; ++x) {
            const Rgba p = frame.pixels[static_cast<std::size_t>(y * 800 + x)];
            if (p.r < 200 || p.r < p.b + 40) continue;  // only the bright spot
            count += 1.0;
            sumX += x + 0.5;
            sumY += y + 0.5;
        }
    REQUIRE(count > 0.0);
    const auto found = pick(sim, view, 800, 400, sumX / count, sumY / count);
    REQUIRE(found);
    CHECK(static_cast<int>(found->point.x) == 45);
    CHECK(static_cast<int>(found->point.y) == 9);
    CHECK(static_cast<int>(found->point.z) == 20);
}

TEST_CASE("3D: dragging pushes the fluid, up to a limit") {
    LBMSimulator3D sim = box(40, 32, 32);
    pushFluid(sim, 20, 16, 16, {0.0, 0.0, 0.05});
    CHECK(sim.velocity(20, 16, 16).z == doctest::Approx(0.05));
    CHECK(sim.velocity(20, 26, 16).magnitude() == doctest::Approx(0.0));
    for (int i = 0; i < 50; ++i) pushFluid(sim, 20, 16, 16, {3.0, 1.0, 2.0});
    CHECK(sim.velocity(20, 16, 16).magnitude() == doctest::Approx(0.2));
    pushFluid(sim, -5, 100, 3, {1.0, 0.0, 0.0});  // outside the grid: nothing happens
}

TEST_CASE("3D: walls can be drawn and erased, but not the border") {
    LBMSimulator3D sim = box(40, 32, 30);
    drawWall(sim, {8.5, 8.5, 8.5}, {30.5, 20.5, 16.5}, true);
    CHECK(sim.isWall(8, 8, 8));
    CHECK(sim.isWall(19, 14, 12));
    CHECK(sim.isWall(30, 20, 16));
    CHECK_FALSE(sim.isWall(30, 8, 8));
    drawWall(sim, {8.5, 8.5, 8.5}, {30.5, 20.5, 16.5}, false);
    CHECK_FALSE(sim.isWall(19, 14, 12));
    drawWall(sim, {0.5, 0.5, 0.5}, {39.5, 0.5, 0.5}, false);
    for (int x = 0; x < 40; ++x) CHECK(sim.isWall(x, 0, 0));
}

TEST_CASE("3D: every preset runs and moves") {
    for (const Preset3D p : {Preset3D::Sphere, Preset3D::Cavity, Preset3D::Duct}) {
        Scene3D s = makeScene3D(p);
        CAPTURE(s.title);
        s.sim.step(1500);
        Renderer3D renderer;
        Frame frame;
        renderer.draw(s.sim, Field::Speed, defaultView(s.sim), 300, 140, frame);
        CHECK(frame.finite);
        CHECK(frame.scale > 0.1 * s.speed);
        CHECK(frame.scale < 3.0 * s.speed);
        CHECK(glowing(frame) > 0.01);
    }
}

TEST_CASE("3D: the sphere sheds vortices at a sensible rate") {
    // Johnson and Patel (1999) found 0.136 without side walls. The short run
    // here is good to a few percent; --3d --strouhal waits for a steady rhythm.
    const auto r = measureStrouhal3D(47, 4000, 6);
    MESSAGE("Strouhal number ", r.strouhal, " over ", r.cycles, " cycles, drift ", r.drift);
    CHECK(r.drift < 0.05);
    CHECK(r.strouhal > 0.125);
    CHECK(r.strouhal < 0.150);
}

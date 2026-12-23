#include "core/scene.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace lbm::core {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kMaxPushedSpeed = 0.2;

Scene makeCavity() {
    const int N = 129;
    Scene s;
    s.title = "Lid-driven cavity";
    s.speed = 0.1;
    s.length = N;
    s.reynolds = 100.0;
    s.stepsPerFrame = 60;
    SimulationConfig cfg;
    cfg.width = cfg.height = N + 2;
    cfg.tau = 0.5 + 3.0 * s.speed * s.length / s.reynolds;
    s.sim.initialize(cfg);
    for (int y = 0; y < cfg.height; ++y) {
        s.sim.setWall(0, y, true);
        s.sim.setWall(cfg.width - 1, y, true);
    }
    for (int x = 0; x < cfg.width; ++x) s.sim.setWall(x, cfg.height - 1, true, {s.speed, 0.0});
    s.probeX = s.probeY = cfg.width / 2;
    return s;
}

Scene makeChannel() {
    const int H = 60;
    Scene s;
    s.title = "Channel";
    s.speed = 0.05;
    s.length = H;
    s.stepsPerFrame = 40;
    SimulationConfig cfg;
    cfg.width = 4 * H;
    cfg.height = H + 2;
    cfg.tau = 0.8;
    s.reynolds = s.speed * s.length / cfg.viscosity();
    s.sim.initialize(cfg);
    s.sim.setBodyForce({8.0 * cfg.viscosity() * s.speed / (H * H), 0.0});
    s.probeX = cfg.width / 2;
    s.probeY = cfg.height / 2;
    return s;
}

}

std::optional<Preset> presetFromName(const std::string& name) {
    if (name == "cylinder") return Preset::Cylinder;
    if (name == "cavity") return Preset::Cavity;
    if (name == "channel") return Preset::Channel;
    return std::nullopt;
}

Scene makeCylinderScene(int channelHeight) {
    const int r = 12;
    int cells = 0;  // the disc is made of squares, so size it by its area
    for (int y = -r; y <= r; ++y)
        for (int x = -r; x <= r; ++x) cells += x * x + y * y <= r * r;

    Scene s;
    s.title = "Flow past a cylinder";
    s.speed = 0.1;
    s.length = std::sqrt(4.0 * cells / kPi);
    s.reynolds = 100.0;
    s.stepsPerFrame = 20;
    SimulationConfig cfg;
    cfg.width = 600;
    cfg.height = channelHeight + 2;
    cfg.inflow = s.speed;
    cfg.tau = 0.5 + 3.0 * s.speed * s.length / s.reynolds;
    s.sim.initialize(cfg);
    // The side walls move with the stream, so they confine the flow without
    // slowing it down.
    for (int x = 0; x < cfg.width; ++x) {
        s.sim.setWall(x, 0, true, {s.speed, 0.0});
        s.sim.setWall(x, cfg.height - 1, true, {s.speed, 0.0});
    }
    const int cx = 150, cy = cfg.height / 2;
    for (int y = 1; y < cfg.height - 1; ++y)
        for (int x = 1; x < cfg.width; ++x) {
            // A sideways nudge behind the cylinder makes it shed vortices soon.
            const double dx = (x - cx - 3.0 * r) / (2.0 * r), dy = (y - cy) / (2.0 * r);
            s.sim.setCell(x, y, 1.0, {s.speed, 0.5 * s.speed * std::exp(-dx * dx - dy * dy)});
        }
    s.sim.addObstacle(cx, cy, r);
    s.probeX = cx + 6 * r;
    s.probeY = cy;
    return s;
}

Scene makeScene(Preset preset) {
    switch (preset) {
        case Preset::Cavity: return makeCavity();
        case Preset::Channel: return makeChannel();
        case Preset::Cylinder: break;
    }
    return makeCylinderScene(180);
}

void pushFluid(LBMSimulator& sim, int x, int y, Vector2D du, int radius) {
    for (int j = y - radius; j <= y + radius; ++j)
        for (int i = x - radius; i <= x + radius; ++i) {
            const double d2 = ((i - x) * (i - x) + (j - y) * (j - y)) / static_cast<double>(radius * radius);
            if (d2 > 1.0 || !sim.isEditable(i, j) || sim.isWall(i, j)) continue;
            const Vector2D before = sim.velocity(i, j);
            Vector2D after = before + du * (1.0 - d2);
            const double limit = std::max(kMaxPushedSpeed, before.magnitude());
            if (after.magnitude() > limit) after *= limit / after.magnitude();
            sim.addImpulse(i, j, after - before);
        }
}

void drawWall(LBMSimulator& sim, int x0, int y0, int x1, int y1, bool wall, int radius) {
    const int n = std::max({std::abs(x1 - x0), std::abs(y1 - y0), 1});
    for (int s = 0; s <= n; ++s) {
        const int cx = x0 + (x1 - x0) * s / n, cy = y0 + (y1 - y0) * s / n;
        for (int y = cy - radius; y <= cy + radius; ++y)
            for (int x = cx - radius; x <= cx + radius; ++x)
                if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= radius * radius && sim.isEditable(x, y) && sim.isWall(x, y) != wall)
                    sim.setWall(x, y, wall);
    }
}

}

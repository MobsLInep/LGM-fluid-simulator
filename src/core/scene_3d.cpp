#include "core/scene_3d.h"
#include <algorithm>
#include <cmath>

namespace lbm::core {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kMaxPushedSpeed = 0.2;

Scene3D makeCavity() {
    const int N = 64;
    Scene3D s;
    s.title = "Lid-driven cube";
    s.speed = 0.1;
    s.length = N;
    s.reynolds = 400.0;
    s.stepsPerFrame = 12;
    SimulationConfig3D cfg;
    cfg.width = cfg.height = cfg.depth = N + 2;
    cfg.tau = 0.5 + 3.0 * s.speed * s.length / s.reynolds;
    s.sim.initialize(cfg);
    for (int b = 0; b < N + 2; ++b)
        for (int a = 0; a < N + 2; ++a) {
            s.sim.setWall(0, a, b, true);
            s.sim.setWall(N + 1, a, b, true);
        }
    for (int z = 0; z < N + 2; ++z)
        for (int x = 0; x < N + 2; ++x) s.sim.setWall(x, N + 1, z, true, {s.speed, 0.0, 0.0});
    s.probeX = s.probeY = s.probeZ = cfg.width / 2;
    return s;
}

Scene3D makeDuct() {
    const int H = 40;
    Scene3D s;
    s.title = "Square duct";
    s.speed = 0.05;
    s.length = H;
    s.stepsPerFrame = 12;
    SimulationConfig3D cfg;
    cfg.width = 3 * H;
    cfg.height = cfg.depth = H + 2;
    cfg.tau = 0.6;
    s.reynolds = s.speed * s.length / cfg.viscosity();
    s.sim.initialize(cfg);
    // The exact peak speed in a square duct is 0.07367 F H^2 / nu.
    s.sim.setBodyForce({cfg.viscosity() * s.speed / (0.0736713 * H * H), 0.0, 0.0});
    s.probeX = cfg.width / 2;
    s.probeY = s.probeZ = cfg.height / 2;
    return s;
}

}

std::optional<Preset3D> preset3DFromName(const std::string& name) {
    if (name == "sphere") return Preset3D::Sphere;
    if (name == "cavity") return Preset3D::Cavity;
    if (name == "duct") return Preset3D::Duct;
    return std::nullopt;
}

Scene3D makeSphereScene(int channelHeight) {
    const int r = 6;
    int cells = 0;  // the ball is made of cubes, so size it by its volume
    for (int z = -r; z <= r; ++z)
        for (int y = -r; y <= r; ++y)
            for (int x = -r; x <= r; ++x) cells += x * x + y * y + z * z <= r * r;

    Scene3D s;
    s.title = "Flow past a sphere";
    s.speed = 0.1;
    s.length = std::cbrt(6.0 * cells / kPi);
    s.reynolds = 300.0;  // from about 270 the wake sheds vortices
    s.stepsPerFrame = 10;
    SimulationConfig3D cfg;
    cfg.width = 128;
    cfg.height = cfg.depth = channelHeight + 2;
    cfg.inflow = s.speed;
    cfg.tau = 0.5 + 3.0 * s.speed * s.length / s.reynolds;
    s.sim.initialize(cfg);
    const int cx = 28, cy = cfg.height / 2;
    for (int z = 0; z < cfg.depth; ++z)
        for (int y = 0; y < cfg.height; ++y)
            for (int x = 0; x < cfg.width; ++x) {
                // As in 2D, the side walls move with the stream, and a sideways
                // nudge behind the sphere makes it shed vortices soon.
                if (y == 0 || z == 0 || y == cfg.height - 1 || z == cfg.depth - 1) {
                    s.sim.setWall(x, y, z, true, {s.speed, 0.0, 0.0});
                } else if (x > 0) {
                    const double dx = (x - cx - 3.0 * r) / (2.0 * r), dy = (y - cy) / (2.0 * r), dz = (z - cy) / (2.0 * r);
                    s.sim.setCell(x, y, z, 1.0, {s.speed, 0.5 * s.speed * std::exp(-dx * dx - dy * dy - dz * dz), 0.0});
                }
            }
    s.sim.addObstacle(cx, cy, cy, r);
    s.probeX = cx + 6 * r;
    s.probeY = s.probeZ = cy;
    return s;
}

Scene3D makeScene3D(Preset3D preset) {
    switch (preset) {
        case Preset3D::Cavity: return makeCavity();
        case Preset3D::Duct: return makeDuct();
        case Preset3D::Sphere: break;
    }
    return makeSphereScene(47);
}

void pushFluid(LBMSimulator3D& sim, int x, int y, int z, Vector3D du, int radius) {
    for (int k = z - radius; k <= z + radius; ++k)
        for (int j = y - radius; j <= y + radius; ++j)
            for (int i = x - radius; i <= x + radius; ++i) {
                const double d2 = ((i - x) * (i - x) + (j - y) * (j - y) + (k - z) * (k - z)) / static_cast<double>(radius * radius);
                if (d2 > 1.0 || !sim.isEditable(i, j, k) || sim.isWall(i, j, k)) continue;
                const Vector3D before = sim.velocity(i, j, k);
                Vector3D after = before + du * (1.0 - d2);
                const double limit = std::max(kMaxPushedSpeed, before.magnitude());
                if (after.magnitude() > limit) after *= limit / after.magnitude();
                sim.addImpulse(i, j, k, after - before);
            }
}

void drawWall(LBMSimulator3D& sim, Vector3D from, Vector3D to, bool wall, int radius) {
    const Vector3D line = to - from;
    const int n = std::max(1, static_cast<int>(std::ceil(std::max({std::abs(line.x), std::abs(line.y), std::abs(line.z)}))));
    for (int s = 0; s <= n; ++s) {
        const Vector3D p = from + line * (static_cast<double>(s) / n);
        const int cx = static_cast<int>(std::floor(p.x)), cy = static_cast<int>(std::floor(p.y)), cz = static_cast<int>(std::floor(p.z));
        for (int z = cz - radius; z <= cz + radius; ++z)
            for (int y = cy - radius; y <= cy + radius; ++y)
                for (int x = cx - radius; x <= cx + radius; ++x)
                    if ((x - cx) * (x - cx) + (y - cy) * (y - cy) + (z - cz) * (z - cz) <= radius * radius &&
                        sim.isEditable(x, y, z) && sim.isWall(x, y, z) != wall)
                        sim.setWall(x, y, z, wall);
    }
}

}

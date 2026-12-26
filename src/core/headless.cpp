#include "core/headless.h"
#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <vector>
#include "core/render_3d.h"
#include "raylib.h"

namespace lbm::core {

namespace {

bool savePng(Frame& frame, const std::filesystem::path& path) {
    const Image image{frame.pixels.data(), frame.width, frame.height, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    return ExportImage(image, path.string().c_str());
}

// Checks the options and opens history.csv in the output folder.
bool prepare(const HeadlessOptions& o, std::ofstream& history) {
    if (o.steps < 0 || o.every < 1) {
        std::cerr << "steps must be >= 0 and every must be >= 1\n";
        return false;
    }
    std::error_code error;
    std::filesystem::create_directories(o.out, error);
    history.open(o.out / "history.csv");
    if (!history) {
        std::cerr << "can't write to " << o.out << "\n";
        return false;
    }
    history.precision(10);
    SetTraceLogLevel(LOG_WARNING);
    return true;
}

// Saves a frame under its number, unless the simulation has blown up.
bool saveFrame(Frame& frame, const HeadlessOptions& o, int index, int done) {
    if (!frame.finite) {
        std::cerr << "the simulation became unstable before step " << done << "\n";
        return false;
    }
    char name[32];
    std::snprintf(name, sizeof name, "frame_%04d.png", index);
    if (!savePng(frame, o.out / name)) {
        std::cerr << "can't write " << o.out / name << "\n";
        return false;
    }
    return true;
}

// The binary form of the simplest VTK format: a grid of cells with their
// density, whether they are walls, and velocity. Its numbers are big-endian.
bool saveVtk(const LBMSimulator3D& sim, const std::filesystem::path& path) {
    std::ofstream out(path, std::ios::binary);
    const int W = sim.width(), H = sim.height(), D = sim.depth();
    out << "# vtk DataFile Version 3.0\nlbm-fluid-simulator, lattice units\nBINARY\nDATASET STRUCTURED_POINTS\n"
        << "DIMENSIONS " << W << ' ' << H << ' ' << D << "\nORIGIN 0.5 0.5 0.5\nSPACING 1 1 1\nPOINT_DATA " << sim.cellCount() << '\n';
    const auto put = [&](float value) {
        const auto bits = std::bit_cast<std::uint32_t>(value);
        const char bytes[4] = {static_cast<char>(bits >> 24), static_cast<char>(bits >> 16), static_cast<char>(bits >> 8), static_cast<char>(bits)};
        out.write(bytes, 4);
    };
    const auto everyCell = [&](auto&& write) {
        for (int z = 0; z < D; ++z)
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x) write(x, y, z);
    };
    out << "SCALARS density float 1\nLOOKUP_TABLE default\n";
    everyCell([&](int x, int y, int z) { put(static_cast<float>(sim.density(x, y, z))); });
    out << "\nSCALARS wall unsigned_char 1\nLOOKUP_TABLE default\n";
    everyCell([&](int x, int y, int z) { out.put(sim.isWall(x, y, z) ? 1 : 0); });
    out << "\nVECTORS velocity float\n";
    everyCell([&](int x, int y, int z) {
        const Vector3D u = sim.velocity(x, y, z);
        put(static_cast<float>(u.x));
        put(static_cast<float>(u.y));
        put(static_cast<float>(u.z));
    });
    out << '\n';
    out.close();
    return static_cast<bool>(out);
}

}

int runHeadless(const HeadlessOptions& o) {
    std::ofstream history;
    if (!prepare(o, history)) return 1;

    Scene scene = makeScene(o.preset);
    LBMSimulator& sim = scene.sim;
    history << "step,max_speed,mean_density,probe_ux,probe_uy\n";
    Frame frame;
    int done = 0;
    for (int index = 0;; ++index) {
        render(sim, o.field, frame);
        if (!saveFrame(frame, o, index, done)) return 1;
        double top = 0.0, mass = 0.0;
        int cells = 0;
        for (int y = 0; y < sim.height(); ++y)
            for (int x = 0; x < sim.width(); ++x) {
                if (sim.isWall(x, y)) continue;
                top = std::max(top, sim.velocity(x, y).magnitude());
                mass += sim.density(x, y);
                ++cells;
            }
        const Vector2D probe = sim.velocity(scene.probeX, scene.probeY);
        history << done << ',' << top << ',' << mass / cells << ',' << probe.x << ',' << probe.y << '\n';
        if (done >= o.steps) break;
        const int n = std::min(o.every, o.steps - done);
        sim.step(n);
        done += n;
    }

    std::ofstream field(o.out / "field.csv");
    field << "x,y,wall,density,ux,uy,vorticity\n";
    field.precision(10);
    for (int y = 0; y < sim.height(); ++y)
        for (int x = 0; x < sim.width(); ++x) {
            const Vector2D u = sim.velocity(x, y);
            const bool wall = sim.isWall(x, y);
            field << x << ',' << y << ',' << wall << ',' << (wall ? 0.0 : sim.density(x, y)) << ',' << u.x << ',' << u.y << ','
                  << (wall ? 0.0 : vorticity(sim, x, y)) << '\n';
        }
    history.close();
    field.close();
    if (!history || !field) {
        std::cerr << "writing the CSV files failed\n";
        return 1;
    }
    std::cout << "wrote " << done << " steps to " << o.out.string() << "\n";
    return 0;
}

int runHeadless3D(const HeadlessOptions& o) {
    std::ofstream history;
    if (!prepare(o, history)) return 1;

    Scene3D scene = makeScene3D(o.preset3D);
    LBMSimulator3D& sim = scene.sim;
    const View3D view = defaultView(sim);
    Renderer3D renderer;
    history << "step,max_speed,mean_density,probe_ux,probe_uy,probe_uz\n";
    Frame frame;
    int done = 0;
    for (int index = 0;; ++index) {
        renderer.draw(sim, o.field, view, 1200, 560, frame);
        if (!saveFrame(frame, o, index, done)) return 1;
        double top = 0.0, mass = 0.0;
        int cells = 0;
        for (int z = 0; z < sim.depth(); ++z)
            for (int y = 0; y < sim.height(); ++y)
                for (int x = 0; x < sim.width(); ++x) {
                    if (sim.isWall(x, y, z)) continue;
                    top = std::max(top, sim.velocity(x, y, z).magnitude());
                    mass += sim.density(x, y, z);
                    ++cells;
                }
        const Vector3D probe = sim.velocity(scene.probeX, scene.probeY, scene.probeZ);
        history << done << ',' << top << ',' << mass / cells << ',' << probe.x << ',' << probe.y << ',' << probe.z << '\n';
        if (done >= o.steps) break;
        const int n = std::min(o.every, o.steps - done);
        sim.step(n);
        done += n;
    }
    history.close();
    if (!history || !saveVtk(sim, o.out / "field.vtk")) {
        std::cerr << "writing the data files failed\n";
        return 1;
    }
    std::cout << "wrote " << done << " steps to " << o.out.string() << "\n";
    return 0;
}

}

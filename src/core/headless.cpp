#include "core/headless.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iostream>
#include "raylib.h"

namespace lbm::core {

namespace {

bool savePng(Frame& frame, const std::filesystem::path& path) {
    const Image image{frame.pixels.data(), frame.width, frame.height, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    return ExportImage(image, path.string().c_str());
}

}

int runHeadless(const HeadlessOptions& o) {
    if (o.steps < 0 || o.every < 1) {
        std::cerr << "steps must be >= 0 and every must be >= 1\n";
        return 1;
    }
    std::error_code error;
    std::filesystem::create_directories(o.out, error);
    std::ofstream history(o.out / "history.csv");
    if (!history) {
        std::cerr << "can't write to " << o.out << "\n";
        return 1;
    }
    SetTraceLogLevel(LOG_WARNING);

    Scene scene = makeScene(o.preset);
    LBMSimulator& sim = scene.sim;
    history << "step,max_speed,mean_density,probe_ux,probe_uy\n";
    history.precision(10);
    Frame frame;
    int done = 0;
    for (int index = 0;; ++index) {
        render(sim, o.field, frame);
        if (!frame.finite) {
            std::cerr << "the simulation became unstable before step " << done << "\n";
            return 1;
        }
        char name[32];
        std::snprintf(name, sizeof name, "frame_%04d.png", index);
        if (!savePng(frame, o.out / name)) {
            std::cerr << "can't write " << o.out / name << "\n";
            return 1;
        }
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

}

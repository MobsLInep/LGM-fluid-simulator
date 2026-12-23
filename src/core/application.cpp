#include "core/application.h"

namespace lbm::core {

bool Application::initialize() {
    if (!sim.initialize(cfg)) return false;
    ctx.initialize(cfg.width, cfg.height, "LBM");
    renderer.initialize(cfg.width, cfg.height);
    renderer.setWindow(ctx.getWindow());
    return true;
}

void Application::run() {
    for (int f = 0; f < 200; ++f) {
        if (f == 10) sim.addImpulse(cfg.width / 2, cfg.height / 2, {1e-6, 0.0});
        sim.step();
        renderer.renderFrame(sim);
        ctx.pump();
    }
}

void Application::shutdown() {}

}

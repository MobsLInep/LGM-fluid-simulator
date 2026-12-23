#pragma once
#include "gpu/gpu_context.h"
#include "gpu/renderer.h"
#include "simulation/lbm_simulator.h"

namespace lbm::core {

class Application {
public:
    bool initialize();
    void run();
    void shutdown();
private:
    lbm::SimulationConfig cfg;
    lbm::gpu::GPUContext ctx;
    lbm::LBMSimulator sim;
    lbm::gpu::Renderer renderer;
};

}

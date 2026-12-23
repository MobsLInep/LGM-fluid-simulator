#pragma once
#include "simulation/lbm_simulator.h"

namespace lbm::gpu {

class Renderer {
public:
    bool initialize(int w, int h);
    bool setWindow(void* hwnd);
    void renderFrame(const lbm::LBMSimulator& g);
private:
    int W = 0;
    int H = 0;
    void* window = nullptr;
};

}

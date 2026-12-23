#pragma once
#include <chrono>
#include "core/render.h"
#include "core/scene.h"

namespace lbm::core {

struct WindowOptions {
    Preset preset = Preset::Cylinder;
    Field field = Field::Speed;
    // Check mode: one second after `started`, compare what is on the screen
    // with the first frame, report, and exit with 0 only if the fluid is
    // visible and has moved.
    bool check = false;
    std::chrono::steady_clock::time_point started;
};

// Opens the window and runs until it is closed. Returns an exit code.
int runWindow(const WindowOptions& options);

}

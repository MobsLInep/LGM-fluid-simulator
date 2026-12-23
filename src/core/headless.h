#pragma once
#include <filesystem>
#include "core/render.h"
#include "core/scene.h"

namespace lbm::core {

struct HeadlessOptions {
    Preset preset = Preset::Cylinder;
    Field field = Field::Speed;
    int steps = 20000;
    int every = 1000;  // steps between frames
    std::filesystem::path out = "out";
};

// Runs a preset without a window. Writes frame_NNNN.png, history.csv (one row
// per frame) and field.csv (every cell at the end). Returns an exit code.
int runHeadless(const HeadlessOptions& options);

}

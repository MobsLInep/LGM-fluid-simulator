#pragma once
#include <filesystem>
#include "core/render.h"
#include "core/scene.h"
#include "core/scene_3d.h"

namespace lbm::core {

struct HeadlessOptions {
    Preset preset = Preset::Cylinder;
    Preset3D preset3D = Preset3D::Sphere;
    Field field = Field::Speed;
    int steps = 20000;
    int every = 1000;  // steps between frames
    std::filesystem::path out = "out";
};

// Runs a preset without a window. Writes frame_NNNN.png, history.csv (one row
// per frame) and field.csv (every cell at the end). Returns an exit code.
int runHeadless(const HeadlessOptions& options);
// The same in 3D. The cells at the end go to field.vtk instead, which ParaView
// and other viewers can open.
int runHeadless3D(const HeadlessOptions& options);

}

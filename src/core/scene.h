#pragma once
#include <optional>
#include <string>
#include "simulation/lbm_simulator.h"

namespace lbm::core {

enum class Preset { Cylinder, Cavity, Channel };
std::optional<Preset> presetFromName(const std::string& name);

// A simulation set up and ready to run, with what is needed to describe it.
struct Scene {
    std::string title;
    LBMSimulator sim;
    double speed = 0.0;      // reference speed: inflow, lid or channel peak
    double length = 0.0;     // reference length: diameter, box side or channel height
    double reynolds = 0.0;
    int stepsPerFrame = 1;   // at 60 frames per second
    int probeX = 0, probeY = 0;  // where the headless mode samples the flow
};

Scene makeScene(Preset preset);
// The cylinder preset with a given number of fluid rows between the side walls.
Scene makeCylinderScene(int channelHeight);

// Pushes the fluid within `radius` cells of (x, y). The resulting speed is
// capped so that a fast drag can't make the solver unstable.
void pushFluid(LBMSimulator& sim, int x, int y, Vector2D du, int radius = 6);
// Draws or erases a wall along the line between two cells.
void drawWall(LBMSimulator& sim, int x0, int y0, int x1, int y1, bool wall, int radius = 2);

}

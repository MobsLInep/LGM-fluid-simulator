#pragma once
#include <optional>
#include <string>
#include "simulation/lbm_simulator_3d.h"

namespace lbm::core {

enum class Preset3D { Sphere, Cavity, Duct };
std::optional<Preset3D> preset3DFromName(const std::string& name);

// The 3D counterpart of Scene.
struct Scene3D {
    std::string title;
    LBMSimulator3D sim;
    double speed = 0.0;      // reference speed: inflow, lid or duct peak
    double length = 0.0;     // reference length: diameter, box side or duct height
    double reynolds = 0.0;
    int stepsPerFrame = 1;   // at 60 frames per second
    int probeX = 0, probeY = 0, probeZ = 0;
};

Scene3D makeScene3D(Preset3D preset);
// The sphere preset with a given number of fluid cells between opposite walls.
Scene3D makeSphereScene(int channelHeight);

// Pushes the fluid within `radius` cells of (x, y, z), with the same speed limit
// as in 2D.
void pushFluid(LBMSimulator3D& sim, int x, int y, int z, Vector3D du, int radius = 5);
// Draws or erases a wall along the line between two points, given in cells.
void drawWall(LBMSimulator3D& sim, Vector3D from, Vector3D to, bool wall, int radius = 2);

}

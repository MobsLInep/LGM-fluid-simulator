#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <vector>
#include "core/render.h"
#include "simulation/lbm_simulator_3d.h"

namespace lbm::core {

// Where the box is seen from, and the layer of cells it is cut through.
struct View3D {
    double turn = -0.45;  // radians around the vertical; at zero x points right, as in 2D
    double tilt = 0.32;   // radians above the horizontal
    double zoom = 1.0;
    int axis = 2;         // the cut is across x, y or z
    int cut = 0;
};

// The view a scene starts with: cut through the middle, across z.
View3D defaultView(const LBMSimulator3D& sim);
// Number of layers across the axis of the cut.
int layers(const LBMSimulator3D& sim, int axis);

// Draws the box by following one ray per pixel. Speed is shown on the cut, in
// the colours of the 2D view. Vortices glow throughout the box: the stronger,
// the brighter and the less transparent. Walls inside the box are grey.
//
// In 3D, Field::Vorticity means the part of the vorticity that belongs to
// swirling motion, 2 sqrt(Q), after the Q criterion of Hunt et al. (1988). For
// fluid that turns like a solid body it equals the vorticity. In plain shear it
// is zero, so the layers along the walls don't hide the vortices.
//
// It keeps its working memory between frames.
class Renderer3D {
public:
    void draw(const LBMSimulator3D& sim, Field field, const View3D& view, int width, int height, Frame& frame);

private:
    void measure(const LBMSimulator3D& sim, Field field, Frame& frame);

    static constexpr int kBrick = 8;
    int W = 0, H = 0, D = 0;
    std::vector<float> ux, uy, uz, value;
    std::vector<float> solid;  // 1 in wall cells
    std::vector<float> curl;   // size of the vorticity, only for Field::Vorticity
    // For every brick of 8x8x8 cells, what a ray can meet inside.
    enum : std::uint8_t { kWalls = 1, kGlow = 2 };
    std::vector<std::uint8_t> contents;
};

struct Pick {
    Vector3D point;  // on the cut, in cells
    bool inside;     // whether it is within the box
};

// The point of the cut under a pixel of a picture of the given size. Empty if
// the cut is seen edge-on.
std::optional<Pick> pick(const LBMSimulator3D& sim, const View3D& view, int width, int height, double px, double py);

}

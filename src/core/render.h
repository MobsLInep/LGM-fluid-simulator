#pragma once
#include <cstdint>
#include <vector>
#include "simulation/lbm_simulator.h"

namespace lbm::core {

enum class Field { Speed, Vorticity };

struct Rgba {
    std::uint8_t r, g, b, a;
};

struct Frame {
    int width = 0, height = 0;
    std::vector<Rgba> pixels;  // top row first
    double scale = 0.0;        // the value drawn at full brightness
    bool finite = true;        // false once the simulation has blown up
};

// Curl of the velocity, from central differences.
double vorticity(const LBMSimulator& sim, int x, int y);

// Draws one pixel per cell. Zero is black, and the brightest colour follows the
// current range, so slow flow is as visible as fast flow. Walls are grey.
void render(const LBMSimulator& sim, Field field, Frame& frame);

inline constexpr Rgba kWallColour{110, 110, 118, 255};

// The colours, for values already divided by the scale.
Rgba speedColour(double value);
Rgba vorticityColour(double value);
// The value to draw at full brightness, from the sizes of the values to draw.
// Reorders them.
double displayScale(std::vector<double>& sizes);

}

#pragma once
#include <vector>
#include "math/vector.h"
#include "raylib.h"

namespace lbm::core {

// What the window check compares: the screen, and the flow it shows. The flow
// matters because a change of colour scale alone would alter every pixel.
struct Shot {
    std::vector<Color> pixels;
    std::vector<Vector3D> velocity;
    int lit = 0;
};

// Reads back the part of the screen given by `view`.
Shot takeShot(Rectangle view, std::vector<Vector3D> velocity);
// Prints how much has changed between two shots, the second one taken `seconds`
// after the start. Returns 0 only if at least a tenth of that one is lit, and
// both the picture and the flow have moved.
int report(const Shot& first, const Shot& second, double speed, int steps, double firstFrame, double seconds);

}

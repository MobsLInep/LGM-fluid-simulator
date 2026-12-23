#pragma once
#include "core/scene.h"

namespace lbm::core {

struct StrouhalResult {
    double strouhal = 0.0;   // f D / U, zero if no shedding was found
    double blockage = 0.0;   // diameter / distance between the side walls
    int cycles = 0;
    double drift = 0.0;      // relative change in period between the two halves
};

// Vortex shedding frequency at Re = 100, from the sideways velocity behind the
// cylinder. Skips `settle` steps, then times `cycles` shedding cycles.
StrouhalResult measureStrouhal(int channelHeight, int settle = 25000, int cycles = 10);

}

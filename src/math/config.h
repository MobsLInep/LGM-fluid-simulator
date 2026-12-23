#pragma once
#include <string>

namespace lbm {

// Everything is in lattice units: one cell wide, one step long.
struct SimulationConfig {
    int width = 512;
    int height = 512;
    double tau = 0.8;        // BGK relaxation time; viscosity is (tau - 0.5) / 3
    bool periodicY = false;  // false: the top and bottom rows are solid walls

    double viscosity() const { return (tau - 0.5) / 3.0; }

    bool validate(std::string& error) const {
        if (width < 3 || height < 3) { error = "grid must be at least 3x3"; return false; }
        if (!(tau > 0.5)) { error = "tau must be > 0.5"; return false; }
        error.clear();
        return true;
    }
};

}

#pragma once
#include <algorithm>
#include <string>

namespace lbm {

// Everything is in lattice units: one cell wide, one step long.
struct SimulationConfig {
    int width = 512;
    int height = 512;
    double tau = 0.8;        // BGK relaxation time; viscosity is (tau - 0.5) / 3
    bool periodicY = false;  // false: the top and bottom rows are solid walls
    // Above zero, fluid enters through the left column at this speed and leaves
    // through the right one. At zero the domain is periodic in x.
    double inflow = 0.0;

    double viscosity() const { return (tau - 0.5) / 3.0; }

    bool validate(std::string& error) const {
        if (width < 3 || height < 3) { error = "grid must be at least 3x3"; return false; }
        if (!(tau > 0.5)) { error = "tau must be > 0.5"; return false; }
        if (!(inflow >= 0.0 && inflow <= 0.3)) { error = "inflow must be between 0 and 0.3"; return false; }
        error.clear();
        return true;
    }
};

// The same in 3D. x is the length, y the height and z the depth.
struct SimulationConfig3D {
    int width = 64;
    int height = 64;
    int depth = 64;
    double tau = 0.8;
    bool periodicY = false;  // false: a layer of wall cells at each end
    bool periodicZ = false;
    double inflow = 0.0;     // as in 2D, along x
    // Relaxation time of the part of the populations that changes sign with the
    // direction. It doesn't affect the viscosity, but it moves the walls a little
    // and decides how fast ripples from one cell to the next die out. Zero picks
    // it automatically; the same value as tau gives plain BGK.
    double tauOdd = 0.0;

    // The automatic value puts walls exactly halfway between cells. At low
    // viscosity it would be large, and the solver unstable, so it stops at 1.
    double oddRelaxation() const { return tauOdd > 0.0 ? tauOdd : std::min(1.0, 0.5 + 3.0 / 16.0 / (tau - 0.5)); }
    double viscosity() const { return (tau - 0.5) / 3.0; }

    bool validate(std::string& error) const {
        if (width < 3 || height < 3 || depth < 3) { error = "grid must be at least 3x3x3"; return false; }
        // Positions in the solver's array are stored in 32 bits.
        if ((width + 2.0) * (height + 2.0) * (depth + 2.0) > 2.2e8) { error = "grid must be below 220 million cells"; return false; }
        if (!(tau > 0.5)) { error = "tau must be > 0.5"; return false; }
        if (!(tauOdd == 0.0 || tauOdd > 0.5)) { error = "tauOdd must be 0 or > 0.5"; return false; }
        if (!(inflow >= 0.0 && inflow <= 0.3)) { error = "inflow must be between 0 and 0.3"; return false; }
        error.clear();
        return true;
    }
};

}

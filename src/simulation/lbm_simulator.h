#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "math/config.h"
#include "math/constants.h"
#include "math/vector.h"

namespace lbm {

// The nine equilibrium populations for a given density and velocity.
std::array<double, 9> equilibrium(double rho, const Vector2D& u);

// How many threads the solver uses: at most four, because beyond that they
// mostly wait for each other's memory traffic. OMP_NUM_THREADS overrides it.
int threadsUsed();

// D2Q9 lattice Boltzmann solver with BGK collision. In x the domain is periodic,
// or has an inflow on the left and an outflow on the right. In y it is either periodic or closed by a row of wall cells at each end.
// Walls reflect halfway between the wall cell and its fluid neighbour, so a
// channel `height` cells tall holds a fluid layer H = height - 2 thick.
class LBMSimulator {
public:
    bool initialize(const SimulationConfig& cfg);
    // Advances n steps. One call with a large n is much faster than many calls
    // with n = 1, because several steps are then done per trip to main memory.
    void step(int n = 1);

    // Uniform force per unit volume.
    void setBodyForce(const Vector2D& f);

    // Border cells are part of the boundary conditions, so they can't be edited
    // while the simulation runs.
    bool isEditable(int x, int y) const;
    // Turns a cell into a wall, optionally one that moves, or back into fluid.
    void setWall(int x, int y, bool wall, const Vector2D& velocity = {});
    // Solid disc of radius r.
    void addObstacle(int cx, int cy, int r);
    // Puts a cell at equilibrium with the given density and velocity.
    void setCell(int x, int y, double rho, const Vector2D& u);
    // Adds du to the velocity of one fluid cell.
    void addImpulse(int x, int y, const Vector2D& du);

    int width() const { return config.width; }
    int height() const { return config.height; }
    bool isWall(int x, int y) const { return walls[cell(x, y)] != 0; }
    double density(int x, int y) const;
    Vector2D velocity(int x, int y) const;
    // Sum of the density over the fluid cells.
    double totalMass() const;

private:
    // Each direction has its own array, with a ring of ghost cells around the
    // grid so that the main loop needs no special case at the edges.
    std::size_t cell(int x, int y) const { return static_cast<std::size_t>(y + 1) * stride + static_cast<std::size_t>(x + 1); }
    std::size_t slot(std::size_t cell, std::size_t k) const { return k * spacing + cell; }

    double* row(std::vector<double>& f, int y, std::size_t k) { return &f[slot(cell(0, y), k)]; }

    // A population that enters a wall cell and comes back out.
    struct Link {
        std::size_t from, to;
        double push;  // momentum added by a moving wall
    };

    void processRow(int y, std::vector<double>& from, std::vector<double>& to);
    void finishRow(int y, std::vector<double>& f);
    void applyOutflow(int y, std::vector<double>& f);
    void advance(int steps);
    void findLinks();

    SimulationConfig config;
    Vector2D force{0.0, 0.0};
    std::size_t stride = 0, spacing = 0;
    std::vector<double> now, next;  // take turns: each step reads one and writes the other
    std::vector<std::uint8_t> walls;
    std::vector<Vector2D> wallVelocity;
    std::vector<Link> links;             // sorted by the row they return to
    std::vector<std::size_t> firstLink;  // where each row's links start
    bool wallsChanged = true;
};

}

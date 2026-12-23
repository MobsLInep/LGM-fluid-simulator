#pragma once
#include "math/config.h"
#include "simulation/grid.h"

namespace lbm {

// D2Q9 lattice Boltzmann solver with BGK collision. In x the domain is periodic,
// or has an inflow on the left and an outflow on the right. In y it is either periodic or closed by a row of wall cells at each end.
// Walls reflect halfway between the wall cell and its fluid neighbour, so a
// channel `height` cells tall holds a fluid layer H = height - 2 thick.
class LBMSimulator {
public:
    bool initialize(const SimulationConfig& cfg);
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

    int width() const { return g.width(); }
    int height() const { return g.height(); }
    bool isWall(int x, int y) const { return g.isWall(x, y); }
    double density(int x, int y) const { return g.density(x, y); }
    Vector2D velocity(int x, int y) const;
    // Sum of the density over the fluid cells.
    double totalMass() const;

private:
    SimulationConfig config;
    LBMGrid g;
    std::vector<Vector2D> wallVelocity;
    Vector2D force{0.0, 0.0};

    bool isOutflow(int x) const { return config.inflow > 0.0 && x == width() - 1; }
    void collide();
    void stream();
};

}

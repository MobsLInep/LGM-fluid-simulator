#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "math/config.h"
#include "math/constants.h"
#include "math/vector.h"

namespace lbm {

// The nineteen equilibrium populations for a given density and velocity.
std::array<double, 19> equilibrium3D(double rho, const Vector3D& u);

// D3Q19 lattice Boltzmann solver: LBMSimulator with a third dimension. In x the
// domain is periodic, or has an inflow and an outflow. In y and in z it is either
// periodic or closed by a layer of wall cells at each end.
//
// It relaxes the even and the odd part of the populations at two different rates
// (see tauOdd), where the 2D solver has one. That costs almost nothing, places
// walls better, and calms the ripples that a coarse grid shows at low viscosity.
//
// Memory traffic limits a 3D solver, so this one stores single precision and
// updates one array in place, where the 2D solver uses double precision and two
// arrays. That is 76 bytes per cell instead of 304. To keep the rounding error
// small, it stores how far each population is from its value at rest.
class LBMSimulator3D {
public:
    bool initialize(const SimulationConfig3D& cfg);
    void step(int n = 1);

    // Uniform force per unit volume.
    void setBodyForce(const Vector3D& f);

    // Border cells are part of the boundary conditions, so they can't be edited
    // while the simulation runs.
    bool isEditable(int x, int y, int z) const;
    // Turns a cell into a wall, optionally one that moves, or back into fluid.
    void setWall(int x, int y, int z, bool wall, const Vector3D& velocity = {});
    // Solid ball of radius r.
    void addObstacle(int cx, int cy, int cz, int r);
    // Puts a cell at equilibrium with the given density and velocity.
    void setCell(int x, int y, int z, double rho, const Vector3D& u);
    // Adds du to the velocity of one fluid cell.
    void addImpulse(int x, int y, int z, const Vector3D& du);

    int width() const { return config.width; }
    int height() const { return config.height; }
    int depth() const { return config.depth; }
    std::size_t cellCount() const {
        return static_cast<std::size_t>(width()) * static_cast<std::size_t>(height()) * static_cast<std::size_t>(depth());
    }
    bool isWall(int x, int y, int z) const { return walls[cell(x, y, z)] != 0; }
    double density(int x, int y, int z) const;
    Vector3D velocity(int x, int y, int z) const;
    // The velocities of the `width` cells of one row, much faster than one by
    // one. Wall cells get the velocity of the wall.
    void velocityRow(int y, int z, float* ux, float* uy, float* uz) const;
    // Sum of the density over the fluid cells.
    double totalMass() const;

private:
    using Real = float;

    // Each direction has its own array, with a layer of ghost cells around the
    // grid. x varies fastest, then y, then z.
    std::size_t cell(int x, int y, int z) const {
        return (static_cast<std::size_t>(z + 1) * rows + static_cast<std::size_t>(y + 1)) * stride + static_cast<std::size_t>(x + 1);
    }
    std::size_t slot(std::size_t cell, std::size_t k) const { return k * spacing + cell; }
    // Where the population that moves along c[k] into a cell is kept. After an
    // even number of steps that is the cell's own slot k. After an odd number it
    // is still with the neighbour it comes from, in the opposite slot.
    std::size_t incoming(std::size_t cell, std::size_t k) const {
        const auto from = static_cast<std::size_t>(static_cast<std::ptrdiff_t>(cell) - offset[k]);
        return odd ? slot(from, static_cast<std::size_t>(d3q19::opposite[k])) : slot(cell, k);
    }

    // A population that enters a wall cell and comes back out.
    struct Link {
        std::uint32_t inside, outside;  // its slot in the fluid cell, and in the wall cell
        Real push;                      // momentum added by a moving wall
    };

    void collideRow(int y, int z);
    void wrapX(int y, int z);
    void wrapY(int z);
    void wrapZ();
    void applyOutflow(int y, int z);
    void reflect(int z);
    void findLinks();

    SimulationConfig3D config;
    Vector3D force;
    std::size_t stride = 0, rows = 0, spacing = 0;
    std::array<std::ptrdiff_t, 19> offset{};  // distance to the neighbour along c[k]
    std::vector<Real> f;
    bool odd = false;  // whether an odd number of steps has been taken
    std::vector<std::uint8_t> walls;
    std::vector<Vector3D> wallVelocity;
    std::vector<Link> links;             // sorted by the layer of their fluid cell
    std::vector<std::size_t> firstLink;  // where each layer's links start
    bool wallsChanged = true;
    bool openX = true;  // whether fluid can leave through one x end and enter at the other
};

}

#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "math/constants.h"
#include "math/vector.h"

namespace lbm {

// The nine equilibrium populations for a given density and velocity.
std::array<double, 9> equilibrium(double rho, const Vector2D& u);

class LBMGrid {
public:
    LBMGrid() = default;
    LBMGrid(int w, int h);
    void setCell(int x, int y, double rho, const Vector2D& u);
    void setWall(int x, int y, bool wall);
    double density(int x, int y) const;
    Vector2D momentum(int x, int y) const;
    bool isWall(int x, int y) const { return is_wall[cell(x, y)] != 0; }
    int width() const { return W; }
    int height() const { return H; }
    std::size_t cell(int x, int y) const { return static_cast<std::size_t>(y) * static_cast<std::size_t>(W) + static_cast<std::size_t>(x); }
    std::size_t idx(int x, int y, int k) const { return cell(x, y) * 9 + static_cast<std::size_t>(k); }

    std::vector<double> fA;
    std::vector<double> fB;
    std::vector<std::uint8_t> is_wall;

private:
    int W = 0;
    int H = 0;
};

}

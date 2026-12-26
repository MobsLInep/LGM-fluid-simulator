#include "core/render.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace lbm::core {

namespace {

// Below this everything is drawn black, so rounding noise isn't blown up.
constexpr double kSmallestScale = 1e-12;

using Colour = std::array<double, 3>;

Rgba blend(const Colour* stops, int count, double t) {
    const double p = std::clamp(t, 0.0, 1.0) * (count - 1);
    const int i = std::min(static_cast<int>(p), count - 2);
    const double f = p - i;
    const auto channel = [&](std::size_t part) {
        return static_cast<std::uint8_t>(std::lround(stops[i][part] + f * (stops[i + 1][part] - stops[i][part])));
    };
    return {channel(0), channel(1), channel(2), 255};
}

constexpr Colour kSpeed[] = {{0, 0, 0}, {50, 18, 110}, {150, 44, 128}, {236, 104, 84}, {254, 194, 110}, {252, 253, 220}};
constexpr Colour kClockwise[] = {{0, 0, 0}, {20, 80, 190}, {90, 190, 250}, {225, 245, 255}};
constexpr Colour kAnticlockwise[] = {{0, 0, 0}, {190, 45, 25}, {250, 160, 60}, {255, 245, 215}};

}

Rgba speedColour(double value) { return blend(kSpeed, 6, value); }

Rgba vorticityColour(double value) { return value < 0.0 ? blend(kClockwise, 4, -value) : blend(kAnticlockwise, 4, value); }

// Scales to the 99th percentile, so a few extreme cells at a corner don't
// darken the rest, but never lets more than a quarter of the range clip.
double displayScale(std::vector<double>& sizes) {
    if (sizes.empty()) return 0.0;
    const auto nth = sizes.begin() + static_cast<std::ptrdiff_t>(sizes.size() * 99 / 100);
    std::nth_element(sizes.begin(), nth, sizes.end());
    return std::max(*nth, 0.25 * *std::max_element(nth, sizes.end()));
}

double vorticity(const LBMSimulator& sim, int x, int y) {
    const int W = sim.width(), H = sim.height();
    const auto u = [&](int i, int j) { return sim.velocity((i + W) % W, std::clamp(j, 0, H - 1)); };
    return 0.5 * (u(x + 1, y).y - u(x - 1, y).y - u(x, y + 1).x + u(x, y - 1).x);
}

void render(const LBMSimulator& sim, Field field, Frame& frame) {
    const int W = sim.width(), H = sim.height();
    const auto cells = static_cast<std::size_t>(W) * static_cast<std::size_t>(H);
    frame.width = W;
    frame.height = H;
    frame.pixels.resize(cells);
    frame.finite = true;

    static thread_local std::vector<double> value, sizes;
    value.assign(cells, 0.0);
    sizes.clear();
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            if (sim.isWall(x, y)) continue;
            const double v = field == Field::Speed ? sim.velocity(x, y).magnitude() : vorticity(sim, x, y);
            if (!std::isfinite(v)) { frame.finite = false; continue; }
            value[static_cast<std::size_t>(y) * static_cast<std::size_t>(W) + static_cast<std::size_t>(x)] = v;
            sizes.push_back(std::abs(v));
        }

    frame.scale = displayScale(sizes);
    const double inverse = frame.scale > kSmallestScale ? 1.0 / frame.scale : 0.0;

    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const double v = inverse * value[static_cast<std::size_t>(y) * static_cast<std::size_t>(W) + static_cast<std::size_t>(x)];
            Rgba colour = kWallColour;
            if (!sim.isWall(x, y)) colour = field == Field::Speed ? speedColour(v) : vorticityColour(v);
            frame.pixels[static_cast<std::size_t>(H - 1 - y) * static_cast<std::size_t>(W) + static_cast<std::size_t>(x)] = colour;
        }
}

}

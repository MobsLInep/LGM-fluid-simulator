#include "core/strouhal.h"
#include <cmath>
#include <vector>
#include "core/scene_3d.h"

namespace lbm::core {

namespace {

// Fills in the frequency from the times at which each cycle starts.
void summarise(const std::vector<double>& crossings, double length, double speed, StrouhalResult& result) {
    const std::size_t last = crossings.size() - 1, mid = last / 2;
    const double period = (crossings[last] - crossings[0]) / static_cast<double>(last);
    const double first = (crossings[mid] - crossings[0]) / static_cast<double>(mid);
    const double second = (crossings[last] - crossings[mid]) / static_cast<double>(last - mid);
    result.strouhal = length / (period * speed);
    result.cycles = static_cast<int>(last);
    result.drift = std::abs(second - first) / period;
}

}

StrouhalResult measureStrouhal(int channelHeight, int settle, int cycles) {
    Scene s = makeCylinderScene(channelHeight);
    StrouhalResult result;
    result.blockage = s.length / channelHeight;
    s.sim.step(settle);

    // Times at which the sideways velocity turns from negative to positive. It
    // swings around zero, because the probe is on the centre line.
    std::vector<double> crossings;
    const int limit = static_cast<int>((cycles + 2) * s.length / (0.1 * s.speed));
    double before = s.sim.velocity(s.probeX, s.probeY).y;
    const int stride = 16;  // steps between samples; a cycle takes over a thousand
    for (int t = stride; t <= limit && static_cast<int>(crossings.size()) <= cycles; t += stride) {
        s.sim.step(stride);
        const double now = s.sim.velocity(s.probeX, s.probeY).y;
        if (before < 0.0 && now >= 0.0) crossings.push_back(t - stride * now / (now - before));
        before = now;
    }
    if (static_cast<int>(crossings.size()) <= cycles) return result;

    summarise(crossings, s.length, s.speed, result);
    return result;
}

StrouhalResult measureStrouhal3D(int channelHeight, int settle, int cycles) {
    Scene3D s = makeSphereScene(channelHeight);
    StrouhalResult result;
    result.blockage = s.length / channelHeight;
    s.sim.step(settle);

    // The wake of a sphere stays on one side, so the sideways velocity swings
    // around its mean instead of around zero.
    const int stride = 16;  // steps between samples; a cycle takes almost a thousand
    const auto samples = static_cast<std::size_t>((cycles + 2) * s.length / (0.13 * s.speed * stride));
    std::vector<double> sideways;
    double mean = 0.0;
    while (sideways.size() < samples) {
        s.sim.step(stride);
        sideways.push_back(s.sim.velocity(s.probeX, s.probeY, s.probeZ).y);
        mean += sideways.back() / static_cast<double>(samples);
    }
    std::vector<double> crossings;
    for (std::size_t i = 1; i < samples && static_cast<int>(crossings.size()) <= cycles; ++i) {
        const double before = sideways[i - 1] - mean, now = sideways[i] - mean;
        if (before < 0.0 && now >= 0.0) crossings.push_back(stride * (static_cast<double>(i) - now / (now - before)));
    }
    if (static_cast<int>(crossings.size()) > cycles) summarise(crossings, s.length, s.speed, result);
    return result;
}

}

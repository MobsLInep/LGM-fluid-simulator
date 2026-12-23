#include "core/strouhal.h"
#include <cmath>
#include <vector>

namespace lbm::core {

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

    const std::size_t last = crossings.size() - 1, mid = last / 2;
    const double period = (crossings[last] - crossings[0]) / static_cast<double>(last);
    const double first = (crossings[mid] - crossings[0]) / static_cast<double>(mid);
    const double second = (crossings[last] - crossings[mid]) / static_cast<double>(last - mid);
    result.strouhal = s.length / (period * s.speed);
    result.cycles = static_cast<int>(last);
    result.drift = std::abs(second - first) / period;
    return result;
}

}

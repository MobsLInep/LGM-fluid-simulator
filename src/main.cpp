#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include "core/headless.h"
#include "core/strouhal.h"
#include "core/window.h"

namespace {

const char* const kUsage = R"(Usage: lbm-fluid-simulator [options]

  --preset cylinder|cavity|channel   what to simulate (default: cylinder)
  --field speed|vorticity            what to draw (default: speed)

  --3d                run in three dimensions
    --preset sphere|cavity|duct      what to simulate then (default: sphere)

  --headless          run without a window; write PNG frames and CSV data, and
                      in 3D the whole field for ParaView
    --steps N         steps to run (default: 20000)
    --every N         steps between frames (default: 1000)
    --out DIR         where to write (default: out)

  --strouhal          measure the shedding frequency of the cylinder, or of the
                      sphere in 3D, and how the distance between the side
                      walls changes it; takes minutes
  --check-window      open the window, check that moving fluid is visible one
                      second after starting (three in 3D), and exit
  --help
)";

int reportStrouhal(bool sphere) {
    // The value for the sphere is from Johnson and Patel (1999), J. Fluid Mech.
    // 378, 19.
    const double expected = sphere ? 0.136 : 0.165;
    std::cout << (sphere ? "Sphere at Re = 300" : "Cylinder at Re = 100") << ". About " << expected
              << " is expected without side walls.\n\n"
                 "wall distance / D   D / wall distance   Strouhal   cycles   drift\n"
              << std::fixed;
    double preset = 0.0, widest = 0.0;
    for (const int height : sphere ? std::array{47, 71, 95} : std::array{180, 360, 720}) {
        const auto r = sphere ? lbm::core::measureStrouhal3D(height) : lbm::core::measureStrouhal(height);
        if (r.cycles == 0) {
            std::cout << "no steady shedding found\n";
            return 1;
        }
        std::cout << std::setprecision(1) << std::setw(17) << 1.0 / r.blockage << std::setprecision(3) << std::setw(20) << r.blockage
                  << std::setprecision(4) << std::setw(11) << r.strouhal << std::setw(9) << r.cycles << std::setw(8) << r.drift << std::endl;
        if (preset == 0.0) preset = r.strouhal;
        widest = r.strouhal;
    }
    std::cout << std::setprecision(1) << "\nThe preset's walls raise it by " << 100 * (preset / widest - 1.0)
              << "% over the widest channel, which is itself " << std::abs(100 * (widest / expected - 1.0)) << "% "
              << (widest < expected ? "below " : "above ") << std::setprecision(3) << expected << ".\n";
    return 0;
}

}

int main(int argc, char** argv) {
    using namespace lbm::core;
    const auto started = std::chrono::steady_clock::now();
    WindowOptions window;
    window.started = started;
    HeadlessOptions headless;
    bool noWindow = false, strouhal = false, threeD = false;
    std::string presetName;
    try {
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            const auto value = [&]() -> std::string {
                if (i + 1 >= argc) throw std::invalid_argument(arg + " needs a value");
                return argv[++i];
            };
            const auto number = [&] {
                const std::string text = value();
                std::size_t used = 0;
                int n = 0;
                try { n = std::stoi(text, &used); } catch (const std::exception&) { used = 0; }
                if (used == 0 || used != text.size()) throw std::invalid_argument(arg + " needs a whole number, not '" + text + "'");
                return n;
            };
            if (arg == "--help") { std::cout << kUsage; return 0; }
            else if (arg == "--3d") threeD = true;
            else if (arg == "--headless") noWindow = true;
            else if (arg == "--strouhal") strouhal = true;
            else if (arg == "--check-window") window.check = true;
            else if (arg == "--steps") headless.steps = number();
            else if (arg == "--every") headless.every = number();
            else if (arg == "--out") headless.out = value();
            else if (arg == "--preset") presetName = value();
            else if (arg == "--field") {
                const std::string name = value();
                if (name != "speed" && name != "vorticity") throw std::invalid_argument("unknown field '" + name + "'");
                window.field = headless.field = name == "speed" ? Field::Speed : Field::Vorticity;
            } else throw std::invalid_argument("unknown option " + arg);
        }
        // Which presets there are depends on --3d, which may come later.
        if (!presetName.empty()) {
            const auto flat = presetFromName(presetName);
            const auto solid = preset3DFromName(presetName);
            if (!flat && !solid) throw std::invalid_argument("unknown preset '" + presetName + "'");
            if (threeD && !solid) throw std::invalid_argument("preset '" + presetName + "' is 2D only; with --3d there are sphere, cavity and duct");
            if (!threeD && !flat) throw std::invalid_argument("preset '" + presetName + "' needs --3d");
            if (threeD) window.preset3D = headless.preset3D = *solid;
            else window.preset = headless.preset = *flat;
        }
    } catch (const std::invalid_argument& e) {
        std::cerr << e.what() << "\n\n" << kUsage;
        return 2;
    }
    if (strouhal) return reportStrouhal(threeD);
    if (threeD) return noWindow ? runHeadless3D(headless) : runWindow3D(window);
    return noWindow ? runHeadless(headless) : runWindow(window);
}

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

  --headless          run without a window; write PNG frames and CSV data
    --steps N         steps to run (default: 20000)
    --every N         steps between frames (default: 1000)
    --out DIR         where to write (default: out)

  --strouhal          measure the cylinder's shedding frequency and how the
                      distance between the side walls changes it
  --check-window      open the window, check that moving fluid is visible one
                      second after starting, and exit
  --help
)";

int reportStrouhal() {
    std::cout << "Cylinder at Re = 100. About 0.165 is expected without side walls.\n\n"
                 "wall distance / D   D / wall distance   Strouhal   cycles   drift\n"
              << std::fixed;
    double preset = 0.0, widest = 0.0;
    for (const int height : {180, 360, 720}) {
        const auto r = lbm::core::measureStrouhal(height);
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
              << "% over the widest channel, which is itself " << 100 * (widest / 0.165 - 1.0) << "% from 0.165.\n";
    return 0;
}

}

int main(int argc, char** argv) {
    using namespace lbm::core;
    const auto started = std::chrono::steady_clock::now();
    WindowOptions window;
    window.started = started;
    HeadlessOptions headless;
    bool noWindow = false, strouhal = false;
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
            else if (arg == "--headless") noWindow = true;
            else if (arg == "--strouhal") strouhal = true;
            else if (arg == "--check-window") window.check = true;
            else if (arg == "--steps") headless.steps = number();
            else if (arg == "--every") headless.every = number();
            else if (arg == "--out") headless.out = value();
            else if (arg == "--preset") {
                const std::string name = value();
                const auto preset = presetFromName(name);
                if (!preset) throw std::invalid_argument("unknown preset '" + name + "'");
                window.preset = headless.preset = *preset;
            } else if (arg == "--field") {
                const std::string name = value();
                if (name != "speed" && name != "vorticity") throw std::invalid_argument("unknown field '" + name + "'");
                window.field = headless.field = name == "speed" ? Field::Speed : Field::Vorticity;
            } else throw std::invalid_argument("unknown option " + arg);
        }
    } catch (const std::invalid_argument& e) {
        std::cerr << e.what() << "\n\n" << kUsage;
        return 2;
    }
    if (strouhal) return reportStrouhal();
    return noWindow ? runHeadless(headless) : runWindow(window);
}

#include "core/application.h"
#include <algorithm>
#include <cstddef>
#include <vector>
#include "raylib.h"
#include "simulation/lbm_simulator.h"

namespace lbm::core {

int runWindow() {
    lbm::SimulationConfig cfg;
    lbm::LBMSimulator sim;
    if (!sim.initialize(cfg)) return 1;
    sim.addImpulse(cfg.width / 2, cfg.height / 2, {0.1, 0.0});

    InitWindow(cfg.width, cfg.height, "LBM fluid simulator");
    SetTargetFPS(60);
    std::vector<Color> pixels(static_cast<std::size_t>(cfg.width) * static_cast<std::size_t>(cfg.height), BLACK);
    const Image image{pixels.data(), cfg.width, cfg.height, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    const Texture2D texture = LoadTextureFromImage(image);

    while (!WindowShouldClose()) {
        sim.step();
        for (int y = 0; y < cfg.height; ++y)
            for (int x = 0; x < cfg.width; ++x) {
                const double v = std::min(1.0, 4.0 * sim.velocity(x, y).magnitude());
                const auto level = static_cast<unsigned char>(255.0 * v);
                pixels[static_cast<std::size_t>(y * cfg.width + x)] = {level, level, level, 255};
            }
        UpdateTexture(texture, pixels.data());
        BeginDrawing();
        DrawTexture(texture, 0, 0, WHITE);
        EndDrawing();
    }
    UnloadTexture(texture);
    CloseWindow();
    return 0;
}

}

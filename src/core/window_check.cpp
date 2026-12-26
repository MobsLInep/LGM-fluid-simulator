#include "core/window_check.h"
#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <utility>
#include "core/render.h"
#include "rlgl.h"

namespace lbm::core {

Shot takeShot(Rectangle view, std::vector<Vector3D> velocity) {
    rlDrawRenderBatchActive();
    Image image = LoadImageFromScreen();
    const float sx = static_cast<float>(image.width) / static_cast<float>(GetScreenWidth());
    const float sy = static_cast<float>(image.height) / static_cast<float>(GetScreenHeight());
    ImageCrop(&image, {view.x * sx, view.y * sy, view.width * sx, view.height * sy});
    Color* colours = LoadImageColors(image);
    Shot shot;
    shot.pixels.assign(colours, colours + static_cast<std::ptrdiff_t>(image.width) * image.height);
    UnloadImageColors(colours);
    UnloadImage(image);
    const auto isWall = [](Color p) { return p.r == kWallColour.r && p.g == kWallColour.g && p.b == kWallColour.b; };
    for (const Color p : shot.pixels) shot.lit += !isWall(p) && std::max({p.r, p.g, p.b}) >= 16;
    shot.velocity = std::move(velocity);
    return shot;
}

int report(const Shot& first, const Shot& second, double speed, int steps, double firstFrame, double seconds) {
    const auto n = std::min(first.pixels.size(), second.pixels.size());
    std::size_t moved = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const Color a = first.pixels[i], b = second.pixels[i];
        moved += std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b) >= 24;
    }
    const double lit = n ? static_cast<double>(second.lit) / static_cast<double>(n) : 0.0;
    const double changed = n ? static_cast<double>(moved) / static_cast<double>(n) : 0.0;
    std::size_t faster = 0;
    for (std::size_t i = 0; i < first.velocity.size(); ++i)
        faster += (second.velocity[i] - first.velocity[i]).magnitude() > 0.1 * speed;
    const double flow = static_cast<double>(faster) / static_cast<double>(first.velocity.size());
    const bool ok = lit >= 0.1 && changed >= 0.01 && flow >= 0.01;
    std::cout << "first frame after " << firstFrame << " s; after " << seconds << " s: " << steps << " steps, " << 100 * lit
              << "% of pixels lit, " << 100 * changed << "% changed; velocity changed by over a tenth in "
              << 100 * flow << "% of cells: " << (ok ? "ok" : "FAILED") << "\n";
    return ok ? 0 : 1;
}

}

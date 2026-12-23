#include "core/window.h"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include "raylib.h"
#include "rlgl.h"

namespace lbm::core {

namespace {

constexpr int kBar = 28;  // height of the text strips above and below the fluid

using Clock = std::chrono::steady_clock;

double secondsSince(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }

// Where the fluid is drawn: as large as fits between the bars, centred.
Rectangle viewport(const LBMSimulator& sim) {
    const float screenW = static_cast<float>(GetScreenWidth()), screenH = static_cast<float>(GetScreenHeight() - 2 * kBar);
    const float zoom = std::max(0.1f, std::min(screenW / static_cast<float>(sim.width()), screenH / static_cast<float>(sim.height())));
    const float vw = zoom * static_cast<float>(sim.width()), vh = zoom * static_cast<float>(sim.height());
    return {(screenW - vw) / 2, kBar + (screenH - vh) / 2, vw, vh};
}

// What the check compares: the screen, and the flow it shows. The flow matters
// because a change of colour scale alone would alter every pixel.
struct Shot {
    std::vector<Color> pixels;
    std::vector<Vector2D> velocity;
    int lit = 0;
};

Shot takeShot(const LBMSimulator& sim) {
    const Rectangle view = viewport(sim);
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
    for (int y = 0; y < sim.height(); ++y)
        for (int x = 0; x < sim.width(); ++x) shot.velocity.push_back(sim.velocity(x, y));
    return shot;
}

int report(const Shot& first, const Shot& second, double speed, int steps, double firstFrame) {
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
    std::cout << "first frame after " << firstFrame << " s; after 1 s: " << steps << " steps, " << 100 * lit
              << "% of pixels lit, " << 100 * changed << "% changed; velocity changed by over a tenth in "
              << 100 * flow << "% of cells: " << (ok ? "ok" : "FAILED") << "\n";
    return ok ? 0 : 1;
}

}

int runWindow(const WindowOptions& options) {
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    Preset preset = options.preset;
    Field field = options.field;
    Scene scene = makeScene(preset);

    InitWindow(1200, 364 + 2 * kBar, "LBM fluid simulator");
    if (!IsWindowReady()) {
        std::cerr << "can't open a window; try --headless\n";
        return 1;
    }
    SetWindowMinSize(640, 240);
    SetTargetFPS(60);

    Frame frame;
    Texture2D texture{};
    bool paused = false;
    double noticeUntil = 0.0;
    int steps = 0, exitCode = 0;
    int lastX = 0, lastY = 0;
    bool dragging = false;
    Shot firstShot;
    double firstFrame = -1.0;

    while (!WindowShouldClose()) {
        // Keys
        // The queue also holds taps that began and ended between two frames.
        for (int key = GetKeyPressed(); key != 0; key = GetKeyPressed()) {
            if (key == KEY_ONE) preset = Preset::Cylinder;
            if (key == KEY_TWO) preset = Preset::Cavity;
            if (key == KEY_THREE) preset = Preset::Channel;
            if (key == KEY_R || key == KEY_ONE || key == KEY_TWO || key == KEY_THREE) scene = makeScene(preset);
            if (key == KEY_SPACE) paused = !paused;
            if (key == KEY_V) field = field == Field::Speed ? Field::Vorticity : Field::Speed;
        }

        // Mouse
        LBMSimulator& sim = scene.sim;
        const Rectangle view = viewport(sim);
        const float zoom = view.width / static_cast<float>(sim.width());
        const Vector2 mouse = GetMousePosition();
        const int x = static_cast<int>((mouse.x - view.x) / zoom);
        const int y = sim.height() - 1 - static_cast<int>((mouse.y - view.y) / zoom);
        const bool push = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
        const bool edit = IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
        if ((push || edit) && (dragging || CheckCollisionPointRec(mouse, view))) {
            if (!dragging) { lastX = x; lastY = y; }
            if (edit) {
                const bool erase = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
                drawWall(sim, lastX, lastY, x, y, !erase);
            } else if (x != lastX || y != lastY) {
                pushFluid(sim, x, y, {0.02 * (x - lastX), 0.02 * (y - lastY)});
            }
            dragging = true;
            lastX = x;
            lastY = y;
        } else {
            dragging = false;
        }

        // As many steps as the preset asks for, or as fit in most of a frame.
        if (!paused) {
            const auto t = Clock::now();
            for (int left = scene.stepsPerFrame; left > 0 && secondsSince(t) < 0.012;) {
                const int n = std::min(left, 10);
                sim.step(n);
                left -= n;
                steps += n;
            }
        }

        render(sim, field, frame);
        if (!frame.finite) {
            scene = makeScene(preset);
            render(scene.sim, field, frame);
            noticeUntil = GetTime() + 4.0;
        }
        if (texture.width != frame.width || texture.height != frame.height) {
            if (texture.id != 0) UnloadTexture(texture);
            const Image image{frame.pixels.data(), frame.width, frame.height, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            texture = LoadTextureFromImage(image);
        } else {
            UpdateTexture(texture, frame.pixels.data());
        }

        BeginDrawing();
        ClearBackground({24, 24, 28, 255});
        DrawTexturePro(texture, {0, 0, static_cast<float>(frame.width), static_cast<float>(frame.height)}, viewport(scene.sim), {0, 0}, 0.0f, WHITE);
        const char* status = GetTime() < noticeUntil
            ? "The simulation became unstable and was reset"
            : TextFormat("%s   Re %.0f   %s up to %.2g%s", scene.title.c_str(), scene.reynolds,
                         field == Field::Speed ? "speed" : "vorticity", frame.scale, paused ? "   PAUSED" : "");
        DrawText(status, 8, 5, 20, RAYWHITE);
        DrawText("drag: push    right-drag: wall    +shift: erase    space: pause    R: reset    V: speed/vorticity    1 2 3: preset",
                 8, GetScreenHeight() - kBar + 5, 20, LIGHTGRAY);

        if (options.check) {
            if (firstFrame < 0.0) {
                firstShot = takeShot(scene.sim);
                firstFrame = secondsSince(options.started);
            } else if (secondsSince(options.started) >= 1.0) {
                exitCode = report(firstShot, takeShot(scene.sim), scene.speed, steps, firstFrame);
                EndDrawing();
                break;
            }
        }
        EndDrawing();
    }
    if (texture.id != 0) UnloadTexture(texture);
    CloseWindow();
    return exitCode;
}

}

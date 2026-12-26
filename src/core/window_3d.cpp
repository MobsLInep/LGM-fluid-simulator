#include <algorithm>
#include <cmath>
#include <iostream>
#include "core/render_3d.h"
#include "core/window.h"
#include "core/window_check.h"
#include "raylib.h"

namespace lbm::core {

namespace {

constexpr int kBar = 28;       // height of the text strip at the top
constexpr int kHelpBar = 50;   // and at the bottom, which has two lines

constexpr double kCheckSeconds = 3.0;  // how long the window check runs

using Clock = std::chrono::steady_clock;

double secondsSince(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }

Rectangle viewport() {
    return {0, kBar, static_cast<float>(GetScreenWidth()), static_cast<float>(std::max(1, GetScreenHeight() - kBar - kHelpBar))};
}

std::vector<Vector3D> velocities(const LBMSimulator3D& sim) {
    std::vector<Vector3D> all;
    all.reserve(sim.cellCount());
    for (int z = 0; z < sim.depth(); ++z)
        for (int y = 0; y < sim.height(); ++y)
            for (int x = 0; x < sim.width(); ++x) all.push_back(sim.velocity(x, y, z));
    return all;
}

// The arrow keys and the mouse wheel, and brackets that are held down.
void moveView(const LBMSimulator3D& sim, View3D& view, double seconds) {
    const double turn = 1.5 * seconds;
    if (IsKeyDown(KEY_LEFT)) view.turn -= turn;
    if (IsKeyDown(KEY_RIGHT)) view.turn += turn;
    if (IsKeyDown(KEY_UP)) view.tilt += turn;
    if (IsKeyDown(KEY_DOWN)) view.tilt -= turn;
    view.zoom = std::clamp(view.zoom * std::exp(0.1 * static_cast<double>(GetMouseWheelMove())), 0.3, 6.0);
    if (IsKeyPressedRepeat(KEY_LEFT_BRACKET)) --view.cut;
    if (IsKeyPressedRepeat(KEY_RIGHT_BRACKET)) ++view.cut;
    view.cut = std::clamp(view.cut, 1, layers(sim, view.axis) - 2);
}

}

int runWindow3D(const WindowOptions& options) {
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    Preset3D preset = options.preset3D;
    Field field = options.field;
    Scene3D scene = makeScene3D(preset);
    View3D view = defaultView(scene.sim);

    InitWindow(1200, 560 + kBar + kHelpBar, "LBM fluid simulator 3D");
    if (!IsWindowReady()) {
        std::cerr << "can't open a window; try --headless\n";
        return 1;
    }
    SetWindowMinSize(640, 320);
    SetTargetFPS(60);

    Renderer3D renderer;
    Frame frame;
    Texture2D texture{};
    enum class Drag { None, Turn, Push, Wall } drag = Drag::None;
    Vector3D last;  // where the mouse was on the cut
    bool paused = false;
    int coarse = 2;  // screen pixels per pixel drawn, in each direction
    double noticeUntil = 0.0;
    int steps = 0, exitCode = 0;
    Shot firstShot;
    double firstFrame = -1.0;

    while (!WindowShouldClose()) {
        // The queue also holds taps that began and ended between two frames.
        for (int key = GetKeyPressed(); key != 0; key = GetKeyPressed()) {
            const Preset3D before = preset;
            if (key == KEY_ONE) preset = Preset3D::Sphere;
            if (key == KEY_TWO) preset = Preset3D::Cavity;
            if (key == KEY_THREE) preset = Preset3D::Duct;
            if (key == KEY_R || key == KEY_ONE || key == KEY_TWO || key == KEY_THREE) {
                scene = makeScene3D(preset);
                if (preset != before) view = defaultView(scene.sim);
            }
            if (key == KEY_SPACE) paused = !paused;
            if (key == KEY_V) field = field == Field::Speed ? Field::Vorticity : Field::Speed;
            if (key == KEY_LEFT_BRACKET) --view.cut;
            if (key == KEY_RIGHT_BRACKET) ++view.cut;
            if (key == KEY_C) {
                view.axis = (view.axis + 2) % 3;
                view.cut = layers(scene.sim, view.axis) / 2;
            }
        }
        LBMSimulator3D& sim = scene.sim;
        moveView(sim, view, static_cast<double>(GetFrameTime()));

        // The mouse works on the cut. Dragging anything else turns the box.
        const Rectangle area = viewport();
        const Vector2 mouse = GetMousePosition(), moved = GetMouseDelta();
        const bool left = IsMouseButtonDown(MOUSE_BUTTON_LEFT), right = IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
        const auto at = pick(sim, view, static_cast<int>(area.width), static_cast<int>(area.height), static_cast<double>(mouse.x - area.x), static_cast<double>(mouse.y - area.y));
        if (!left && !right) drag = Drag::None;
        else if (drag == Drag::None && CheckCollisionPointRec(mouse, area)) {
            const bool onCut = at && at->inside;
            drag = left ? (onCut ? Drag::Push : Drag::Turn) : (onCut ? Drag::Wall : Drag::None);
            if (at) last = at->point;
        } else if (drag == Drag::Turn) {
            view.turn += 0.006 * static_cast<double>(moved.x);
            view.tilt += 0.006 * static_cast<double>(moved.y);
        }
        if (at && drag == Drag::Wall) {
            drawWall(sim, last, at->point, !(IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)));
            last = at->point;
        } else if (at && drag == Drag::Push && (moved.x != 0.0f || moved.y != 0.0f)) {
            const Vector3D p = at->point;
            pushFluid(sim, static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), static_cast<int>(std::floor(p.z)), (p - last) * 0.05);
            last = p;
        }
        view.tilt = std::clamp(view.tilt, -1.5, 1.5);

        // As many steps as the preset asks for, or as fit in part of a frame.
        if (!paused) {
            const auto t = Clock::now();
            for (int n = 0; n < scene.stepsPerFrame && secondsSince(t) < 0.010; ++n, ++steps) sim.step();
        }

        // Draw every pixel if there is time for it, and every second or third
        // one in each direction if not.
        const auto t = Clock::now();
        renderer.draw(sim, field, view, static_cast<int>(area.width) / coarse, static_cast<int>(area.height) / coarse, frame);
        const double full = secondsSince(t) * coarse * coarse;  // for every pixel
        if (!frame.finite) {
            scene = makeScene3D(preset);
            renderer.draw(scene.sim, field, view, static_cast<int>(area.width) / coarse, static_cast<int>(area.height) / coarse, frame);
            noticeUntil = GetTime() + 4.0;
        }
        coarse = full < 0.008 ? 1 : full < 0.012 ? std::min(coarse, 2) : full < 0.060 ? 2 : full < 0.080 ? std::max(coarse, 2) : 3;
        if (texture.width != frame.width || texture.height != frame.height) {
            if (texture.id != 0) UnloadTexture(texture);
            const Image image{frame.pixels.data(), frame.width, frame.height, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            texture = LoadTextureFromImage(image);
            SetTextureFilter(texture, TEXTURE_FILTER_BILINEAR);
        } else {
            UpdateTexture(texture, frame.pixels.data());
        }

        BeginDrawing();
        ClearBackground({24, 24, 28, 255});
        DrawTexturePro(texture, {0, 0, static_cast<float>(frame.width), static_cast<float>(frame.height)}, area, {0, 0}, 0.0f, WHITE);
        const char* status = GetTime() < noticeUntil
            ? "The simulation became unstable and was reset"
            : TextFormat("%s   Re %.0f   %s up to %.2g   cut %c = %d%s", scene.title.c_str(), scene.reynolds,
                         field == Field::Speed ? "speed" : "swirl", frame.scale, "xyz"[view.axis], view.cut, paused ? "   PAUSED" : "");
        DrawText(status, 8, 5, 20, RAYWHITE);
        const int y = GetScreenHeight() - kHelpBar + 4;
        DrawText("drag on the cut: push    right-drag: wall    +shift: erase    drag beside it, or arrows: turn    wheel: zoom", 8, y, 20, LIGHTGRAY);
        DrawText("[ ]: move the cut    C: cut another way    V: speed/vortices    space: pause    R: reset    1 2 3: preset", 8, y + 22, 20, LIGHTGRAY);

        if (options.check) {
            if (firstFrame < 0.0) {
                firstShot = takeShot(area, velocities(scene.sim));
                firstFrame = secondsSince(options.started);
            } else if (secondsSince(options.started) >= kCheckSeconds) {
                exitCode = report(firstShot, takeShot(area, velocities(scene.sim)), scene.speed, steps, firstFrame, kCheckSeconds);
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

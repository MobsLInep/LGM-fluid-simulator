#include "core/render_3d.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include "simulation/lbm_simulator.h"

namespace lbm::core {

namespace {

constexpr double kSmallestScale = 1e-12;  // as in 2D
constexpr float kFaintest = 0.05f;        // share of the scale below which nothing glows
// Vortices weaker than this share of the vorticity around them count as none.
// Otherwise steady flow along a duct would show nothing but rounding errors.
constexpr double kWeakestSwirl = 0.05;

struct Colour {
    float r = 0, g = 0, b = 0;
};
Colour operator*(Colour c, float s) { return {c.r * s, c.g * s, c.b * s}; }
Colour operator+(Colour a, Colour b) { return {a.r + b.r, a.g + b.g, a.b + b.b}; }
Colour toColour(Rgba c) { return {static_cast<float>(c.r), static_cast<float>(c.g), static_cast<float>(c.b)}; }

constexpr Colour kBackground{10, 10, 14}, kEdge{150, 150, 168}, kCutEdge{120, 170, 210};

double& part(Vector3D& v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }
double part(const Vector3D& v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }

// The part of the grid that is drawn. Layers at the border that are all wall
// are left out, because they would hide what is inside.
struct Box {
    Vector3D low, high;
    bool contains(const Vector3D& p, double slack = 1e-6) const {
        for (int a = 0; a < 3; ++a)
            if (part(p, a) < part(low, a) - slack || part(p, a) > part(high, a) + slack) return false;
        return true;
    }
};

Box fluidBox(const LBMSimulator3D& sim) {
    const int size[3] = {sim.width(), sim.height(), sim.depth()};
    const auto allWall = [&](int axis, int layer) {
        const int p = (axis + 1) % 3, q = (axis + 2) % 3;
        int at[3];
        at[axis] = layer;
        for (at[p] = 0; at[p] < size[p]; ++at[p])
            for (at[q] = 0; at[q] < size[q]; ++at[q])
                if (!sim.isWall(at[0], at[1], at[2])) return false;
        return true;
    };
    Box box;
    for (int a = 0; a < 3; ++a) {
        const bool first = allWall(a, 0), last = allWall(a, size[a] - 1);
        part(box.low, a) = first ? 1 : 0;
        part(box.high, a) = last ? size[a] - 1 : size[a];
    }
    return box;
}

// A camera that looks at the middle of the box, with a little perspective.
struct Eye {
    Vector3D position, forward, right, up;
    double focal, centreX, centreY;  // in pixels

    Eye(const LBMSimulator3D& sim, const View3D& view, int width, int height) {
        const Vector3D size{static_cast<double>(sim.width()), static_cast<double>(sim.height()), static_cast<double>(sim.depth())};
        const Vector3D back{std::sin(view.turn) * std::cos(view.tilt), std::sin(view.tilt), std::cos(view.turn) * std::cos(view.tilt)};
        forward = back * -1.0;
        right = Vector3D{std::cos(view.turn), 0.0, -std::sin(view.turn)};
        up = right.cross(forward);
        const double distance = 2.0 * size.magnitude();
        position = size * 0.5 + back * distance;
        // Zoom so that the box just fits in the default view. Its size then
        // stays the same as it turns.
        const View3D start;
        const Vector3D b{std::sin(start.turn) * std::cos(start.tilt), std::sin(start.tilt), std::cos(start.turn) * std::cos(start.tilt)};
        const Vector3D r{std::cos(start.turn), 0.0, -std::sin(start.turn)}, u = b.cross(r);
        focal = std::numeric_limits<double>::infinity();
        for (int i = 0; i < 8; ++i) {
            const Vector3D corner{(i & 1 ? 0.5 : -0.5) * size.x, (i & 2 ? 0.5 : -0.5) * size.y, (i & 4 ? 0.5 : -0.5) * size.z};
            const double away = distance - corner.dot(b);
            focal = std::min({focal, 0.47 * width * away / std::abs(corner.dot(r)), 0.47 * height * away / std::abs(corner.dot(u))});
        }
        focal *= view.zoom;
        centreX = 0.5 * width;
        centreY = 0.5 * height;
    }
    Vector3D ray(double px, double py) const {
        return (forward + right * ((px - centreX) / focal) + up * ((centreY - py) / focal)).normalize();
    }
    // The pixel at which a point is seen, in x and y.
    Vector2D project(const Vector3D& p) const {
        const Vector3D d = p + position * -1.0;
        const double scale = focal / d.dot(forward);
        return {centreX + scale * d.dot(right), centreY - scale * d.dot(up)};
    }
};

// Distances at which a ray enters and leaves the box.
bool crossBox(const Box& box, const Vector3D& from, const Vector3D& ray, double& in, double& out) {
    in = 0.0;
    out = std::numeric_limits<double>::infinity();
    for (int a = 0; a < 3; ++a) {
        const double inverse = 1.0 / part(ray, a);  // may be infinite, which works out
        const double t0 = (part(box.low, a) - part(from, a)) * inverse, t1 = (part(box.high, a) - part(from, a)) * inverse;
        in = std::max(in, std::min(t0, t1));
        out = std::min(out, std::max(t0, t1));
    }
    return in < out;
}

// Blends a smooth line, a little over a pixel wide, into a picture.
void drawLine(Frame& frame, Vector2D a, Vector2D b, Colour colour, double strength) {
    const Vector2D along = (b - a).normalize();
    const double length = (b - a).magnitude();
    const bool flat = std::abs(along.x) > std::abs(along.y);
    // One step per row or column of pixels, and the few pixels around it.
    const double from = flat ? std::min(a.x, b.x) : std::min(a.y, b.y), to = flat ? std::max(a.x, b.x) : std::max(a.y, b.y);
    const int first = std::max(0, static_cast<int>(from) - 1), last = std::min(flat ? frame.width : frame.height, static_cast<int>(to) + 2);
    if (length == 0.0) return;
    for (int i = first; i < last; ++i) {
        const double t = (i + 0.5 - (flat ? a.x : a.y)) / (flat ? along.x : along.y);
        const int middle = static_cast<int>(std::floor(flat ? a.y + t * along.y : a.x + t * along.x));
        for (int j = middle - 2; j <= middle + 2; ++j) {
            const int x = flat ? i : j, y = flat ? j : i;
            if (x < 0 || y < 0 || x >= frame.width || y >= frame.height) continue;
            const Vector2D d = Vector2D{x + 0.5, y + 0.5} - a;
            const Vector2D off = d - along * std::clamp(d.dot(along), 0.0, length);
            const double cover = strength * std::clamp(1.2 - off.magnitude(), 0.0, 1.0);
            Rgba& pixel = frame.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(frame.width) + static_cast<std::size_t>(x)];
            const auto blend = [&](std::uint8_t& old, float now) { old = static_cast<std::uint8_t>(std::lround(old + cover * (static_cast<double>(now) - old))); };
            blend(pixel.r, colour.r);
            blend(pixel.g, colour.g);
            blend(pixel.b, colour.b);
        }
    }
}

// Draws the edges of the box that are in front of its inside, or the others.
void drawEdges(Frame& frame, const Box& box, const Eye& eye, bool front) {
    const auto facesEye = [&](int axis, bool high) {
        const double e = part(eye.position, axis);
        return high ? e > part(box.high, axis) : e < part(box.low, axis);
    };
    for (int axis = 0; axis < 3; ++axis) {
        const int p = (axis + 1) % 3, q = (axis + 2) % 3;
        for (int i = 0; i < 4; ++i) {
            const bool highP = i & 1, highQ = i & 2;
            if ((facesEye(p, highP) || facesEye(q, highQ)) != front) continue;
            Vector3D a = box.low, b = box.high;
            part(a, p) = part(b, p) = part(highP ? box.high : box.low, p);
            part(a, q) = part(b, q) = part(highQ ? box.high : box.low, q);
            drawLine(frame, eye.project(a), eye.project(b), kEdge, front ? 0.75 : 0.3);
        }
    }
}

void drawOutline(Frame& frame, const Box& box, const Eye& eye, const View3D& view) {
    const int p = (view.axis + 1) % 3, q = (view.axis + 2) % 3;
    Vector3D corner[4];
    for (int i = 0; i < 4; ++i) {
        part(corner[i], view.axis) = view.cut + 0.5;
        part(corner[i], p) = part(i == 1 || i == 2 ? box.high : box.low, p);
        part(corner[i], q) = part(i >= 2 ? box.high : box.low, q);
    }
    for (int i = 0; i < 4; ++i) drawLine(frame, eye.project(corner[i]), eye.project(corner[(i + 1) % 4]), kCutEdge, 0.6);
}

}

int layers(const LBMSimulator3D& sim, int axis) { return axis == 0 ? sim.width() : axis == 1 ? sim.height() : sim.depth(); }

View3D defaultView(const LBMSimulator3D& sim) {
    View3D view;
    view.cut = sim.depth() / 2;
    return view;
}

std::optional<Pick> pick(const LBMSimulator3D& sim, const View3D& view, int width, int height, double px, double py) {
    const Eye eye(sim, view, width, height);
    const Vector3D ray = eye.ray(px, py);
    if (std::abs(part(ray, view.axis)) < 0.08) return std::nullopt;
    const double t = (view.cut + 0.5 - part(eye.position, view.axis)) / part(ray, view.axis);
    const Vector3D point = eye.position + ray * t;
    return Pick{point, fluidBox(sim).contains(point)};
}

// Works out the value to draw in every cell, and which bricks matter.
void Renderer3D::measure(const LBMSimulator3D& sim, Field field, Frame& frame) {
    W = sim.width();
    H = sim.height();
    D = sim.depth();
    const std::size_t cells = sim.cellCount();
    const auto w = static_cast<std::size_t>(W), layer = w * static_cast<std::size_t>(H);
    for (auto* v : {&ux, &uy, &uz, &value, &solid, &curl}) v->resize(cells);
#ifdef _OPENMP
#pragma omp parallel for num_threads(threadsUsed()) schedule(static)
#endif
    for (int z = 0; z < D; ++z)
        for (int y = 0; y < H; ++y) {
            const std::size_t i = static_cast<std::size_t>(z) * layer + static_cast<std::size_t>(y) * w;
            sim.velocityRow(y, z, &ux[i], &uy[i], &uz[i]);
            for (int x = 0; x < W; ++x) solid[i + static_cast<std::size_t>(x)] = sim.isWall(x, y, z) ? 1.0f : 0.0f;
        }

    bool finite = true;
#ifdef _OPENMP
#pragma omp parallel for num_threads(threadsUsed()) schedule(static) reduction(&& : finite)
#endif
    for (int z = 0; z < D; ++z)
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const std::size_t i = static_cast<std::size_t>(z) * layer + static_cast<std::size_t>(y) * w + static_cast<std::size_t>(x);
                float v = 0.0f;
                if (solid[i] == 0.0f) {
                    if (field == Field::Speed) {
                        v = std::sqrt(ux[i] * ux[i] + uy[i] * uy[i] + uz[i] * uz[i]);
                    } else {
                        // Velocity gradients from central differences,
                        // one-sided at the ends of the grid.
                        const std::size_t x0 = x > 0 ? 1 : 0, x1 = x < W - 1 ? 1 : 0;
                        const std::size_t y0 = y > 0 ? w : 0, y1 = y < H - 1 ? w : 0;
                        const std::size_t z0 = z > 0 ? layer : 0, z1 = z < D - 1 ? layer : 0;
                        const float sx = x0 && x1 ? 0.5f : 1.0f, sy = y0 && y1 ? 0.5f : 1.0f, sz = z0 && z1 ? 0.5f : 1.0f;
                        const float xx = sx * (ux[i + x1] - ux[i - x0]), xy = sy * (ux[i + y1] - ux[i - y0]), xz = sz * (ux[i + z1] - ux[i - z0]);
                        const float yx = sx * (uy[i + x1] - uy[i - x0]), yy = sy * (uy[i + y1] - uy[i - y0]), yz = sz * (uy[i + z1] - uy[i - z0]);
                        const float zx = sx * (uz[i + x1] - uz[i - x0]), zy = sy * (uz[i + y1] - uz[i - y0]), zz = sz * (uz[i + z1] - uz[i - z0]);
                        const float Q = -0.5f * (xx * xx + yy * yy + zz * zz) - xy * yx - xz * zx - yz * zy;
                        v = std::isfinite(Q) ? 2.0f * std::sqrt(std::max(0.0f, Q)) : Q;
                        curl[i] = std::sqrt((zy - yz) * (zy - yz) + (xz - zx) * (xz - zx) + (yx - xy) * (yx - xy));
                    }
                    if (!std::isfinite(v)) { finite = false; v = 0.0f; }
                }
                value[i] = v;
            }
    frame.finite = finite;

    // One cell in seven is plenty to find the scale.
    const auto scaleOf = [&](const std::vector<float>& values) {
        std::vector<double> sizes;
        sizes.reserve(cells / 7 + 1);
        for (std::size_t i = 0; i < cells; i += cells > 100000 ? 7 : 1)
            if (solid[i] == 0.0f && std::isfinite(values[i])) sizes.push_back(static_cast<double>(values[i]));
        return displayScale(sizes);
    };
    frame.scale = scaleOf(value);
    if (field == Field::Vorticity) frame.scale = std::max(frame.scale, kWeakestSwirl * scaleOf(curl));

    // A brick also covers the first cells of the next one, because a point
    // between the two is interpolated from both.
    const int bw = (W + kBrick - 1) / kBrick, bh = (H + kBrick - 1) / kBrick, bd = (D + kBrick - 1) / kBrick;
    contents.assign(static_cast<std::size_t>(bw) * static_cast<std::size_t>(bh) * static_cast<std::size_t>(bd), 0);
    const float faintest = field == Field::Vorticity ? kFaintest * static_cast<float>(frame.scale) : std::numeric_limits<float>::infinity();
#ifdef _OPENMP
#pragma omp parallel for num_threads(threadsUsed()) schedule(static)
#endif
    for (int bz = 0; bz < bd; ++bz)
        for (int by = 0; by < bh; ++by)
            for (int bx = 0; bx < bw; ++bx) {
                bool wall = false, glow = false;
                for (int z = bz * kBrick; z <= std::min(D - 1, (bz + 1) * kBrick); ++z)
                    for (int y = by * kBrick; y <= std::min(H - 1, (by + 1) * kBrick); ++y)
                        for (int x = bx * kBrick; x <= std::min(W - 1, (bx + 1) * kBrick); ++x) {
                            const std::size_t i = static_cast<std::size_t>(z) * layer + static_cast<std::size_t>(y) * w + static_cast<std::size_t>(x);
                            glow = glow || value[i] > faintest;
                            wall = wall || solid[i] != 0.0f;
                        }
                contents[static_cast<std::size_t>((bz * bh + by) * bw + bx)] = static_cast<std::uint8_t>((wall ? kWalls : 0) | (glow ? kGlow : 0));
            }
}

void Renderer3D::draw(const LBMSimulator3D& sim, Field field, const View3D& view, int width, int height, Frame& frame) {
    measure(sim, field, frame);
    frame.width = width;
    frame.height = height;
    const auto byte = [](float v) { return static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.0f, 255.0f))); };
    frame.pixels.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), {byte(kBackground.r), byte(kBackground.g), byte(kBackground.b), 255});

    const Box box = fluidBox(sim);
    const Eye eye(sim, view, width, height);
    drawEdges(frame, box, eye, false);
    const float inverse = frame.scale > kSmallestScale ? static_cast<float>(1.0 / frame.scale) : 0.0f;
    const auto w = static_cast<std::size_t>(W), layer = w * static_cast<std::size_t>(H);

    // Colour and opacity of one cell's depth of glowing fluid.
    std::array<Colour, 256> glow;
    std::array<float, 256> opacity;
    for (int i = 0; i < 256; ++i) {
        const float v = static_cast<float>(i) / 255.0f, above = std::max(0.0f, (v - kFaintest) / (1.0f - kFaintest));
        glow[static_cast<std::size_t>(i)] = toColour(speedColour(0.1 + 0.9 * std::sqrt(static_cast<double>(v))));
        opacity[static_cast<std::size_t>(i)] = 0.3f * above;
    }

    // Values are known at the middle of each cell and interpolated in between.
    // The border layers that aren't drawn aren't used either.
    const float lowX = static_cast<float>(box.low.x), highX = static_cast<float>(box.high.x) - 1.001f;
    const float lowY = static_cast<float>(box.low.y), highY = static_cast<float>(box.high.y) - 1.001f;
    const float lowZ = static_cast<float>(box.low.z), highZ = static_cast<float>(box.high.z) - 1.001f;
    struct Place {
        std::size_t cell;
        int x, y, z;
        float fx, fy, fz;
    };
    const auto placeAt = [&](float px, float py, float pz) {
        const float x = std::min(std::max(px - 0.5f, lowX), highX);
        const float y = std::min(std::max(py - 0.5f, lowY), highY);
        const float z = std::min(std::max(pz - 0.5f, lowZ), highZ);
        const int i = static_cast<int>(x), j = static_cast<int>(y), k = static_cast<int>(z);
        return Place{static_cast<std::size_t>(k) * layer + static_cast<std::size_t>(j) * w + static_cast<std::size_t>(i), i, j, k,
                     x - static_cast<float>(i), y - static_cast<float>(j), z - static_cast<float>(k)};
    };
    const auto place = [&](const Vector3D& p) { return placeAt(static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)); };
    const auto sample = [&](const std::vector<float>& v, const Place& at) {
        const float* p = v.data() + at.cell;
        const auto mix = [](float a, float b, float t) { return a + t * (b - a); };
        const float front = mix(mix(p[0], p[1], at.fx), mix(p[w], p[w + 1], at.fx), at.fy);
        p += layer;
        const float behind = mix(mix(p[0], p[1], at.fx), mix(p[w], p[w + 1], at.fx), at.fy);
        return mix(front, behind, at.fz);
    };
    const auto shade = [&](const Vector3D& p, const Vector3D& ray) {
        // The slope of the wall density points into the wall. It is taken over a
        // few cells, which hides the steps between them.
        Vector3D slope;
        for (int a = 0; a < 3; ++a) {
            Vector3D e;
            part(e, a) = 1.6;
            part(slope, a) = static_cast<double>(sample(solid, place(p + e)) - sample(solid, place(p + e * -1.0)));
        }
        const Vector3D light = (ray + eye.up * -0.6 + eye.right * 0.3).normalize();
        const double lit = std::max(0.0, slope.normalize().dot(light));
        return toColour(kWallColour) * static_cast<float>(0.35 + 1.05 * lit);
    };

    const int bw = (W + kBrick - 1) / kBrick, bh = (H + kBrick - 1) / kBrick;
#ifdef _OPENMP
#pragma omp parallel for num_threads(threadsUsed()) schedule(dynamic, 4)
#endif
    for (int py = 0; py < height; ++py)
        for (int px = 0; px < width; ++px) {
            const Vector3D ray = eye.ray(px + 0.5, py + 0.5);
            double in = 0.0, out = 0.0;
            if (!crossBox(box, eye.position, ray, in, out)) continue;
            Colour colour;
            float clear = 1.0f;  // how much still shows through from behind
            const auto add = [&](Colour c, float cover) {
                colour = colour + c * (clear * cover);
                clear *= 1.0f - cover;
            };
            const double cut = (view.cut + 0.5 - part(eye.position, view.axis)) / part(ray, view.axis);
            bool cutAhead = cut > in && cut < out;
            const auto drawCut = [&] {
                if (field == Field::Speed) add(toColour(speedColour(static_cast<double>(inverse * sample(value, place(eye.position + ray * cut))))), 1.0f);
                cutAhead = false;
            };

            // The same position in single precision, from where the ray enters.
            const Vector3D start = eye.position + ray * in;
            const float sx = static_cast<float>(start.x), sy = static_cast<float>(start.y), sz = static_cast<float>(start.z);
            const float rx = static_cast<float>(ray.x), ry = static_cast<float>(ray.y), rz = static_cast<float>(ray.z);
            const float turnX = std::abs(rx) > 1e-6f ? 1.0f / rx : 1e6f, turnY = std::abs(ry) > 1e-6f ? 1.0f / ry : 1e6f, turnZ = std::abs(rz) > 1e-6f ? 1.0f / rz : 1e6f;
            const float end = static_cast<float>(out - in), cutAt = static_cast<float>(cut - in);
            // Starting at a whole distance from the eye makes neighbouring rays
            // look at neighbouring points, so that thin layers don't turn into
            // a pattern.
            float length = 1.0f;
            for (float t = static_cast<float>(1.0 - (in - std::floor(in))); t < end && clear > 0.02f; t += length) {
                if (cutAhead && t > cutAt) drawCut();
                const float x = sx + t * rx, y = sy + t * ry, z = sz + t * rz;
                const Place at = placeAt(x, y, z);
                const int bx = at.x / kBrick, by = at.y / kBrick, bz = at.z / kBrick;
                const std::uint8_t inside = contents[static_cast<std::size_t>((bz * bh + by) * bw + bx)];
                length = 1.0f;
                if (!inside) {
                    // Nothing to see in this brick, so go to its far side.
                    const float leaveX = (static_cast<float>((bx + (rx > 0.0f)) * kBrick) + 0.5f - x) * turnX;
                    const float leaveY = (static_cast<float>((by + (ry > 0.0f)) * kBrick) + 0.5f - y) * turnY;
                    const float leaveZ = (static_cast<float>((bz + (rz > 0.0f)) * kBrick) + 0.5f - z) * turnZ;
                    length = 1.0f + static_cast<float>(static_cast<int>(std::clamp(std::min({leaveX, leaveY, leaveZ}), 0.0f, 1000.0f)));
                    continue;
                }
                if (inside & kWalls) {
                    const float wall = sample(solid, at);
                    if (wall > 0.5f) {
                        double before = in + t - 1.0, after = in + t;
                        for (int i = 0; i < 6; ++i) {
                            const double middle = 0.5 * (before + after);
                            (sample(solid, place(eye.position + ray * middle)) > 0.5f ? after : before) = middle;
                        }
                        if (cutAhead && after > cut) drawCut();
                        add(shade(eye.position + ray * after, ray), 1.0f);
                        break;
                    }
                    if (wall > 0.0f) length = 0.25f;  // close to a wall, so as not to step over its edge
                }
                if (inside & kGlow) {
                    const auto i = static_cast<std::size_t>(std::min(255.0f, 255.0f * inverse * sample(value, at)));
                    add(glow[i], length * opacity[i]);
                    if (i > 80) length = std::min(length, 0.5f);  // strong vortices can be thin
                }
            }
            if (cutAhead && clear > 0.02f) drawCut();
            Rgba& pixel = frame.pixels[static_cast<std::size_t>(py) * static_cast<std::size_t>(width) + static_cast<std::size_t>(px)];
            add(toColour(pixel), 1.0f);
            pixel = {byte(colour.r), byte(colour.g), byte(colour.b), 255};
        }
    drawOutline(frame, box, eye, view);
    drawEdges(frame, box, eye, true);
}

}

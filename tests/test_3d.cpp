#include <doctest/doctest.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>
#include <vector>
#include "simulation/lbm_simulator.h"
#include "simulation/lbm_simulator_3d.h"

using namespace lbm;

namespace {

constexpr double kPi = 3.14159265358979323846;

// The method written out as in a textbook: double precision, two arrays, one
// cell at a time, periodic on every side. Slow, but simple enough to trust.
struct Textbook {
    int W, H, D;
    double tau, tauOdd;
    Vector3D force;
    std::vector<std::array<double, 19>> f;
    std::vector<char> wall;
    std::vector<Vector3D> wallVelocity;

    explicit Textbook(const SimulationConfig3D& cfg) : W(cfg.width), H(cfg.height), D(cfg.depth), tau(cfg.tau), tauOdd(cfg.oddRelaxation()), f(static_cast<std::size_t>(W * H * D), equilibrium3D(1.0, {})), wall(f.size(), 0), wallVelocity(f.size()) {}
    std::size_t at(int x, int y, int z) const { return static_cast<std::size_t>((((z + D) % D) * H + (y + H) % H) * W + (x + W) % W); }
    void setWall(int x, int y, int z, bool on, Vector3D u = {}) {
        if ((wall[at(x, y, z)] != 0) != on) f[at(x, y, z)] = equilibrium3D(1.0, {});
        wall[at(x, y, z)] = on;
        wallVelocity[at(x, y, z)] = u;
    }
    double density(int x, int y, int z) const {
        double rho = 0.0;
        for (const double v : f[at(x, y, z)]) rho += v;
        return rho;
    }
    Vector3D velocity(int x, int y, int z) const {
        Vector3D j;
        for (std::size_t k = 0; k < 19; ++k) j += d3q19::c[k] * f[at(x, y, z)][k];
        return j / density(x, y, z);
    }
    void step() {
        auto out = f;
        for (int z = 0; z < D; ++z)
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x) {
                    if (wall[at(x, y, z)]) continue;
                    const auto feq = equilibrium3D(density(x, y, z), velocity(x, y, z));
                    for (std::size_t k = 0; k < 19; ++k) {
                        const auto back = static_cast<std::size_t>(d3q19::opposite[k]);
                        const double lack = feq[k] - f[at(x, y, z)][k], lackBack = feq[back] - f[at(x, y, z)][back];
                        out[at(x, y, z)][k] += 0.5 * (lack + lackBack) / tau + 0.5 * (lack - lackBack) / tauOdd + d3q19::w[k] / cs2 * d3q19::c[k].dot(force);
                    }
                }
        for (int z = 0; z < D; ++z)
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x) {
                    if (wall[at(x, y, z)]) continue;
                    for (std::size_t k = 0; k < 19; ++k) {
                        const auto& c = d3q19::c[k];
                        const std::size_t from = at(x - static_cast<int>(c.x), y - static_cast<int>(c.y), z - static_cast<int>(c.z));
                        f[at(x, y, z)][k] = wall[from]
                            ? out[at(x, y, z)][static_cast<std::size_t>(d3q19::opposite[k])] + 2.0 * d3q19::w[k] / cs2 * c.dot(wallVelocity[from])
                            : out[from][k];
                    }
                }
    }
};

// Square duct with n x n fluid cells across, driven along x. Returns the
// relative L2 error against the exact series, without rescaling anything.
double ductError(int n, double peak, bool& steady) {
    SimulationConfig3D cfg;
    cfg.width = 3;
    cfg.height = cfg.depth = n + 2;
    cfg.tau = 0.8;
    LBMSimulator3D sim;
    REQUIRE(sim.initialize(cfg));
    // The peak speed of a square duct is 0.07367 F n^2 / nu.
    const double force = peak * cfg.viscosity() / (0.0736713 * n * n);
    sim.setBodyForce({force, 0.0, 0.0});
    steady = false;
    double last = 0.0;
    for (int block = 0; block < 100 && !steady; ++block) {
        sim.step(n * n);
        const double now = sim.velocity(1, cfg.height / 2, cfg.depth / 2).x;
        steady = std::abs(now - last) < 1e-6 * std::abs(now);
        last = now;
    }
    const auto exact = [&](double y, double z) {  // from the centre, in units of n
        double sum = 0.0;
        for (int i = 1; i < 60; i += 2) {
            const double sign = i % 4 == 1 ? 1.0 : -1.0;
            sum += sign / (i * i * i) * (1.0 - std::cosh(i * kPi * z) / std::cosh(i * kPi / 2)) * std::cos(i * kPi * y);
        }
        return 4.0 * force * n * n / (kPi * kPi * kPi * cfg.viscosity()) * sum;
    };
    double diff = 0.0, ref = 0.0;
    for (int z = 1; z <= n; ++z)
        for (int y = 1; y <= n; ++y) {
            const double u = exact((y - 0.5) / n - 0.5, (z - 0.5) / n - 0.5);
            diff += std::pow(sim.velocity(1, y, z).x - u, 2);
            ref += u * u;
        }
    return std::sqrt(diff / ref);
}

// Slow flow through a cubic array of balls: one ball of radius r in a periodic
// box of side L. Returns the drag relative to a lone ball in an endless fluid.
double arrayDrag(int L, int r, double& chi) {
    SimulationConfig3D cfg;
    cfg.width = cfg.height = cfg.depth = L;
    cfg.tau = 0.8;
    cfg.periodicY = cfg.periodicZ = true;
    LBMSimulator3D sim;
    REQUIRE(sim.initialize(cfg));
    sim.addObstacle(L / 2, L / 2, L / 2, r);
    int solid = 0;
    for (int z = 0; z < L; ++z)
        for (int y = 0; y < L; ++y)
            for (int x = 0; x < L; ++x) solid += sim.isWall(x, y, z);
    // The ball is made of cubes, so size it by its volume.
    const double radius = std::cbrt(3.0 * solid / (4.0 * kPi));
    chi = 2.0 * radius / L;
    const double volume = L * L * L, force = 1e-6;
    sim.setBodyForce({force, 0.0, 0.0});
    const auto meanSpeed = [&] {
        double sum = 0.0;
        for (int z = 0; z < L; ++z)
            for (int y = 0; y < L; ++y)
                for (int x = 0; x < L; ++x) sum += sim.velocity(x, y, z).x;
        return sum / volume;
    };
    double before = 0.0, now = meanSpeed();
    for (int block = 0; block < 200 && (block == 0 || std::abs(now - before) > 1e-5 * now); ++block) {
        sim.step(L * L / 4);
        before = now;
        now = meanSpeed();
    }
    // In a steady state the ball carries the whole force on the fluid, plus the
    // pressure gradient that the force stands for, over its own volume.
    return force * volume / (6.0 * kPi * cfg.viscosity() * radius * now);
}

}

TEST_CASE("3D: the in-place solver matches a textbook version") {
    const int W = 14, H = 11, D = 9;
    SimulationConfig3D cfg;
    cfg.width = W;
    cfg.height = H;
    cfg.depth = D;
    cfg.tau = 0.6;
    cfg.periodicY = cfg.periodicZ = true;
    LBMSimulator3D sim;
    REQUIRE(sim.initialize(cfg));
    Textbook book(cfg);
    const auto wall = [&](int x, int y, int z, bool on, Vector3D u = {}) {
        sim.setWall(x, y, z, on, u);
        book.setWall(x, y, z, on, u);
    };
    const Vector3D force{2e-5, -1e-5, 3e-5};
    sim.setBodyForce(force);
    book.force = force;
    for (int z = 0; z < D; ++z)
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const double rho = 1.0 + 0.01 * std::sin(x + 2 * y + 3 * z);
                const Vector3D u{0.04 * std::sin(2 * y + z), 0.05 * std::cos(3 * z + x), 0.03 * std::sin(x + y)};
                sim.setCell(x, y, z, rho, u);
                book.f[book.at(x, y, z)] = equilibrium3D(rho, u);
            }
    // Walls inside, on the faces, on an edge and in a corner, one of them moving.
    for (int z = 3; z < 6; ++z)
        for (int y = 4; y < 7; ++y) wall(5, y, z, true, {0.02, 0.03, -0.04});
    for (int i = 2; i < 7; ++i) { wall(0, i, 4, true); wall(i, H - 1, 2, true); wall(i + 1, 3, 0, true); wall(i, 0, D - 1, true); }
    wall(0, 0, 0, true);

    // Odd and even numbers of steps, with edits after each: the solver keeps
    // its populations in different places after the two.
    for (const int n : {1, 2, 5, 30}) {
        sim.step(n);
        for (int i = 0; i < n; ++i) book.step();
        double worst = 0.0;
        for (int z = 0; z < D; ++z)
            for (int y = 0; y < H; ++y) {
                std::array<float, 14> ux, uy, uz;
                sim.velocityRow(y, z, ux.data(), uy.data(), uz.data());
                for (int x = 0; x < W; ++x) {
                    if (sim.isWall(x, y, z)) continue;
                    const auto i = static_cast<std::size_t>(x);
                    const Vector3D u = sim.velocity(x, y, z), v = book.velocity(x, y, z);
                    worst = std::max({worst, (u - v).magnitude(), std::abs(sim.density(x, y, z) - book.density(x, y, z)),
                                      (u - Vector3D{ux[i], uy[i], uz[i]}).magnitude()});
                }
            }
        CAPTURE(n);
        CHECK(worst < 2e-6);
        wall(n % 7 + 3, 8, 7, true, {0.0, 0.01, 0.02});
        wall(5, 5, 4, false);
        wall(0, n % 5 + 2, 4, false);
        sim.addImpulse(9, 0, 8, {0.03, -0.02, 0.01});
        if (!book.wall[book.at(9, 0, 8)])
            book.f[book.at(9, 0, 8)] = equilibrium3D(book.density(9, 0, 8), book.velocity(9, 0, 8) + Vector3D{0.03, -0.02, 0.01});
    }
}

// The 3D lattice, seen along one axis, is exactly the 2D lattice. So a scene
// that doesn't change along that axis must give the 2D solver's result, and
// everything measured there holds here.
TEST_CASE("3D: a scene that is the same at every depth matches the 2D solver") {
    const int W = 90, H = 42, D = 5;
    SimulationConfig flat;
    flat.width = W;
    flat.height = H;
    flat.tau = 0.56;
    flat.inflow = 0.08;
    LBMSimulator two;
    REQUIRE(two.initialize(flat));
    two.setBodyForce({1e-6, 5e-6});
    two.addObstacle(22, 19, 5);

    for (const bool alongZ : {true, false}) {
        CAPTURE(alongZ);
        LBMSimulator reference = two;
        SimulationConfig3D cfg;
        cfg.width = W;
        cfg.height = alongZ ? H : D;
        cfg.depth = alongZ ? D : H;
        cfg.tau = cfg.tauOdd = flat.tau;  // the 2D solver has one relaxation time
        cfg.inflow = flat.inflow;
        (alongZ ? cfg.periodicZ : cfg.periodicY) = true;
        LBMSimulator3D sim;
        REQUIRE(sim.initialize(cfg));
        sim.setBodyForce(alongZ ? Vector3D{1e-6, 5e-6, 0.0} : Vector3D{1e-6, 0.0, 5e-6});
        for (int d = 0; d < D; ++d)
            for (int h = 0; h < H; ++h)
                for (int x = 0; x < W; ++x)
                    if (two.isWall(x, h) && two.isEditable(x, h)) sim.setWall(x, alongZ ? h : d, alongZ ? d : h, true);
        reference.step(1500);
        sim.step(1500);
        double worst = 0.0, fastest = 0.0;
        for (int d = 0; d < D; ++d)
            for (int h = 0; h < H; ++h)
                for (int x = 0; x < W; ++x) {
                    const Vector2D u = reference.velocity(x, h);
                    const Vector3D v = sim.velocity(x, alongZ ? h : d, alongZ ? d : h);
                    const Vector3D same = alongZ ? Vector3D{u.x, u.y, 0.0} : Vector3D{u.x, 0.0, u.y};
                    worst = std::max(worst, (v - same).magnitude());
                    fastest = std::max(fastest, u.magnitude());
                }
        MESSAGE("largest difference from the 2D solver: ", worst / flat.inflow, " of the inflow speed");
        CHECK(fastest > flat.inflow);
        CHECK(worst < 1e-4 * flat.inflow);
    }
}

TEST_CASE("3D: duct flow matches the exact series, and better with resolution") {
    double previous = 0.0;
    for (const int n : {10, 20, 40}) {
        bool steady = false;
        const double error = ductError(n, 0.05 * 20 / n, steady);
        MESSAGE("duct ", n, "x", n, ": L2 error ", 100 * error, " %, drop ", previous / error);
        CHECK(steady);
        if (n == 20) CHECK(error < 0.01);
        if (previous > 0.0) CHECK(previous / error >= 3.5);
        previous = error;
    }
}

TEST_CASE("3D: a swirling flow decays at the right viscosity and keeps its shape") {
    // The Arnold-Beltrami-Childress flow solves the full equations exactly: its
    // vorticity is parallel to its velocity, so it only fades, as exp(-nu k^2 t).
    const int n = 48, steps = 1000;
    const double A = 0.02, B = 0.015, C = 0.01, k = 2.0 * kPi / n;
    SimulationConfig3D cfg;
    cfg.width = cfg.height = cfg.depth = n;
    cfg.tau = 0.8;
    cfg.periodicY = cfg.periodicZ = true;
    LBMSimulator3D sim;
    REQUIRE(sim.initialize(cfg));
    const auto swirl = [&](int x, int y, int z) {
        return Vector3D{A * std::sin(k * z) + C * std::cos(k * y), B * std::sin(k * x) + A * std::cos(k * z), C * std::sin(k * y) + B * std::cos(k * x)};
    };
    const double mean = A * A + B * B + C * C;  // of the speed squared
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const Vector3D u = swirl(x, y, z);
                sim.setCell(x, y, z, 1.0 + 1.5 * (mean - u.dot(u)), u);
            }
    const double mass = sim.totalMass();
    sim.step(steps);
    double overlap = 0.0, original = 0.0, energy = 0.0;
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const Vector3D u = sim.velocity(x, y, z), start = swirl(x, y, z);
                overlap += u.dot(start);
                original += start.dot(start);
                energy += u.dot(u);
            }
    const double viscosity = -std::log(overlap / original) / (k * k * steps);
    const double misshapen = std::sqrt(std::max(0.0, 1.0 - overlap * overlap / (original * energy)));
    const double massChange = std::abs(sim.totalMass() - mass) / mass;
    MESSAGE("viscosity error ", 100 * (viscosity / cfg.viscosity() - 1.0), " %, change of shape ", 100 * misshapen, " %, relative mass change ", massChange);
    CHECK(std::abs(viscosity / cfg.viscosity() - 1.0) < 0.01);
    CHECK(misshapen < 0.01);
    CHECK(massChange < 1e-6);
}

TEST_CASE("3D: drag on a cubic array of balls matches Sangani and Acrivos") {
    // Sangani and Acrivos (1982), Int. J. Multiphase Flow 8, 343: the start of
    // their series in chi, the ball's diameter over the spacing.
    const auto reference = [](double chi) {
        const double a[] = {1.0, 1.418649, 2.012564, 2.331523, 2.564809, 2.584787, 2.873609, 3.340163, 3.536763, 3.504092, 3.253622,
                            2.689757, 2.037769, 1.809341, 1.877347, 1.534685, 0.9034708, 0.2857896, -0.5512626, -1.278724, 1.013350};
        double sum = 0.0, power = 1.0;
        for (const double coefficient : a) { sum += coefficient * power; power *= chi; }
        return sum;
    };
    CHECK(reference(0.5) == doctest::Approx(2.842).epsilon(0.001));
    for (const auto& [L, r] : {std::pair{32, 5}, {32, 8}, {32, 11}}) {
        double chi = 0.0;
        const double drag = arrayDrag(L, r, chi), expected = reference(chi);
        MESSAGE("chi ", chi, ": drag ", drag, ", expected ", expected, ", difference ", 100 * (drag / expected - 1.0), " %");
        CHECK(std::abs(drag / expected - 1.0) < 0.05);
    }
}

TEST_CASE("3D: fluid at rest stays at rest") {
    SimulationConfig3D cfg;
    cfg.width = 20;
    cfg.height = 14;
    cfg.depth = 12;
    LBMSimulator3D sim;
    REQUIRE(sim.initialize(cfg));
    sim.addObstacle(10, 7, 6, 3);
    sim.step(101);
    double fastest = 0.0;
    for (int z = 0; z < cfg.depth; ++z)
        for (int y = 0; y < cfg.height; ++y)
            for (int x = 0; x < cfg.width; ++x) fastest = std::max(fastest, sim.velocity(x, y, z).magnitude());
    CHECK(fastest == 0.0);
}

TEST_CASE("3D: many steps at once equal many single steps") {
    const auto scene = [] {
        SimulationConfig3D cfg;
        cfg.width = 40;
        cfg.height = 24;
        cfg.depth = 26;
        cfg.tau = 0.6;
        cfg.inflow = 0.08;
        cfg.periodicZ = true;
        LBMSimulator3D sim;
        REQUIRE(sim.initialize(cfg));
        sim.addObstacle(12, 11, 13, 4);
        return sim;
    };
    LBMSimulator3D together = scene(), single = scene();
    for (const int n : {37, 50}) {
        together.step(n);
        for (int i = 0; i < n; ++i) single.step();
        int differences = 0;
        for (int z = 0; z < 26; ++z)
            for (int y = 0; y < 24; ++y)
                for (int x = 0; x < 40; ++x) differences += (together.velocity(x, y, z) - single.velocity(x, y, z)).magnitude() != 0.0;
        CHECK(differences == 0);
        CHECK(together.velocity(25, 12, 13).magnitude() > 1e-3);
    }
}

TEST_CASE("3D: config rejects bad values") {
    std::string error;
    SimulationConfig3D cfg;
    CHECK(cfg.validate(error));
    cfg.tau = 0.5;
    CHECK_FALSE(LBMSimulator3D{}.initialize(cfg));
    cfg.tau = 0.8;
    cfg.depth = 2;
    CHECK_FALSE(cfg.validate(error));
    CHECK_FALSE(error.empty());
    cfg.width = cfg.height = cfg.depth = 700;
    CHECK_FALSE(cfg.validate(error));
}

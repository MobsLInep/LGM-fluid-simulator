#include <doctest/doctest.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include "core/headless.h"
#include "raylib.h"

using namespace lbm::core;
namespace fs = std::filesystem;

namespace {

int countLines(const fs::path& path) {
    std::ifstream in(path);
    int n = 0;
    for (std::string line; std::getline(in, line);) ++n;
    return n;
}

}

TEST_CASE("the default preset fills at least a tenth of the picture") {
    HeadlessOptions o;
    o.steps = 2000;
    o.every = 1000;
    o.out = fs::temp_directory_path() / "lbm_headless_test";
    fs::remove_all(o.out);
    REQUIRE(runHeadless(o) == 0);

    CHECK(countLines(o.out / "history.csv") == 4);
    CHECK_FALSE(fs::exists(o.out / "frame_0003.png"));
    Image image = LoadImage((o.out / "frame_0002.png").string().c_str());
    REQUIRE(image.data != nullptr);
    CHECK(countLines(o.out / "field.csv") == image.width * image.height + 1);

    // Read the picture back from the file. Walls don't count.
    Color* pixels = LoadImageColors(image);
    int lit = 0;
    for (int i = 0; i < image.width * image.height; ++i) {
        const Color c = pixels[i];
        const bool wall = c.r == kWallColour.r && c.g == kWallColour.g && c.b == kWallColour.b;
        lit += !wall && (c.r || c.g || c.b);
    }
    const double share = static_cast<double>(lit) / (image.width * image.height);
    MESSAGE("lit pixels: ", 100 * share, " %");
    CHECK(share >= 0.1);
    UnloadImageColors(pixels);
    UnloadImage(image);
    fs::remove_all(o.out);
}

TEST_CASE("3D: headless mode writes pictures and a field that viewers can read") {
    HeadlessOptions o;
    o.steps = 300;
    o.every = 200;
    o.field = Field::Vorticity;
    o.out = fs::temp_directory_path() / "lbm_headless_test_3d";
    fs::remove_all(o.out);
    REQUIRE(runHeadless3D(o) == 0);
    CHECK(countLines(o.out / "history.csv") == 4);
    Image image = LoadImage((o.out / "frame_0002.png").string().c_str());
    REQUIRE(image.data != nullptr);
    CHECK(image.width == 1200);
    UnloadImage(image);

    std::ifstream field(o.out / "field.vtk", std::ios::binary);
    const std::string data((std::istreambuf_iterator<char>(field)), std::istreambuf_iterator<char>());
    CHECK(data.starts_with("# vtk DataFile Version 3.0\n"));
    CHECK(data.find("DIMENSIONS 128 49 49\n") != std::string::npos);
    // The first velocity belongs to a side wall, which moves at the inflow
    // speed: 0.1 as a big-endian float is 3D CC CC CD.
    const std::string label = "VECTORS velocity float\n";
    const auto start = data.find(label);
    REQUIRE(start != std::string::npos);
    CHECK(data.substr(start + label.size(), 4) == "\x3D\xCC\xCC\xCD");
    CHECK(data.size() == start + label.size() + 12u * 128 * 49 * 49 + 1);
    field.close();
    fs::remove_all(o.out);
}

TEST_CASE("headless mode reports bad options") {
    HeadlessOptions o;
    o.every = 0;
    CHECK(runHeadless(o) != 0);
    CHECK(runHeadless3D(o) != 0);
}

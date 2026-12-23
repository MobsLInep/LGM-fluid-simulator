#include <doctest/doctest.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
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

TEST_CASE("headless mode reports bad options") {
    HeadlessOptions o;
    o.every = 0;
    CHECK(runHeadless(o) != 0);
}

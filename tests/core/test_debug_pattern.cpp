#include "core/DebugPattern.h"
#include "core/Image.h"
#include "core/Png.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

using morphogen::Colormap;
using morphogen::Grid2D;
using morphogen::ImageRgb8;
using morphogen::kDebugPatternNx;
using morphogen::kDebugPatternNy;
using morphogen::mapColor;
using morphogen::Rgb8;
using morphogen::ValueRange;

namespace {

bool inF(int i, int j)
{
    const bool stem = i >= 6 && i < 9 && j >= 4 && j < 20;
    const bool topBar = i >= 6 && i < 20 && j >= 17 && j < 20;
    const bool middleBar = i >= 6 && i < 16 && j >= 11 && j < 14;
    return stem || topBar || middleBar;
}

ImageRgb8 patternImage(int scale)
{
    return morphogen::upscaleNearest(
        morphogen::colorize(morphogen::makeDebugPattern(), ValueRange{0.0, 1.0}, Colormap::Viridis),
        scale);
}

}

TEST_SUITE("gate_p1")
{
    TEST_CASE("the debug pattern is 32 x 24 with an F of 1.0 over a 0 to 0.6 gradient")
    {
        const Grid2D<float> g = morphogen::makeDebugPattern();
        REQUIRE(g.nx() == kDebugPatternNx);
        REQUIRE(g.ny() == kDebugPatternNy);
        REQUIRE(kDebugPatternNx == 32);
        REQUIRE(kDebugPatternNy == 24);
        int fCells = 0;
        for (int j = 0; j < g.ny(); ++j) {
            for (int i = 0; i < g.nx(); ++i) {
                if (inF(i, j)) {
                    CHECK(g.at(i, j) == 1.0f);
                    ++fCells;
                } else {
                    CHECK(g.at(i, j) == doctest::Approx(0.6 * i / 31.0).epsilon(1e-6));
                }
            }
        }
        CHECK(fCells == 102);
        CHECK(g.at(0, 0) == 0.0f);
        CHECK(g.at(31, 0) == doctest::Approx(0.6).epsilon(1e-6));
    }

    TEST_CASE("the colorized F is upright and not mirrored")
    {
        const ImageRgb8 image = patternImage(1);
        REQUIRE(image.width == kDebugPatternNx);
        REQUIRE(image.height == kDebugPatternNy);
        const Rgb8 f = mapColor(Colormap::Viridis, 1.0);
        const int stemTopRow = kDebugPatternNy - 1 - 19;
        CHECK(stemTopRow < image.height / 2);
        CHECK(image.pixel(6, stemTopRow) == f);
        CHECK(image.pixel(19, stemTopRow) == f);
        CHECK(image.pixel(20, stemTopRow) != f);
        CHECK(image.pixel(5, stemTopRow) != f);
        CHECK(image.pixel(25, stemTopRow) != f);
        CHECK(image.pixel(6, kDebugPatternNy - 1 - 4) == f);
        CHECK(image.pixel(6, kDebugPatternNy - 1 - 3) != f);
        CHECK(image.pixel(15, kDebugPatternNy - 1 - 12) == f);
        CHECK(image.pixel(16, kDebugPatternNy - 1 - 12) != f);
        CHECK(image.pixel(15, kDebugPatternNy - 1 - 6) != f);
        CHECK(image.pixel(0, image.height - 1) == mapColor(Colormap::Viridis, 0.0));
        CHECK(image.pixel(0, 0) == mapColor(Colormap::Viridis, 0.0));
    }

    TEST_CASE("the debug pattern PNG matches the golden file byte for byte")
    {
        const std::filesystem::path golden =
            std::filesystem::path(MORPHOGEN_TEST_DATA_DIR) / "debug_pattern.png";
        REQUIRE_MESSAGE(std::filesystem::exists(golden),
                        "golden file missing: "
                            << golden.string()
                            << "; regenerate it with morphogen-cli "
                               "debug-pattern --out tests/data/debug_pattern.png "
                               "and check the F by eye before committing");
        std::ifstream in(golden, std::ios::binary);
        const std::vector<std::uint8_t> onDisk((std::istreambuf_iterator<char>(in)),
                                               std::istreambuf_iterator<char>());
        const ImageRgb8 image = patternImage(16);
        CHECK(image.width == 512);
        CHECK(image.height == 384);
        const std::vector<std::uint8_t> encoded = morphogen::encodePng(image);
        CHECK(encoded.size() == onDisk.size());
        std::size_t firstDifference = 0;
        while (firstDifference < encoded.size() && firstDifference < onDisk.size() &&
               encoded[firstDifference] == onDisk[firstDifference]) {
            ++firstDifference;
        }
        CHECK_MESSAGE(encoded == onDisk, "first differing byte at offset " << firstDifference);
    }
}

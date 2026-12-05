#include "core/Image.h"
#include "core/Png.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <vector>

using morphogen::Colormap;
using morphogen::Grid2D;
using morphogen::ImageRgb8;
using morphogen::mapColor;
using morphogen::Rgb8;
using morphogen::ValueRange;

namespace {

Grid2D<float> hotBottomMiddle()
{
    Grid2D<float> g(3, 2, 0.0f);
    g.at(1, 0) = 1.0f;
    return g;
}

}

TEST_SUITE("gate_p1")
{
    TEST_CASE("colorize flips rows: grid row j = 0 is the bottom image row")
    {
        const ImageRgb8 image =
            morphogen::colorize(hotBottomMiddle(), ValueRange{0.0, 1.0}, Colormap::Viridis);
        REQUIRE(image.width == 3);
        REQUIRE(image.height == 2);
        REQUIRE(image.pixels.size() == 18);
        const Rgb8 hot = mapColor(Colormap::Viridis, 1.0);
        const Rgb8 cold = mapColor(Colormap::Viridis, 0.0);
        for (int row = 0; row < 2; ++row) {
            for (int x = 0; x < 3; ++x) {
                const bool isHot = x == 1 && row == 1;
                CHECK(image.pixel(x, row) == (isHot ? hot : cold));
            }
        }
    }

    TEST_CASE("upscaleNearest keeps the orientation and makes factor x factor blocks")
    {
        const ImageRgb8 small =
            morphogen::colorize(hotBottomMiddle(), ValueRange{0.0, 1.0}, Colormap::Viridis);
        const ImageRgb8 big = morphogen::upscaleNearest(small, 4);
        REQUIRE(big.width == 12);
        REQUIRE(big.height == 8);
        REQUIRE(big.pixels.size() == 12 * 8 * 3);
        for (int row = 0; row < big.height; ++row) {
            for (int x = 0; x < big.width; ++x) {
                CHECK(big.pixel(x, row) == small.pixel(x / 4, row / 4));
            }
        }
        CHECK(morphogen::upscaleNearest(small, 1).pixels == small.pixels);
        CHECK_THROWS_AS(morphogen::upscaleNearest(small, 0), std::invalid_argument);
    }

    TEST_CASE("colorize maps the range ends to the colormap ends and NaN to magenta")
    {
        Grid2D<double> g(3, 1, 0.0);
        g.at(0, 0) = -2.0;
        g.at(1, 0) = 6.0;
        g.at(2, 0) = std::numeric_limits<double>::quiet_NaN();
        const ImageRgb8 image = morphogen::colorize(g, ValueRange{-2.0, 6.0}, Colormap::CoolWarm);
        CHECK(image.pixel(0, 0) == mapColor(Colormap::CoolWarm, 0.0));
        CHECK(image.pixel(1, 0) == mapColor(Colormap::CoolWarm, 1.0));
        CHECK(image.pixel(2, 0) == morphogen::kNanColor);
    }

    TEST_CASE("ValueRange::of spans the grid and colorize rejects an empty range")
    {
        Grid2D<int> g(2, 2, 3);
        g.at(1, 1) = 9;
        const ValueRange r = ValueRange::of(g);
        CHECK(r.lo == 3.0);
        CHECK(r.hi == 9.0);
        CHECK_THROWS_AS(morphogen::colorize(g, ValueRange{1.0, 1.0}, Colormap::Viridis),
                        std::invalid_argument);
        CHECK_THROWS_AS(morphogen::colorize(g, ValueRange{2.0, 1.0}, Colormap::Viridis),
                        std::invalid_argument);
    }

    TEST_CASE("encodePng writes a deterministic PNG with the right size in its header")
    {
        const ImageRgb8 image =
            morphogen::colorize(hotBottomMiddle(), ValueRange{0.0, 1.0}, Colormap::Viridis);
        const std::vector<std::uint8_t> a = morphogen::encodePng(image);
        const std::vector<std::uint8_t> b = morphogen::encodePng(image);
        CHECK(a == b);
        REQUIRE(a.size() > 33);
        const std::uint8_t signature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
        for (int n = 0; n < 8; ++n) {
            CHECK(a[n] == signature[n]);
        }
        CHECK(a[12] == 'I');
        CHECK(a[13] == 'H');
        CHECK(a[14] == 'D');
        CHECK(a[15] == 'R');
        CHECK(a[19] == 3);
        CHECK(a[23] == 2);
        CHECK(a[24] == 8);
        CHECK(a[25] == 2);
    }

    TEST_CASE("encodePng rejects an image whose pixel buffer does not match its size")
    {
        ImageRgb8 bad;
        bad.width = 2;
        bad.height = 2;
        bad.pixels.assign(5, 0);
        CHECK_THROWS_AS(morphogen::encodePng(bad), std::invalid_argument);
        CHECK_THROWS_AS(morphogen::encodePng(ImageRgb8{}), std::invalid_argument);
    }

    TEST_CASE("writePng writes exactly the encoded bytes to disk")
    {
        const std::filesystem::path path =
            std::filesystem::temp_directory_path() / "morphogen_test_writepng.png";
        const Grid2D<float> g = hotBottomMiddle();
        REQUIRE(morphogen::writePng(g, path, ValueRange{0.0, 1.0}, Colormap::Viridis, 2));
        std::ifstream in(path, std::ios::binary);
        const std::vector<std::uint8_t> onDisk((std::istreambuf_iterator<char>(in)),
                                               std::istreambuf_iterator<char>());
        in.close();
        std::filesystem::remove(path);
        const std::vector<std::uint8_t> expected = morphogen::encodePng(morphogen::upscaleNearest(
            morphogen::colorize(g, ValueRange{0.0, 1.0}, Colormap::Viridis), 2));
        CHECK(onDisk == expected);
    }

    TEST_CASE("writeFile reports failure for a path in a missing directory")
    {
        const std::filesystem::path path =
            std::filesystem::temp_directory_path() / "morphogen_no_such_dir_p12" / "x.png";
        CHECK_FALSE(morphogen::writeFile(path, std::vector<std::uint8_t>{1, 2, 3}));
    }
}

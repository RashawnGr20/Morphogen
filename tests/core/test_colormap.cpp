#include "core/Colormap.h"

#include <doctest/doctest.h>

#include <cmath>
#include <limits>

using morphogen::Colormap;
using morphogen::mapColor;
using morphogen::Rgb8;

namespace {

double linearize(std::uint8_t c)
{
    const double v = static_cast<double>(c) / 255.0;
    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}

double luminance(Rgb8 c)
{
    return 0.2126 * linearize(c.r) + 0.7152 * linearize(c.g) + 0.0722 * linearize(c.b);
}

double entryLuminance(Colormap map, int n)
{
    return luminance(morphogen::colormapTable(map)[n]);
}

double entryT(int n)
{
    return static_cast<double>(n) / 255.0;
}

}

TEST_SUITE("gate_p1")
{
    TEST_CASE("viridis entries match matplotlib v3.9.2 _viridis_data rounded to bytes")
    {
        CHECK(mapColor(Colormap::Viridis, 0.0) == Rgb8{68, 1, 84});
        CHECK(mapColor(Colormap::Viridis, entryT(64)) == Rgb8{59, 82, 139});
        CHECK(mapColor(Colormap::Viridis, entryT(128)) == Rgb8{33, 145, 140});
        CHECK(mapColor(Colormap::Viridis, entryT(192)) == Rgb8{94, 201, 98});
        CHECK(mapColor(Colormap::Viridis, 1.0) == Rgb8{253, 231, 37});
    }

    TEST_CASE("cool-warm entries match Moreland's smooth-cool-warm-table-byte-0256.csv")
    {
        CHECK(mapColor(Colormap::CoolWarm, 0.0) == Rgb8{59, 76, 192});
        CHECK(mapColor(Colormap::CoolWarm, entryT(64)) == Rgb8{141, 176, 254});
        CHECK(mapColor(Colormap::CoolWarm, entryT(128)) == Rgb8{221, 220, 220});
        CHECK(mapColor(Colormap::CoolWarm, entryT(192)) == Rgb8{244, 153, 122});
        CHECK(mapColor(Colormap::CoolWarm, 1.0) == Rgb8{180, 4, 38});
    }

    TEST_CASE("mapColor at every table position returns that entry exactly")
    {
        for (Colormap map : {Colormap::Viridis, Colormap::CoolWarm}) {
            for (int n = 0; n < morphogen::kColormapSize; ++n) {
                CHECK(mapColor(map, entryT(n)) == morphogen::colormapTable(map)[n]);
            }
        }
    }

    TEST_CASE("viridis luminance increases across the table")
    {
        for (int n = 0; n + 4 < morphogen::kColormapSize; n += 4) {
            CHECK(entryLuminance(Colormap::Viridis, n + 4) > entryLuminance(Colormap::Viridis, n));
        }
        CHECK(entryLuminance(Colormap::Viridis, 255) > entryLuminance(Colormap::Viridis, 252));
    }

    TEST_CASE("cool-warm is diverging: blue to neutral to red, lightest in the middle")
    {
        const Rgb8 cold = mapColor(Colormap::CoolWarm, 0.0);
        const Rgb8 warm = mapColor(Colormap::CoolWarm, 1.0);
        const Rgb8 mid = mapColor(Colormap::CoolWarm, 0.5);
        CHECK(cold.b > cold.r);
        CHECK(warm.r > warm.b);
        CHECK(std::abs(int(mid.r) - int(mid.g)) <= 3);
        CHECK(std::abs(int(mid.g) - int(mid.b)) <= 3);

        for (int n = 0; n + 4 < 128; n += 4) {
            CHECK(entryLuminance(Colormap::CoolWarm, n + 4) >
                  entryLuminance(Colormap::CoolWarm, n));
        }
        CHECK(entryLuminance(Colormap::CoolWarm, 127) > entryLuminance(Colormap::CoolWarm, 124));
        for (int n = 128; n + 4 < morphogen::kColormapSize; n += 4) {
            CHECK(entryLuminance(Colormap::CoolWarm, n + 4) <
                  entryLuminance(Colormap::CoolWarm, n));
        }
        CHECK(entryLuminance(Colormap::CoolWarm, 255) < entryLuminance(Colormap::CoolWarm, 252));
    }

    TEST_CASE("halfway between two entries interpolates and rounds half away from zero")
    {
        CHECK(mapColor(Colormap::CoolWarm, 0.5) == Rgb8{221, 221, 221});
        CHECK(mapColor(Colormap::Viridis, 0.5 / 255.0) == Rgb8{68, 2, 85});
    }

    TEST_CASE("out-of-range t clamps and NaN is magenta")
    {
        for (Colormap map : {Colormap::Viridis, Colormap::CoolWarm}) {
            CHECK(mapColor(map, -1.0) == mapColor(map, 0.0));
            CHECK(mapColor(map, 2.0) == mapColor(map, 1.0));
            CHECK(mapColor(map, -std::numeric_limits<double>::infinity()) == mapColor(map, 0.0));
            CHECK(mapColor(map, std::numeric_limits<double>::infinity()) == mapColor(map, 1.0));
            CHECK(mapColor(map, std::numeric_limits<double>::quiet_NaN()) == Rgb8{255, 0, 255});
        }
    }
}

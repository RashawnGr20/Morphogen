#pragma once
#include <cstdint>

namespace morphogen {

struct Rgb8
{
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
};

constexpr bool operator==(Rgb8 a, Rgb8 c)
{
    return a.r == c.r && a.g == c.g && a.b == c.b;
}

constexpr bool operator!=(Rgb8 a, Rgb8 c)
{
    return !(a == c);
}

enum class Colormap
{
    Viridis,
    CoolWarm
};

constexpr Rgb8 kNanColor{255, 0, 255};

Rgb8 mapColor(Colormap map, double t);

const Rgb8* colormapTable(Colormap map);

constexpr int kColormapSize = 256;

}

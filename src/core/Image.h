#pragma once
#include "core/Colormap.h"
#include "core/Grid.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace morphogen {

struct ImageRgb8
{
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels;

    Rgb8 pixel(int x, int row) const
    {
        const std::size_t n = 3 * (static_cast<std::size_t>(x) +
                                   static_cast<std::size_t>(width) * static_cast<std::size_t>(row));
        return Rgb8{pixels[n], pixels[n + 1], pixels[n + 2]};
    }
};

struct ValueRange
{
    double lo = 0.0;
    double hi = 1.0;

    template <class T> static ValueRange of(const Grid2D<T>& grid)
    {
        return ValueRange{static_cast<double>(grid.minValue()),
                          static_cast<double>(grid.maxValue())};
    }
};

template <class T> ImageRgb8 colorize(const Grid2D<T>& grid, ValueRange range, Colormap map)
{
    if (!(range.hi > range.lo)) {
        throw std::invalid_argument("colorize needs hi > lo, got [" + std::to_string(range.lo) +
                                    ", " + std::to_string(range.hi) + "]");
    }
    ImageRgb8 image;
    image.width = grid.nx();
    image.height = grid.ny();
    image.pixels.resize(3 * grid.size());
    const double span = range.hi - range.lo;
    std::size_t out = 0;
    for (int row = 0; row < image.height; ++row) {
        const int j = image.height - 1 - row;
        for (int i = 0; i < image.width; ++i) {
            const double v = static_cast<double>(grid.data()[grid.index(i, j)]);
            const Rgb8 c = mapColor(map, (v - range.lo) / span);
            image.pixels[out++] = c.r;
            image.pixels[out++] = c.g;
            image.pixels[out++] = c.b;
        }
    }
    return image;
}

inline ImageRgb8 upscaleNearest(const ImageRgb8& image, int factor)
{
    if (factor < 1) {
        throw std::invalid_argument("upscaleNearest factor must be at least 1, got " +
                                    std::to_string(factor));
    }
    ImageRgb8 result;
    result.width = image.width * factor;
    result.height = image.height * factor;
    result.pixels.resize(3 * static_cast<std::size_t>(result.width) *
                         static_cast<std::size_t>(result.height));
    std::size_t out = 0;
    for (int row = 0; row < result.height; ++row) {
        for (int x = 0; x < result.width; ++x) {
            const Rgb8 c = image.pixel(x / factor, row / factor);
            result.pixels[out++] = c.r;
            result.pixels[out++] = c.g;
            result.pixels[out++] = c.b;
        }
    }
    return result;
}

}

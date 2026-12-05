#pragma once
#include "core/Colormap.h"
#include "core/Grid.h"
#include "core/Image.h"

#include <cstdint>
#include <filesystem>
#include <vector>

namespace morphogen {

std::vector<std::uint8_t> encodePng(const ImageRgb8& image);

bool writeFile(const std::filesystem::path& path, const std::vector<std::uint8_t>& bytes);

template <class T>
bool writePng(const Grid2D<T>& grid, const std::filesystem::path& path, ValueRange range,
              Colormap map, int upscale = 1)
{
    return writeFile(path, encodePng(upscaleNearest(colorize(grid, range, map), upscale)));
}

}

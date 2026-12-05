#pragma once
#include "core/Grid.h"

#include <cstdint>
#include <optional>

namespace morphogen {

constexpr int kDefaultFeatureLimit = 8;

std::optional<int> minFeatureCells(const Grid2D<std::uint8_t>& mask, std::uint8_t material,
                                   int limit = kDefaultFeatureLimit);
std::optional<int> minFeatureCells(const Grid3D<std::uint8_t>& mask, std::uint8_t material,
                                   int limit = kDefaultFeatureLimit);

}

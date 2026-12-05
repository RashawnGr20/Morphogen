#pragma once
#include "core/Grid.h"
#include "core/GridGeometry.h"
#include "core/Scene.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace morphogen {

using MaterialCounts = std::array<std::size_t, 256>;

Grid2D<std::uint8_t> voxelize(const Scene& scene, const GridGeometry2D& geometry);
Grid3D<std::uint8_t> voxelize(const Scene& scene, const GridGeometry3D& geometry);
Grid2D<float> sampleDistance(const Scene& scene, const GridGeometry2D& geometry);
Grid3D<float> sampleDistance(const Scene& scene, const GridGeometry3D& geometry);
MaterialCounts countMaterials(const Grid2D<std::uint8_t>& mask);
MaterialCounts countMaterials(const Grid3D<std::uint8_t>& mask);

}

#include "core/Voxelize.h"

namespace morphogen {

namespace {

template <class T, class Sampler> Grid2D<T> sampleCells(const GridGeometry2D& g, Sampler sampler)
{
    validate(g);
    Grid2D<T> grid(g.nx, g.ny);
    T* out = grid.data();
    for (int j = 0; j < g.ny; ++j) {
        for (int i = 0; i < g.nx; ++i) {
            *out++ = sampler(g.cellCenter(i, j));
        }
    }
    return grid;
}

template <class T, class Sampler> Grid3D<T> sampleCells(const GridGeometry3D& g, Sampler sampler)
{
    validate(g);
    Grid3D<T> grid(g.nx, g.ny, g.nz);
    T* out = grid.data();
    for (int k = 0; k < g.nz; ++k) {
        for (int j = 0; j < g.ny; ++j) {
            for (int i = 0; i < g.nx; ++i) {
                *out++ = sampler(g.cellCenter(i, j, k));
            }
        }
    }
    return grid;
}

MaterialCounts countBytes(const std::uint8_t* cells, std::size_t count)
{
    MaterialCounts counts{};
    for (std::size_t n = 0; n < count; ++n) {
        ++counts[cells[n]];
    }
    return counts;
}

}

Grid2D<std::uint8_t> voxelize(const Scene& scene, const GridGeometry2D& geometry)
{
    return sampleCells<std::uint8_t>(geometry, [&scene](Vec3 p) { return scene.material(p); });
}

Grid3D<std::uint8_t> voxelize(const Scene& scene, const GridGeometry3D& geometry)
{
    return sampleCells<std::uint8_t>(geometry, [&scene](Vec3 p) { return scene.material(p); });
}

Grid2D<float> sampleDistance(const Scene& scene, const GridGeometry2D& geometry)
{
    return sampleCells<float>(geometry, [&scene](Vec3 p) { return scene.distance(p); });
}

Grid3D<float> sampleDistance(const Scene& scene, const GridGeometry3D& geometry)
{
    return sampleCells<float>(geometry, [&scene](Vec3 p) { return scene.distance(p); });
}

MaterialCounts countMaterials(const Grid2D<std::uint8_t>& mask)
{
    return countBytes(mask.data(), mask.size());
}

MaterialCounts countMaterials(const Grid3D<std::uint8_t>& mask)
{
    return countBytes(mask.data(), mask.size());
}

}

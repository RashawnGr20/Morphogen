#include "core/Voxelize.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>

using morphogen::countMaterials;
using morphogen::Grid2D;
using morphogen::Grid3D;
using morphogen::GridGeometry2D;
using morphogen::GridGeometry3D;
using morphogen::makeBox;
using morphogen::makeCircle;
using morphogen::makeRect;
using morphogen::MaterialCounts;
using morphogen::Op;
using morphogen::Scene;
using morphogen::Vec3;

namespace {

GridGeometry2D geometry2D(int nx, int ny, float dx, float x0, float y0)
{
    GridGeometry2D g;
    g.nx = nx;
    g.ny = ny;
    g.dx = dx;
    g.x0 = x0;
    g.y0 = y0;
    return g;
}

GridGeometry3D geometry3D(int nx, int ny, int nz, float dx, Vec3 origin)
{
    GridGeometry3D g;
    g.nx = nx;
    g.ny = ny;
    g.nz = nz;
    g.dx = dx;
    g.origin = origin;
    return g;
}

std::size_t total(const MaterialCounts& counts)
{
    std::size_t sum = 0;
    for (const std::size_t c : counts) {
        sum += c;
    }
    return sum;
}

Scene plan2D()
{
    Scene s;
    s.add(makeRect(-0.25f, 0.0f, 1.5f, 1.25f), Op::Union, 1);
    s.add(makeCircle(0.6f, 0.7f, 0.3f), Op::Subtract);
    s.add(makeRect(1.75f, 0.125f, 1.8125f, 1.4f), Op::Union, 2);
    s.add(makeCircle(0.2f, 0.3f, 0.15f), Op::Union, 3);
    return s;
}

}

TEST_SUITE("gate_p2")
{
    TEST_CASE("cell centers sit half a cell inside the lower corner of each cell")
    {
        const GridGeometry2D g = geometry2D(4, 3, 0.25f, -1.0f, 2.0f);
        const Vec3 first = g.cellCenter(0, 0);
        CHECK(first.x == -0.875f);
        CHECK(first.y == 2.125f);
        CHECK(first.z == 0.0f);
        const Vec3 last = g.cellCenter(3, 2);
        CHECK(last.x == -0.125f);
        CHECK(last.y == 2.625f);

        const GridGeometry3D h = geometry3D(2, 3, 4, 0.5f, Vec3(1.0f, -2.0f, 0.25f));
        const Vec3 a = h.cellCenter(0, 0, 0);
        CHECK(a.x == 1.25f);
        CHECK(a.y == -1.75f);
        CHECK(a.z == 0.5f);
        const Vec3 b = h.cellCenter(1, 2, 3);
        CHECK(b.x == 1.75f);
        CHECK(b.y == -0.75f);
        CHECK(b.z == 2.0f);
    }

    TEST_CASE("validate rejects empty grids, bad spacing and non-finite origins")
    {
        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float inf = std::numeric_limits<float>::infinity();
        CHECK_NOTHROW(morphogen::validate(geometry2D(1, 1, 0.1f, 0, 0)));
        CHECK_THROWS_AS(morphogen::validate(geometry2D(0, 1, 1, 0, 0)), std::invalid_argument);
        CHECK_THROWS_AS(morphogen::validate(geometry2D(1, -2, 1, 0, 0)), std::invalid_argument);
        CHECK_THROWS_AS(morphogen::validate(geometry2D(1, 1, 0, 0, 0)), std::invalid_argument);
        CHECK_THROWS_AS(morphogen::validate(geometry2D(1, 1, -1, 0, 0)), std::invalid_argument);
        CHECK_THROWS_AS(morphogen::validate(geometry2D(1, 1, nan, 0, 0)), std::invalid_argument);
        CHECK_THROWS_AS(morphogen::validate(geometry2D(1, 1, inf, 0, 0)), std::invalid_argument);
        CHECK_THROWS_AS(morphogen::validate(geometry2D(1, 1, 1, nan, 0)), std::invalid_argument);

        CHECK_NOTHROW(morphogen::validate(geometry3D(1, 1, 1, 0.1f, Vec3())));
        CHECK_THROWS_AS(morphogen::validate(geometry3D(1, 1, 0, 1, Vec3())), std::invalid_argument);
        CHECK_THROWS_AS(morphogen::validate(geometry3D(1, 1, 1, 0, Vec3())), std::invalid_argument);
        CHECK_THROWS_AS(morphogen::validate(geometry3D(1, 1, 1, 1, Vec3(0, 0, inf))),
                        std::invalid_argument);

        Scene s;
        s.add(makeRect(0, 0, 1, 1), Op::Union, 1);
        CHECK_THROWS_AS(morphogen::voxelize(s, geometry2D(2, 2, 0, 0, 0)), std::invalid_argument);
        CHECK_THROWS_AS(morphogen::sampleDistance(s, geometry3D(2, 2, 2, -1, Vec3())),
                        std::invalid_argument);
    }

    TEST_CASE("a 2D voxelization puts each material in the expected cells, y up")
    {
        Scene s;
        s.add(makeRect(2, 1, 5, 3), Op::Union, 1);
        s.add(makeRect(6, 0, 7, 1), Op::Union, 2);
        const Grid2D<std::uint8_t> mask = morphogen::voxelize(s, geometry2D(8, 4, 1.0f, 0, 0));
        REQUIRE(mask.nx() == 8);
        REQUIRE(mask.ny() == 4);
        for (int j = 0; j < 4; ++j) {
            for (int i = 0; i < 8; ++i) {
                std::uint8_t expected = 0;
                if (i >= 2 && i < 5 && j >= 1 && j < 3) {
                    expected = 1;
                }
                if (i == 6 && j == 0) {
                    expected = 2;
                }
                CAPTURE(i);
                CAPTURE(j);
                CHECK(mask.at(i, j) == expected);
            }
        }
        const MaterialCounts counts = countMaterials(mask);
        CHECK(counts[0] == 25);
        CHECK(counts[1] == 6);
        CHECK(counts[2] == 1);
        CHECK(total(counts) == mask.size());
    }

    TEST_CASE("a 3D voxelization puts a box in the expected cells")
    {
        Scene s;
        s.add(makeBox(Vec3(1, 1, 1), Vec3(3, 2, 4)), Op::Union, 7);
        const Grid3D<std::uint8_t> mask =
            morphogen::voxelize(s, geometry3D(4, 3, 5, 1.0f, Vec3(0, 0, 0)));
        int mismatches = 0;
        for (int k = 0; k < 5; ++k) {
            for (int j = 0; j < 3; ++j) {
                for (int i = 0; i < 4; ++i) {
                    const bool inside = i >= 1 && i < 3 && j == 1 && k >= 1 && k < 4;
                    if (mask.at(i, j, k) != (inside ? 7 : 0)) {
                        ++mismatches;
                    }
                }
            }
        }
        CHECK(mismatches == 0);
        const MaterialCounts counts = countMaterials(mask);
        CHECK(counts[7] == 6);
        CHECK(counts[0] == 54);
        CHECK(total(counts) == mask.size());
    }

    TEST_CASE(
        "sampleDistance stores the scene distance at every cell center and agrees with voxelize")
    {
        const Scene s = plan2D();
        const GridGeometry2D g = geometry2D(40, 30, 1.0f / 16.0f, -0.5f, -0.25f);
        const Grid2D<float> dist = morphogen::sampleDistance(s, g);
        const Grid2D<std::uint8_t> mask = morphogen::voxelize(s, g);
        int valueMismatches = 0;
        int signMismatches = 0;
        for (int j = 0; j < g.ny; ++j) {
            for (int i = 0; i < g.nx; ++i) {
                if (dist.at(i, j) != s.distance(g.cellCenter(i, j))) {
                    ++valueMismatches;
                }
                if ((mask.at(i, j) != 0) != (dist.at(i, j) < 0.0f)) {
                    ++signMismatches;
                }
            }
        }
        CHECK(valueMismatches == 0);
        CHECK(signMismatches == 0);
        const MaterialCounts counts = countMaterials(mask);
        CHECK(counts[0] > 0);
        CHECK(counts[1] > 0);
        CHECK(counts[2] > 0);
        CHECK(counts[3] > 0);
    }

    TEST_CASE("a 2D scene voxelized in 2D equals its 3D voxelization one cell thick at z = 0")
    {
        const Scene s = plan2D();
        const float dx = 1.0f / 16.0f;
        const GridGeometry2D g2 = geometry2D(40, 30, dx, -0.5f, -0.25f);
        const GridGeometry3D g3 = geometry3D(40, 30, 1, dx, Vec3(-0.5f, -0.25f, -0.5f * dx));
        CHECK(g3.cellCenter(0, 0, 0).z == 0.0f);
        const Grid2D<std::uint8_t> flat = morphogen::voxelize(s, g2);
        const Grid3D<std::uint8_t> slab = morphogen::voxelize(s, g3);
        const Grid2D<std::uint8_t> slice = morphogen::sliceZ(slab, 0);
        const Grid2D<float> flatDist = morphogen::sampleDistance(s, g2);
        const Grid2D<float> sliceDist = morphogen::sliceZ(morphogen::sampleDistance(s, g3), 0);
        int mismatches = 0;
        for (int j = 0; j < g2.ny; ++j) {
            for (int i = 0; i < g2.nx; ++i) {
                if (flat.at(i, j) != slice.at(i, j) || flatDist.at(i, j) != sliceDist.at(i, j)) {
                    ++mismatches;
                }
            }
        }
        CHECK(mismatches == 0);
        CHECK(countMaterials(flat) == countMaterials(slab));
    }

    TEST_CASE("sliceZ copies one z layer and rejects a layer outside the grid")
    {
        Grid3D<int> g(3, 4, 5);
        for (int k = 0; k < 5; ++k) {
            for (int j = 0; j < 4; ++j) {
                for (int i = 0; i < 3; ++i) {
                    g.at(i, j, k) = i + 10 * j + 100 * k;
                }
            }
        }
        const Grid2D<int> slice = morphogen::sliceZ(g, 2);
        REQUIRE(slice.nx() == 3);
        REQUIRE(slice.ny() == 4);
        for (int j = 0; j < 4; ++j) {
            for (int i = 0; i < 3; ++i) {
                CHECK(slice.at(i, j) == i + 10 * j + 200);
            }
        }
        CHECK(morphogen::sliceZ(g, 0).at(2, 3) == 32);
        CHECK(morphogen::sliceZ(g, 4).at(0, 0) == 400);
        CHECK_THROWS_AS(morphogen::sliceZ(g, -1), std::out_of_range);
        CHECK_THROWS_AS(morphogen::sliceZ(g, 5), std::out_of_range);
    }
}

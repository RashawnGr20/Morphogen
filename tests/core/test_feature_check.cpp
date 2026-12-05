#include "core/FeatureCheck.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <optional>
#include <stdexcept>

using morphogen::Grid2D;
using morphogen::Grid3D;
using morphogen::minFeatureCells;

namespace {

void fill2D(Grid2D<std::uint8_t>& g, int i0, int i1, int j0, int j1, std::uint8_t value)
{
    for (int j = j0; j < j1; ++j) {
        for (int i = i0; i < i1; ++i) {
            g.at(i, j) = value;
        }
    }
}

void fill3D(Grid3D<std::uint8_t>& g, int i0, int i1, int j0, int j1, int k0, int k1,
            std::uint8_t value)
{
    for (int k = k0; k < k1; ++k) {
        for (int j = j0; j < j1; ++j) {
            for (int i = i0; i < i1; ++i) {
                g.at(i, j, k) = value;
            }
        }
    }
}

}

TEST_SUITE("gate_p2")
{
    TEST_CASE("a fin one cell wide is 1, two cells wide is 2, a 3 x 3 block is 3")
    {
        Grid2D<std::uint8_t> one(12, 12, 0);
        fill2D(one, 5, 6, 2, 10, 1);
        CHECK(minFeatureCells(one, 1) == std::optional<int>(1));

        Grid2D<std::uint8_t> two(12, 12, 0);
        fill2D(two, 5, 7, 2, 10, 1);
        CHECK(minFeatureCells(two, 1) == std::optional<int>(2));

        Grid2D<std::uint8_t> block(12, 12, 0);
        fill2D(block, 4, 7, 4, 7, 1);
        CHECK(minFeatureCells(block, 1) == std::optional<int>(3));
    }

    TEST_CASE("a large block reports the limit, and the limit can be changed")
    {
        Grid2D<std::uint8_t> g(24, 24, 0);
        fill2D(g, 2, 22, 2, 22, 1);
        CHECK(minFeatureCells(g, 1) == std::optional<int>(morphogen::kDefaultFeatureLimit));
        CHECK(minFeatureCells(g, 1, 3) == std::optional<int>(3));
        CHECK(minFeatureCells(g, 1, 30) == std::optional<int>(20));
        CHECK_THROWS_AS(minFeatureCells(g, 1, 0), std::invalid_argument);
    }

    TEST_CASE("a block filling the whole grid is limited by the grid size")
    {
        Grid2D<std::uint8_t> g(5, 7, 4);
        CHECK(minFeatureCells(g, 4) == std::optional<int>(5));
    }

    TEST_CASE("an L shape with 2-wide arms is 2, and a diagonal line is 1")
    {
        Grid2D<std::uint8_t> ell(12, 12, 0);
        fill2D(ell, 2, 10, 2, 4, 1);
        fill2D(ell, 2, 4, 2, 10, 1);
        CHECK(minFeatureCells(ell, 1) == std::optional<int>(2));

        Grid2D<std::uint8_t> diagonal(10, 10, 0);
        for (int n = 0; n < 10; ++n) {
            diagonal.at(n, n) = 1;
        }
        CHECK(minFeatureCells(diagonal, 1) == std::optional<int>(1));

        Grid2D<std::uint8_t> thickDiagonal(10, 10, 0);
        for (int n = 0; n < 9; ++n) {
            thickDiagonal.at(n, n) = 1;
            thickDiagonal.at(n + 1, n) = 1;
        }
        CHECK(minFeatureCells(thickDiagonal, 1) == std::optional<int>(1));
    }

    TEST_CASE("the thinnest part decides, and a one-cell bump counts as a 1-cell feature")
    {
        Grid2D<std::uint8_t> g(16, 12, 0);
        fill2D(g, 1, 6, 1, 6, 1);
        fill2D(g, 8, 10, 1, 11, 1);
        CHECK(minFeatureCells(g, 1) == std::optional<int>(2));

        Grid2D<std::uint8_t> bump(12, 12, 0);
        fill2D(bump, 2, 8, 2, 8, 1);
        bump.at(5, 8) = 1;
        CHECK(minFeatureCells(bump, 1) == std::optional<int>(1));
    }

    TEST_CASE("gaps are features too: a one-cell gap of material 0 between two blocks is 1")
    {
        Grid2D<std::uint8_t> g(13, 8, 1);
        fill2D(g, 6, 7, 0, 8, 0);
        CHECK(minFeatureCells(g, 0) == std::optional<int>(1));
        CHECK(minFeatureCells(g, 1) == std::optional<int>(6));
    }

    TEST_CASE("an absent material gives no answer")
    {
        Grid2D<std::uint8_t> g(4, 4, 0);
        CHECK_FALSE(minFeatureCells(g, 3).has_value());
        Grid3D<std::uint8_t> h(3, 3, 3, 1);
        CHECK_FALSE(minFeatureCells(h, 0).has_value());
    }

    TEST_CASE("3D: a 1-cell plate is 1, a 2-cell plate is 2, a 4-cell cube is 4")
    {
        Grid3D<std::uint8_t> plate(6, 6, 6, 0);
        fill3D(plate, 0, 6, 0, 6, 3, 4, 2);
        CHECK(minFeatureCells(plate, 2) == std::optional<int>(1));

        Grid3D<std::uint8_t> thick(6, 6, 6, 0);
        fill3D(thick, 0, 6, 1, 3, 0, 6, 2);
        CHECK(minFeatureCells(thick, 2) == std::optional<int>(2));

        Grid3D<std::uint8_t> cube(8, 8, 8, 0);
        fill3D(cube, 2, 6, 2, 6, 2, 6, 1);
        CHECK(minFeatureCells(cube, 1, 8) == std::optional<int>(4));

        Grid3D<std::uint8_t> rod(8, 8, 8, 0);
        fill3D(rod, 3, 6, 3, 6, 0, 8, 1);
        fill3D(rod, 0, 8, 4, 5, 4, 5, 1);
        CHECK(minFeatureCells(rod, 1) == std::optional<int>(1));
    }
}

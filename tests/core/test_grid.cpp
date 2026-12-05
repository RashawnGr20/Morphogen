#include "core/Grid.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <stdexcept>
#include <vector>

using morphogen::Grid2D;
using morphogen::Grid3D;

TEST_SUITE("gate_p1")
{
    TEST_CASE("Grid2D index round trip hits every cell exactly once")
    {
        const Grid2D<int> g(3, 4);
        std::vector<int> hits(g.size(), 0);
        for (int j = 0; j < g.ny(); ++j) {
            for (int i = 0; i < g.nx(); ++i) {
                const std::size_t n = g.index(i, j);
                REQUIRE(n < g.size());
                ++hits[n];
                int ri = -1;
                int rj = -1;
                g.coords(n, ri, rj);
                CHECK(ri == i);
                CHECK(rj == j);
            }
        }
        for (int h : hits) {
            CHECK(h == 1);
        }
    }

    TEST_CASE("Grid3D index round trip hits every cell exactly once")
    {
        const Grid3D<int> g(3, 4, 5);
        std::vector<int> hits(g.size(), 0);
        for (int k = 0; k < g.nz(); ++k) {
            for (int j = 0; j < g.ny(); ++j) {
                for (int i = 0; i < g.nx(); ++i) {
                    const std::size_t n = g.index(i, j, k);
                    REQUIRE(n < g.size());
                    ++hits[n];
                    int ri = -1;
                    int rj = -1;
                    int rk = -1;
                    g.coords(n, ri, rj, rk);
                    CHECK(ri == i);
                    CHECK(rj == j);
                    CHECK(rk == k);
                }
            }
        }
        for (int h : hits) {
            CHECK(h == 1);
        }
    }

    TEST_CASE("layout is x fastest, then y, then z")
    {
        const Grid2D<float> g2(3, 4);
        CHECK(g2.index(0, 0) == 0);
        CHECK(g2.index(1, 0) == 1);
        CHECK(g2.index(0, 1) == 3);
        CHECK(g2.index(2, 3) == 11);

        const Grid3D<float> g3(3, 4, 5);
        CHECK(g3.index(1, 0, 0) == 1);
        CHECK(g3.index(0, 1, 0) == 3);
        CHECK(g3.index(0, 0, 1) == 12);
        CHECK(g3.index(2, 3, 4) == 59);
    }

    TEST_CASE("at() and data() address the same cell")
    {
        Grid2D<float> g2(3, 4);
        g2.at(2, 1) = 7.5f;
        CHECK(g2.data()[g2.index(2, 1)] == 7.5f);
        CHECK(g2.data()[5] == 7.5f);

        Grid3D<std::uint8_t> g3(3, 4, 5);
        g3.at(1, 2, 3) = 9;
        CHECK(g3.data()[g3.index(1, 2, 3)] == 9);
        CHECK(g3.data()[1 + 3 * (2 + 4 * 3)] == 9);
    }

    TEST_CASE("construction sets sizes and the initial value")
    {
        const Grid2D<double> g2(5, 2, 1.5);
        CHECK(g2.nx() == 5);
        CHECK(g2.ny() == 2);
        CHECK(g2.size() == 10);
        for (std::size_t n = 0; n < g2.size(); ++n) {
            CHECK(g2.data()[n] == 1.5);
        }

        const Grid3D<std::uint8_t> g3(2, 3, 4);
        CHECK(g3.size() == 24);
        CHECK(g3.minValue() == 0);
        CHECK(g3.maxValue() == 0);
    }

    TEST_CASE("fill overwrites every cell")
    {
        Grid3D<float> g(3, 4, 5, 2.0f);
        g.fill(-1.25f);
        for (std::size_t n = 0; n < g.size(); ++n) {
            CHECK(g.data()[n] == -1.25f);
        }
    }

    TEST_CASE("minValue and maxValue find values at the first, middle and last cells")
    {
        Grid2D<float> g2(4, 3, 1.0f);
        g2.at(0, 0) = -3.0f;
        g2.at(3, 2) = 8.0f;
        CHECK(g2.minValue() == -3.0f);
        CHECK(g2.maxValue() == 8.0f);

        g2.fill(1.0f);
        g2.at(3, 2) = -4.0f;
        g2.at(0, 0) = 6.0f;
        CHECK(g2.minValue() == -4.0f);
        CHECK(g2.maxValue() == 6.0f);

        Grid3D<int> g3(3, 4, 5, 10);
        g3.at(1, 2, 2) = -7;
        g3.at(2, 1, 3) = 42;
        CHECK(g3.minValue() == -7);
        CHECK(g3.maxValue() == 42);
    }

    TEST_CASE("copies are independent")
    {
        Grid2D<int> a(2, 2, 1);
        Grid2D<int> b = a;
        b.at(1, 1) = 5;
        CHECK(a.at(1, 1) == 1);
        CHECK(b.at(1, 1) == 5);
    }

    TEST_CASE("sizes below 1 are rejected")
    {
        CHECK_THROWS_AS(Grid2D<float>(0, 3), std::invalid_argument);
        CHECK_THROWS_AS(Grid2D<float>(3, -1), std::invalid_argument);
        CHECK_THROWS_AS(Grid3D<float>(3, 4, 0), std::invalid_argument);
        CHECK_THROWS_AS(Grid3D<float>(-2, 4, 5), std::invalid_argument);
    }

#if MORPHOGEN_BOUNDS_CHECKS
    TEST_CASE("at() rejects every out-of-range coordinate when bounds checks are on")
    {
        Grid2D<float> g2(3, 4);
        CHECK_THROWS_AS(g2.at(-1, 0), std::out_of_range);
        CHECK_THROWS_AS(g2.at(3, 0), std::out_of_range);
        CHECK_THROWS_AS(g2.at(0, -1), std::out_of_range);
        CHECK_THROWS_AS(g2.at(0, 4), std::out_of_range);
        CHECK_NOTHROW(g2.at(2, 3));

        const Grid3D<float> g3(3, 4, 5);
        CHECK_THROWS_AS(g3.at(3, 0, 0), std::out_of_range);
        CHECK_THROWS_AS(g3.at(0, 4, 0), std::out_of_range);
        CHECK_THROWS_AS(g3.at(0, 0, 5), std::out_of_range);
        CHECK_THROWS_AS(g3.at(0, 0, -1), std::out_of_range);
        CHECK_NOTHROW(g3.at(2, 3, 4));
    }
#endif
}

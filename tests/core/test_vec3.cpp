#include "core/Vec3.h"

#include <doctest/doctest.h>

#include <type_traits>

using morphogen::Vec3;

namespace {

// Exact comparison: every value below is exactly representable in float, so no tolerance is needed.
constexpr bool sameExact(Vec3 a, Vec3 b)
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

}

// Compile-time checks: these fail the build, not the test run.
static_assert(sizeof(Vec3) == 12, "Vec3 must stay three packed floats");
static_assert(std::is_trivially_copyable<Vec3>::value,
              "Vec3 must be memcpy-able (GPU copies later)");
static_assert(sameExact(Vec3(), Vec3(0.0f, 0.0f, 0.0f)), "default is zero");
static_assert(sameExact(Vec3(1, 2, 3) + Vec3(4, 5, 6), Vec3(5, 7, 9)), "addition");
static_assert(sameExact(Vec3(4, 5, 6) - Vec3(1, 2, 3), Vec3(3, 3, 3)), "subtraction");
static_assert(sameExact(Vec3(1, -2, 3) * 2.0f, Vec3(2, -4, 6)), "vector * scalar");
static_assert(sameExact(2.0f * Vec3(1, -2, 3), Vec3(2, -4, 6)), "scalar * vector");
static_assert(morphogen::dot(Vec3(1, 2, 3), Vec3(4, -5, 6)) == 12.0f, "dot");
static_assert(sameExact(Vec3::fromRGB255(255, 0, 255), Vec3(1, 0, 1)), "RGB endpoints");

TEST_SUITE("gate_p0")
{
    TEST_CASE("Vec3 default constructs to zero")
    {
        const Vec3 v;
        CHECK(v.x == 0.0f);
        CHECK(v.y == 0.0f);
        CHECK(v.z == 0.0f);
    }

    TEST_CASE("Vec3 addition and subtraction are exact and inverse")
    {
        const Vec3 a(1.5f, -2.0f, 3.25f);
        const Vec3 b(0.5f, 4.0f, -1.25f);
        CHECK(sameExact(a + b, Vec3(2.0f, 2.0f, 2.0f)));
        CHECK(sameExact(a - b, Vec3(1.0f, -6.0f, 4.5f)));
        CHECK(sameExact((a + b) - b, a));
    }

    TEST_CASE("Vec3 scalar multiply works in both operand orders")
    {
        const Vec3 v(1.0f, -2.0f, 0.5f);
        CHECK(sameExact(v * 3.0f, Vec3(3.0f, -6.0f, 1.5f)));
        CHECK(sameExact(3.0f * v, v * 3.0f));
        CHECK(sameExact(v * 0.0f, Vec3()));
    }

    TEST_CASE("dot product")
    {
        CHECK(morphogen::dot(Vec3(1, 0, 0), Vec3(0, 1, 0)) == 0.0f);
        CHECK(morphogen::dot(Vec3(1, 2, 3), Vec3(1, 2, 3)) == 14.0f);
        CHECK(morphogen::dot(Vec3(1, 2, 3), Vec3(-1, -2, -3)) == -14.0f);
    }

    TEST_CASE("length")
    {
        CHECK(morphogen::length(Vec3(3, 4, 0)) == doctest::Approx(5.0f));
        CHECK(morphogen::length(Vec3(0, 0, -2)) == doctest::Approx(2.0f));
        CHECK(morphogen::length(Vec3()) == 0.0f);
    }

    TEST_CASE("normalize gives unit length and keeps direction")
    {
        // 1e-6: float has ~7 significant digits, and one sqrt plus one divide stay well inside
        // that.
        const Vec3 inputs[] = {Vec3(3, 4, 0), Vec3(1, 2, 3), Vec3(-0.001f, 0.002f, 0.0005f),
                               Vec3(1000, -2000, 500)};
        for (const Vec3& v : inputs) {
            const Vec3 n = morphogen::normalize(v);
            CHECK(morphogen::length(n) == doctest::Approx(1.0f).epsilon(1e-6));
            // Same direction: projecting the original onto n recovers its full length.
            CHECK(morphogen::dot(v, n) == doctest::Approx(morphogen::length(v)).epsilon(1e-6));
        }
    }

    TEST_CASE("normalize of the zero vector is the zero vector")
    {
        CHECK(sameExact(morphogen::normalize(Vec3()), Vec3()));
    }

    TEST_CASE("fromRGB255 maps 0-255 channels to 0-1")
    {
        CHECK(sameExact(Vec3::fromRGB255(0, 0, 0), Vec3()));
        CHECK(sameExact(Vec3::fromRGB255(255, 0, 0), Vec3(1, 0, 0)));
        const Vec3 sage = Vec3::fromRGB255(138, 153, 92);
        CHECK(sage.x == doctest::Approx(138.0f / 255.0f));
        CHECK(sage.y == doctest::Approx(0.6f));
        CHECK(sage.z == doctest::Approx(92.0f / 255.0f));
    }
}

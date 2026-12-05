#include "core/Scene.h"
#include "core/Sdf.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <stdexcept>

using morphogen::makeBox;
using morphogen::makeCircle;
using morphogen::makeCylinderZ;
using morphogen::makeRect;
using morphogen::makeSphere;
using morphogen::Op;
using morphogen::Primitive;
using morphogen::primitiveDistance;
using morphogen::Scene;
using morphogen::SdfSample;
using morphogen::Shape;
using morphogen::Vec3;

namespace {

const float kSqrt2 = std::sqrt(2.0f);
const float kSqrt3 = std::sqrt(3.0f);

bool sameVec(Vec3 a, Vec3 b)
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

float unitFloat(std::mt19937& gen)
{
    return static_cast<float>(static_cast<double>(gen()) / 4294967296.0);
}

Vec3 randomPoint(std::mt19937& gen, float lo, float hi)
{
    const float x = lo + (hi - lo) * unitFloat(gen);
    const float y = lo + (hi - lo) * unitFloat(gen);
    const float z = lo + (hi - lo) * unitFloat(gen);
    return Vec3(x, y, z);
}

Scene mixedScene()
{
    Scene s;
    s.add(makeBox(Vec3(0, 0, 0), Vec3(2, 2, 2)), Op::Union, 1);
    s.add(makeSphere(Vec3(2, 1, 1), 0.8f), Op::Union, 2);
    s.add(makeCylinderZ(1, 1, -1, 3, 0.4f), Op::Subtract);
    s.add(makeCylinderZ(0.5f, 1.5f, 0.5f, 1.5f, 0.3f), Op::Union, 3);
    s.add(makeSphere(Vec3(1, 1, 1), 1.6f), Op::Intersect);
    s.add(makeSphere(Vec3(-0.5f, -0.5f, -0.5f), 0.3f), Op::Union, 4);
    s.add(makeRect(2.5f, 2.5f, 2.9f, 2.9f), Op::Union, 5);
    return s;
}

}

TEST_SUITE("gate_p2")
{
    TEST_CASE("builders store center, half extents and radius and default to union with material 0")
    {
        const Primitive box = makeBox(Vec3(0, 0, 0), Vec3(2, 4, 6));
        CHECK(box.shape == Shape::Box);
        CHECK(sameVec(box.center, Vec3(1, 2, 3)));
        CHECK(sameVec(box.halfSize, Vec3(1, 2, 3)));
        CHECK(box.op == Op::Union);
        CHECK(box.material == 0);

        const Primitive sphere = makeSphere(Vec3(1, 2, 3), 0.5f);
        CHECK(sphere.shape == Shape::Sphere);
        CHECK(sameVec(sphere.center, Vec3(1, 2, 3)));
        CHECK(sphere.radius == 0.5f);

        const Primitive cyl = makeCylinderZ(1, 2, -1, 3, 0.25f);
        CHECK(cyl.shape == Shape::CylinderZ);
        CHECK(sameVec(cyl.center, Vec3(1, 2, 1)));
        CHECK(cyl.halfSize.z == 2.0f);
        CHECK(cyl.radius == 0.25f);

        const Primitive rect = makeRect(0, 0, 4, 2);
        CHECK(rect.shape == Shape::Box);
        CHECK(rect.center.z == 0.0f);
        CHECK(rect.halfSize.z == morphogen::kExtrudeHalfHeight);

        const Primitive circle = makeCircle(1, 1, 2);
        CHECK(circle.shape == Shape::CylinderZ);
        CHECK(circle.center.z == 0.0f);
        CHECK(circle.halfSize.z == morphogen::kExtrudeHalfHeight);
    }

    TEST_CASE("box distance is exact outside, on the surface and inside")
    {
        const Primitive box = makeBox(Vec3(0, 0, 0), Vec3(2, 2, 2));
        CHECK(primitiveDistance(box, Vec3(3, 1, 1)) == 1.0f);
        CHECK(primitiveDistance(box, Vec3(-0.5f, 1, 1)) == 0.5f);
        CHECK(primitiveDistance(box, Vec3(1, 1, 4)) == 2.0f);
        CHECK(primitiveDistance(box, Vec3(3, 3, 1)) == doctest::Approx(kSqrt2).epsilon(1e-6));
        CHECK(primitiveDistance(box, Vec3(3, 3, 3)) == doctest::Approx(kSqrt3).epsilon(1e-6));
        CHECK(primitiveDistance(box, Vec3(2, 1, 1)) == 0.0f);
        CHECK(primitiveDistance(box, Vec3(1, 1, 1)) == -1.0f);
        CHECK(primitiveDistance(box, Vec3(1.5f, 1, 1)) == -0.5f);
        CHECK(primitiveDistance(box, Vec3(1.75f, 1.5f, 1)) == -0.25f);
    }

    TEST_CASE("sphere distance is exact")
    {
        const Primitive sphere = makeSphere(Vec3(1, 2, 3), 2.0f);
        CHECK(primitiveDistance(sphere, Vec3(1, 2, 3)) == -2.0f);
        CHECK(primitiveDistance(sphere, Vec3(1, 2, 4)) == -1.0f);
        CHECK(primitiveDistance(sphere, Vec3(1, 2, 5)) == 0.0f);
        CHECK(primitiveDistance(sphere, Vec3(1, 2, 6)) == 1.0f);
        CHECK(primitiveDistance(sphere, Vec3(4, 6, 3)) == 3.0f);
    }

    TEST_CASE("capped z-cylinder distance is exact on the side, the caps and the rim")
    {
        const Primitive cyl = makeCylinderZ(0, 0, -1, 1, 1.0f);
        CHECK(primitiveDistance(cyl, Vec3(3, 0, 0)) == 2.0f);
        CHECK(primitiveDistance(cyl, Vec3(3, 4, 0)) == 4.0f);
        CHECK(primitiveDistance(cyl, Vec3(0, 0, 3)) == 2.0f);
        CHECK(primitiveDistance(cyl, Vec3(0.5f, 0, -2)) == 1.0f);
        CHECK(primitiveDistance(cyl, Vec3(2, 0, 2)) == doctest::Approx(kSqrt2).epsilon(1e-6));
        CHECK(primitiveDistance(cyl, Vec3(1, 0, 0)) == 0.0f);
        CHECK(primitiveDistance(cyl, Vec3(0, 0, 1)) == 0.0f);
        CHECK(primitiveDistance(cyl, Vec3(0, 0, 0)) == -1.0f);
        CHECK(primitiveDistance(cyl, Vec3(0.5f, 0, 0)) == -0.5f);
        CHECK(primitiveDistance(cyl, Vec3(0, 0, 0.75f)) == -0.25f);
    }

    TEST_CASE("primitiveDistance dispatches to the matching shape function")
    {
        const Vec3 p(0.3f, -1.2f, 2.5f);
        const Primitive box = makeBox(Vec3(-1, -2, 0), Vec3(1, 0, 2));
        const Primitive sphere = makeSphere(Vec3(0, 0, 1), 1.5f);
        const Primitive cyl = makeCylinderZ(0.5f, -1, 0, 2, 0.75f);
        CHECK(primitiveDistance(box, p) == morphogen::boxDistance(p, box.center, box.halfSize));
        CHECK(primitiveDistance(sphere, p) ==
              morphogen::sphereDistance(p, sphere.center, sphere.radius));
        CHECK(primitiveDistance(cyl, p) ==
              morphogen::cylinderZDistance(p, cyl.center, cyl.radius, cyl.halfSize.z));
    }

    TEST_CASE("2D rect and circle give the 2D distances on the z = 0 plane")
    {
        const Primitive rect = makeRect(0, 0, 4, 2);
        CHECK(primitiveDistance(rect, Vec3(5, 1, 0)) == 1.0f);
        CHECK(primitiveDistance(rect, Vec3(2, -3, 0)) == 3.0f);
        CHECK(primitiveDistance(rect, Vec3(5, 3, 0)) == doctest::Approx(kSqrt2).epsilon(1e-6));
        CHECK(primitiveDistance(rect, Vec3(1, 1, 0)) == -1.0f);
        CHECK(primitiveDistance(rect, Vec3(3.5f, 1, 0)) == -0.5f);

        const Primitive big = makeRect(0, 0, 100, 100);
        CHECK(primitiveDistance(big, Vec3(50, 50, 0)) == -50.0f);

        const Primitive circle = makeCircle(1, 1, 2);
        CHECK(primitiveDistance(circle, Vec3(1, 1, 0)) == -2.0f);
        CHECK(primitiveDistance(circle, Vec3(4, 5, 0)) == 3.0f);
        CHECK(primitiveDistance(circle, Vec3(3, 1, 0)) == 0.0f);
    }

    TEST_CASE("builders reject non-finite values, empty extents and non-positive radii")
    {
        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float inf = std::numeric_limits<float>::infinity();

        CHECK_THROWS_AS(makeBox(Vec3(0, 0, 0), Vec3(0, 1, 1)), std::invalid_argument);
        CHECK_THROWS_AS(makeBox(Vec3(0, 0, 0), Vec3(1, -1, 1)), std::invalid_argument);
        CHECK_THROWS_AS(makeBox(Vec3(0, 0, 2), Vec3(1, 1, 1)), std::invalid_argument);
        CHECK_THROWS_AS(makeBox(Vec3(nan, 0, 0), Vec3(1, 1, 1)), std::invalid_argument);
        CHECK_THROWS_AS(makeBox(Vec3(0, 0, 0), Vec3(1, inf, 1)), std::invalid_argument);

        CHECK_THROWS_AS(makeSphere(Vec3(0, 0, 0), 0.0f), std::invalid_argument);
        CHECK_THROWS_AS(makeSphere(Vec3(0, 0, 0), -1.0f), std::invalid_argument);
        CHECK_THROWS_AS(makeSphere(Vec3(0, 0, 0), nan), std::invalid_argument);
        CHECK_THROWS_AS(makeSphere(Vec3(0, 0, 0), inf), std::invalid_argument);
        CHECK_THROWS_AS(makeSphere(Vec3(0, nan, 0), 1.0f), std::invalid_argument);

        CHECK_THROWS_AS(makeCylinderZ(0, 0, 1, 1, 1), std::invalid_argument);
        CHECK_THROWS_AS(makeCylinderZ(0, 0, 2, 1, 1), std::invalid_argument);
        CHECK_THROWS_AS(makeCylinderZ(0, 0, 0, 1, 0), std::invalid_argument);
        CHECK_THROWS_AS(makeCylinderZ(nan, 0, 0, 1, 1), std::invalid_argument);
        CHECK_THROWS_AS(makeCylinderZ(0, 0, 0, inf, 1), std::invalid_argument);

        CHECK_THROWS_AS(makeRect(0, 0, 0, 1), std::invalid_argument);
        CHECK_THROWS_AS(makeRect(0, 2, 1, 1), std::invalid_argument);
        CHECK_THROWS_AS(makeCircle(0, 0, -0.5f), std::invalid_argument);
        CHECK_THROWS_AS(makeCircle(0, nan, 1), std::invalid_argument);
    }
}

TEST_SUITE("gate_p2")
{
    TEST_CASE("an empty scene is infinitely far away and has material 0")
    {
        const Scene s;
        CHECK(s.empty());
        CHECK(s.size() == 0);
        const SdfSample sample = s.evaluate(Vec3(1, 2, 3));
        CHECK(sample.distance == std::numeric_limits<float>::infinity());
        CHECK(sample.material == 0);
    }

    TEST_CASE("add stores op and material, rejects a union with material 0 and zeroes the rest")
    {
        Scene s;
        CHECK_THROWS_AS(s.add(makeBox(Vec3(0, 0, 0), Vec3(1, 1, 1)), Op::Union, 0),
                        std::invalid_argument);
        CHECK_THROWS_AS(s.add(makeBox(Vec3(0, 0, 0), Vec3(1, 1, 1)), Op::Union),
                        std::invalid_argument);
        CHECK(s.empty());

        Primitive dirty = makeSphere(Vec3(0, 0, 0), 1.0f);
        dirty.reserved = 9;
        s.add(dirty, Op::Union, 7);
        s.add(makeSphere(Vec3(0, 0, 0), 0.5f), Op::Subtract, 5);
        s.add(makeSphere(Vec3(0, 0, 0), 2.0f), Op::Intersect, 6);
        REQUIRE(s.size() == 3);
        CHECK(s.primitives()[0].op == Op::Union);
        CHECK(s.primitives()[0].material == 7);
        CHECK(s.primitives()[0].reserved == 0);
        CHECK(s.primitives()[1].op == Op::Subtract);
        CHECK(s.primitives()[1].material == 0);
        CHECK(s.primitives()[2].op == Op::Intersect);
        CHECK(s.primitives()[2].material == 0);
    }

    TEST_CASE("a later union wins where two unions overlap")
    {
        Scene a;
        a.add(makeBox(Vec3(0, 0, 0), Vec3(2, 2, 2)), Op::Union, 1);
        a.add(makeBox(Vec3(1, 0, 0), Vec3(3, 2, 2)), Op::Union, 2);
        CHECK(a.material(Vec3(0.5f, 1, 1)) == 1);
        CHECK(a.material(Vec3(1.5f, 1, 1)) == 2);
        CHECK(a.material(Vec3(2.5f, 1, 1)) == 2);
        CHECK(a.material(Vec3(3.5f, 1, 1)) == 0);
        CHECK(a.distance(Vec3(1.5f, 1, 1)) == -0.5f);
        CHECK(a.distance(Vec3(3.5f, 1, 1)) == 0.5f);

        Scene b;
        b.add(makeBox(Vec3(1, 0, 0), Vec3(3, 2, 2)), Op::Union, 2);
        b.add(makeBox(Vec3(0, 0, 0), Vec3(2, 2, 2)), Op::Union, 1);
        CHECK(b.material(Vec3(0.5f, 1, 1)) == 1);
        CHECK(b.material(Vec3(1.5f, 1, 1)) == 1);
        CHECK(b.material(Vec3(2.5f, 1, 1)) == 2);
    }

    TEST_CASE("subtract carves a hole of material 0 and a later union refills it")
    {
        Scene s;
        s.add(makeBox(Vec3(0, 0, 0), Vec3(4, 4, 4)), Op::Union, 1);
        s.add(makeSphere(Vec3(2, 2, 2), 1.0f), Op::Subtract);
        CHECK(s.material(Vec3(2, 2, 2)) == 0);
        CHECK(s.distance(Vec3(2, 2, 2)) == 1.0f);
        CHECK(s.material(Vec3(2, 2, 3.5f)) == 1);
        CHECK(s.distance(Vec3(2, 2, 3.5f)) == -0.5f);
        CHECK(s.material(Vec3(0.5f, 0.5f, 0.5f)) == 1);

        s.add(makeSphere(Vec3(2, 2, 2), 0.5f), Op::Union, 3);
        CHECK(s.material(Vec3(2, 2, 2)) == 3);
        CHECK(s.distance(Vec3(2, 2, 2)) == -0.5f);
        CHECK(s.material(Vec3(2, 2, 2.75f)) == 0);
        CHECK(s.material(Vec3(0.5f, 0.5f, 0.5f)) == 1);
    }

    TEST_CASE("intersect clips to its shape and keeps the materials already there")
    {
        Scene s;
        s.add(makeBox(Vec3(0, 0, 0), Vec3(4, 4, 4)), Op::Union, 1);
        s.add(makeBox(Vec3(4, 0, 0), Vec3(6, 4, 4)), Op::Union, 2);
        s.add(makeSphere(Vec3(4, 2, 2), 1.5f), Op::Intersect, 9);
        CHECK(s.material(Vec3(3, 2, 2)) == 1);
        CHECK(s.material(Vec3(5, 2, 2)) == 2);
        CHECK(s.material(Vec3(1, 2, 2)) == 0);
        CHECK(s.distance(Vec3(1, 2, 2)) == 1.5f);
        CHECK(s.material(Vec3(4, 2, 6)) == 0);

        Scene alone;
        alone.add(makeSphere(Vec3(0, 0, 0), 1.0f), Op::Intersect);
        CHECK(alone.material(Vec3(0, 0, 0)) == 0);
        CHECK(alone.distance(Vec3(0, 0, 0)) == std::numeric_limits<float>::infinity());
    }

    TEST_CASE("a 2D rect with a round hole, sampled at z = 0")
    {
        Scene s;
        s.add(makeRect(0, 0, 4, 2), Op::Union, 1);
        s.add(makeCircle(1, 1, 0.5f), Op::Subtract);
        CHECK(s.material(Vec3(1, 1, 0)) == 0);
        CHECK(s.distance(Vec3(1, 1, 0)) == 0.5f);
        CHECK(s.material(Vec3(3, 1, 0)) == 1);
        CHECK(s.distance(Vec3(3, 1, 0)) == -1.0f);
        CHECK(s.material(Vec3(5, 1, 0)) == 0);
    }

    TEST_CASE("material is non-zero exactly where distance is negative")
    {
        const Scene s = mixedScene();
        std::mt19937 gen(20261205u);
        int mismatches = 0;
        int inside = 0;
        int accessorMismatches = 0;
        int materialsSeen[6] = {0, 0, 0, 0, 0, 0};
        for (int n = 0; n < 10000; ++n) {
            const Vec3 p = randomPoint(gen, -1.0f, 3.0f);
            const SdfSample sample = s.evaluate(p);
            if ((sample.material != 0) != (sample.distance < 0.0f)) {
                ++mismatches;
            }
            if (sample.distance < 0.0f) {
                ++inside;
            }
            if (sample.material < 6) {
                ++materialsSeen[sample.material];
            }
            if (s.distance(p) != sample.distance || s.material(p) != sample.material) {
                ++accessorMismatches;
            }
        }
        CHECK(mismatches == 0);
        CHECK(accessorMismatches == 0);
        CHECK(inside > 1000);
        CHECK(inside < 9000);
        for (int m = 0; m < 6; ++m) {
            CAPTURE(m);
            CHECK(materialsSeen[m] > 0);
        }
    }

    TEST_CASE("scene distance never changes faster than the distance between points")
    {
        const Scene s = mixedScene();
        std::mt19937 gen(5u);
        int violations = 0;
        float worstRatio = 0.0f;
        for (int n = 0; n < 10000; ++n) {
            const Vec3 p = randomPoint(gen, -1.0f, 3.0f);
            const Vec3 q =
                n % 2 == 0 ? p + randomPoint(gen, -0.5f, 0.5f) : randomPoint(gen, -1.0f, 3.0f);
            const float gap = morphogen::length(p - q);
            const float change = std::fabs(s.distance(p) - s.distance(q));
            if (change > gap * (1.0f + 1e-5f) + 1e-6f) {
                ++violations;
            }
            if (gap > 0.0f) {
                worstRatio = std::max(worstRatio, change / gap);
            }
        }
        CAPTURE(worstRatio);
        CHECK(violations == 0);
        MESSAGE("largest |d(p) - d(q)| / |p - q| over 10000 pairs: " << worstRatio);
    }
}

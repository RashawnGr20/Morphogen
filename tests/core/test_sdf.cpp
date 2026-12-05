#include "core/Scene.h"
#include "core/Sdf.h"

#include <doctest/doctest.h>

#include <cmath>
#include <limits>
#include <stdexcept>

using morphogen::makeBox;
using morphogen::makeCircle;
using morphogen::makeCylinderZ;
using morphogen::makeRect;
using morphogen::makeSphere;
using morphogen::Op;
using morphogen::Primitive;
using morphogen::primitiveDistance;
using morphogen::Shape;
using morphogen::Vec3;

namespace {

const float kSqrt2 = std::sqrt(2.0f);
const float kSqrt3 = std::sqrt(3.0f);

bool sameVec(Vec3 a, Vec3 b)
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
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

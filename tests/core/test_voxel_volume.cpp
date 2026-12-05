#include "core/Voxelize.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

using morphogen::countMaterials;
using morphogen::GridGeometry2D;
using morphogen::GridGeometry3D;
using morphogen::makeBox;
using morphogen::makeCylinderZ;
using morphogen::makeRect;
using morphogen::makeSphere;
using morphogen::Op;
using morphogen::Scene;
using morphogen::Vec3;

namespace {

const double kPi = 3.14159265358979323846;
const double kRadius = 0.3;
const float kCapLow = 0.25f;
const float kCapHigh = 0.75f;
const int kResolutions[4] = {16, 32, 64, 128};

const Vec3 kCenters[8] = {
    Vec3(0.478062f, 0.520846f, 0.515826f), Vec3(0.485304f, 0.499726f, 0.496969f),
    Vec3(0.509096f, 0.517323f, 0.475632f), Vec3(0.471701f, 0.520146f, 0.495966f),
    Vec3(0.515737f, 0.470126f, 0.496723f), Vec3(0.513292f, 0.483726f, 0.526716f),
    Vec3(0.524086f, 0.471835f, 0.471527f), Vec3(0.502485f, 0.526349f, 0.492872f),
};

GridGeometry3D unitCube(int n)
{
    GridGeometry3D g;
    g.nx = n;
    g.ny = n;
    g.nz = n;
    g.dx = 1.0f / static_cast<float>(n);
    return g;
}

std::size_t solidCells3D(const Scene& scene, const GridGeometry3D& g)
{
    return countMaterials(morphogen::voxelize(scene, g))[1];
}

double cellVolume(int n)
{
    const double dx = 1.0 / n;
    return dx * dx * dx;
}

struct ErrorStats
{
    double mean = 0.0;
    double worst = 0.0;
};

}

TEST_SUITE("gate_p2")
{
    TEST_CASE("an aligned box gives exactly extent / dx cells per axis, in 3D and 2D")
    {
        for (const int n : kResolutions) {
            CAPTURE(n);
            Scene box;
            box.add(makeBox(Vec3(0.25f, 0.125f, 0.5f), Vec3(0.75f, 0.875f, 0.625f)), Op::Union, 1);
            const std::size_t expected3 = static_cast<std::size_t>(n / 2) *
                                          static_cast<std::size_t>(3 * n / 4) *
                                          static_cast<std::size_t>(n / 8);
            CHECK(solidCells3D(box, unitCube(n)) == expected3);

            Scene rect;
            rect.add(makeRect(0.25f, 0.125f, 0.75f, 0.875f), Op::Union, 1);
            GridGeometry2D g;
            g.nx = n;
            g.ny = n;
            g.dx = 1.0f / static_cast<float>(n);
            const std::size_t expected2 =
                static_cast<std::size_t>(n / 2) * static_cast<std::size_t>(3 * n / 4);
            CHECK(countMaterials(morphogen::voxelize(rect, g))[1] == expected2);
        }
    }

    TEST_CASE("a box whose faces pass exactly through cell centers excludes those centers")
    {
        const float lo = 2.5f / 16.0f;
        const float hi = 6.5f / 16.0f;
        Scene s;
        s.add(makeBox(Vec3(lo, lo, lo), Vec3(hi, hi, hi)), Op::Union, 1);
        CHECK(s.distance(Vec3(lo, 0.25f, 0.25f)) == 0.0f);
        CHECK(solidCells3D(s, unitCube(16)) == 27);
    }

    TEST_CASE("sphere and cylinder volumes stay within the shell bound and converge")
    {
        const double sphereExact = 4.0 / 3.0 * kPi * kRadius * kRadius * kRadius;
        const double height = static_cast<double>(kCapHigh - kCapLow);
        const double cylinderExact = kPi * kRadius * kRadius * height;
        ErrorStats sphereStats[4];
        ErrorStats cylinderStats[4];

        for (int r = 0; r < 4; ++r) {
            const int n = kResolutions[r];
            const GridGeometry3D g = unitCube(n);
            const double h = std::sqrt(3.0) / 2.0 / n;
            const double sphereShell =
                4.0 / 3.0 * kPi * (std::pow(kRadius + h, 3) - std::pow(kRadius - h, 3));
            const double cylinderShell = kPi * ((kRadius + h) * (kRadius + h) * (height + 2.0 * h) -
                                                (kRadius - h) * (kRadius - h) * (height - 2.0 * h));
            for (const Vec3& c : kCenters) {
                CAPTURE(n);
                CAPTURE(c.x);
                Scene sphere;
                sphere.add(makeSphere(c, static_cast<float>(kRadius)), Op::Union, 1);
                const double sphereVolume =
                    static_cast<double>(solidCells3D(sphere, g)) * cellVolume(n);
                const double sphereError = std::fabs(sphereVolume - sphereExact);
                CHECK(sphereError <= sphereShell);

                Scene cylinder;
                cylinder.add(
                    makeCylinderZ(c.x, c.y, kCapLow, kCapHigh, static_cast<float>(kRadius)),
                    Op::Union, 1);
                const double cylinderVolume =
                    static_cast<double>(solidCells3D(cylinder, g)) * cellVolume(n);
                const double cylinderError = std::fabs(cylinderVolume - cylinderExact);
                CHECK(cylinderError <= cylinderShell);

                sphereStats[r].mean += sphereError / sphereExact / 8.0;
                sphereStats[r].worst = std::max(sphereStats[r].worst, sphereError / sphereExact);
                cylinderStats[r].mean += cylinderError / cylinderExact / 8.0;
                cylinderStats[r].worst =
                    std::max(cylinderStats[r].worst, cylinderError / cylinderExact);
            }
        }

        for (int r = 0; r < 4; ++r) {
            MESSAGE("n = " << kResolutions[r] << ": sphere mean " << sphereStats[r].mean << " max "
                           << sphereStats[r].worst << " | cylinder mean " << cylinderStats[r].mean
                           << " max " << cylinderStats[r].worst);
        }
        CHECK(sphereStats[3].mean <= sphereStats[0].mean / 8.0);
        CHECK(cylinderStats[3].mean <= cylinderStats[0].mean / 8.0);
        CHECK(sphereStats[3].worst <= 1e-3);
        CHECK(cylinderStats[3].worst <= 5e-3);
    }
}

#include "core/FeatureCheck.h"
#include "core/Png.h"
#include "core/Voxelize.h"

#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <optional>

using morphogen::Colormap;
using morphogen::countMaterials;
using morphogen::Grid2D;
using morphogen::Grid3D;
using morphogen::GridGeometry3D;
using morphogen::makeBox;
using morphogen::makeCylinderZ;
using morphogen::MaterialCounts;
using morphogen::Op;
using morphogen::Scene;
using morphogen::ValueRange;
using morphogen::Vec3;

namespace {

const float kDx = 1.0f / 64.0f;
const int kSliceK = 4;

Scene testScene()
{
    Scene s;
    s.add(makeBox(Vec3(0.125f, 0.125f, 0.25f), Vec3(0.625f, 0.625f, 0.75f)), Op::Union, 1);
    s.add(makeCylinderZ(0.3f, 0.45f, 0.0f, 1.0f, 0.1f), Op::Subtract);
    s.add(makeBox(Vec3(0.75f, 0.25f, 0.25f), Vec3(0.765625f, 0.6875f, 0.75f)), Op::Union, 2);
    return s;
}

GridGeometry3D sliceGeometry()
{
    GridGeometry3D g;
    g.nx = 64;
    g.ny = 48;
    g.nz = 8;
    g.dx = kDx;
    g.origin = Vec3(0.0f, 0.0f, 0.4375f);
    return g;
}

}

TEST_SUITE("gate_p2")
{
    TEST_CASE("the test scene slice has the hole, the box and the one-cell fin where they belong")
    {
        const Scene scene = testScene();
        const GridGeometry3D g = sliceGeometry();
        const Grid3D<std::uint8_t> volume = morphogen::voxelize(scene, g);
        const Grid2D<std::uint8_t> slice = morphogen::sliceZ(volume, kSliceK);
        REQUIRE(slice.nx() == 64);
        REQUIRE(slice.ny() == 48);

        CHECK(slice.at(19, 28) == 0);
        CHECK(slice.at(10, 10) == 1);
        CHECK(slice.at(8, 8) == 1);
        CHECK(slice.at(39, 39) == 1);
        CHECK(slice.at(7, 20) == 0);
        CHECK(slice.at(40, 20) == 0);
        CHECK(slice.at(20, 40) == 0);
        CHECK(slice.at(48, 16) == 2);
        CHECK(slice.at(48, 43) == 2);
        CHECK(slice.at(48, 15) == 0);
        CHECK(slice.at(48, 44) == 0);
        CHECK(slice.at(47, 30) == 0);
        CHECK(slice.at(49, 30) == 0);

        const MaterialCounts counts = countMaterials(slice);
        CHECK(counts[2] == 28);
        const double dx = static_cast<double>(kDx);
        const double r = 0.1;
        const double h = std::sqrt(2.0) / 2.0 * dx;
        const double pi = 3.14159265358979323846;
        const double holeArea = static_cast<double>(32 * 32 - counts[1]) * dx * dx;
        CHECK(std::fabs(holeArea - pi * r * r) <= pi * ((r + h) * (r + h) - (r - h) * (r - h)));

        for (int k = 0; k < g.nz; ++k) {
            CAPTURE(k);
            CHECK(countMaterials(morphogen::sliceZ(volume, k)) == counts);
        }

        CHECK(morphogen::minFeatureCells(slice, 2) == std::optional<int>(1));
        const std::optional<int> boxFeature = morphogen::minFeatureCells(slice, 1);
        REQUIRE(boxFeature.has_value());
        CHECK(*boxFeature >= 4);
        MESSAGE("box with hole: minFeatureCells = " << *boxFeature);
    }

    TEST_CASE("the test scene slice is written to PNG for inspection")
    {
        const Scene scene = testScene();
        const GridGeometry3D g = sliceGeometry();
        const Grid2D<std::uint8_t> materials =
            morphogen::sliceZ(morphogen::voxelize(scene, g), kSliceK);
        const Grid2D<float> distance =
            morphogen::sliceZ(morphogen::sampleDistance(scene, g), kSliceK);

        const std::filesystem::path dir(MORPHOGEN_TEST_OUTPUT_DIR);
        std::filesystem::create_directories(dir);
        const std::filesystem::path materialsPng = dir / "gate_p2_materials.png";
        const std::filesystem::path distancePng = dir / "gate_p2_distance.png";
        CHECK(morphogen::writePng(materials, materialsPng, ValueRange{0.0, 2.0}, Colormap::Viridis,
                                  8));
        CHECK(morphogen::writePng(distance, distancePng, ValueRange{-0.125, 0.125},
                                  Colormap::CoolWarm, 8));
        CHECK(std::filesystem::file_size(materialsPng) > 0);
        CHECK(std::filesystem::file_size(distancePng) > 0);
        MESSAGE("wrote " << materialsPng.string() << " and " << distancePng.string());
    }
}

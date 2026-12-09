#include "core/GridGeometry.h"
#include "core/Voxelize.h"
#include "domains/architecture/BuildScene.h"
#include "domains/architecture/DesignIO.h"
#include "domains/architecture/Realize.h"

#include <doctest/doctest.h>

#include <nlohmann/json.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace morphogen;
using namespace morphogen::architecture;
using nlohmann::json;

namespace {

Design loadDesign(const char* name)
{
    const std::filesystem::path path =
        std::filesystem::path(MORPHOGEN_TEST_DATA_DIR) / "architecture" / name;
    std::ifstream in(path);
    REQUIRE_MESSAGE(in.good(), "missing test data file " << path.string());
    const ParsedDesign parsed = parseDesign(json::parse(in));
    REQUIRE(parsed.errors.empty());
    REQUIRE(parsed.design.has_value());
    return *parsed.design;
}

struct Probe
{
    const char* what;
    Vec3 p;
    std::uint8_t material;
};

void checkProbes(const Design& design, const SceneOptions& options,
                 const std::vector<Probe>& probes)
{
    const RealizedPlan plan = realize(design);
    const Scene scene = buildScene(design, plan, options);
    const std::vector<SceneBox> boxes = buildBoxes(design, plan, options);
    for (const Probe& probe : probes) {
        CAPTURE(probe.what);
        CHECK(static_cast<int>(scene.material(probe.p)) == static_cast<int>(probe.material));
        CHECK(static_cast<int>(boxMaterialAt(boxes, probe.p)) == static_cast<int>(probe.material));
    }
}

SceneBox box(float x0, float y0, float z0, float x1, float y1, float z1)
{
    return {Vec3(x0, y0, z0), Vec3(x1, y1, z1), 1};
}

float volume(const SceneBox& b)
{
    return (b.hi.x - b.lo.x) * (b.hi.y - b.lo.y) * (b.hi.z - b.lo.z);
}

}

TEST_SUITE("gate_p5")
{
    TEST_CASE("P5.4 hand-checked points in four_rooms_m, in the SDF scene and the box list")
    {
        const Design design = loadDesign("four_rooms_m.json");
        checkProbes(
            design, SceneOptions{},
            {
                {"inside the entry-kitchen wall", Vec3(6.0f, 3.6f, 1.0f), kMaterialWall},
                {"entry room air", Vec3(4.0f, 4.5f, 1.0f), 0},
                {"door d2 gap", Vec3(6.0f, 4.5f, 1.0f), 0},
                {"wall above door d2", Vec3(6.0f, 4.5f, 2.4f), kMaterialWall},
                {"window w1 gap", Vec3(2.0f, 9.5f, 1.5f), 0},
                {"wall below window w1", Vec3(2.0f, 9.5f, 0.5f), kMaterialWall},
                {"wall above window w1", Vec3(2.0f, 9.5f, 2.4f), kMaterialWall},
                {"floor slab", Vec3(4.0f, 4.5f, -0.1f), kMaterialFloor},
                {"floor under exterior door d0", Vec3(4.0f, 3.0f, -0.1f), kMaterialFloor},
                {"exterior door d0 gap", Vec3(4.0f, 3.0f, 1.0f), 0},
                {"roof slab", Vec3(4.0f, 4.5f, 2.8f), kMaterialRoof},
                {"outside the house", Vec3(1.0f, 4.5f, 1.0f), 0},
                {"exterior corner is filled", Vec3(1.95f, 2.95f, 1.0f), kMaterialWall},
                {"floor reaches the outer wall face", Vec3(1.95f, 4.0f, -0.1f), kMaterialFloor},
                {"no floor beyond the outer wall face", Vec3(1.9f, 4.0f, -0.1f), 0},
            });
    }

    TEST_CASE("P5.4 the roof can be left out")
    {
        SceneOptions options;
        options.includeRoof = false;
        checkProbes(loadDesign("four_rooms_m.json"), options,
                    {
                        {"no roof", Vec3(4.0f, 4.5f, 2.8f), 0},
                        {"floor stays", Vec3(4.0f, 4.5f, -0.1f), kMaterialFloor},
                    });
    }

    TEST_CASE("P5.4 primitive order: walls, cut-outs, then slabs")
    {
        const Design design = loadDesign("four_rooms_m.json");
        const RealizedPlan plan = realize(design);
        const Scene scene = buildScene(design, plan, SceneOptions{});
        REQUIRE(scene.size() == plan.walls.size() + design.openings.size() + 2);
        const std::vector<Primitive>& prims = scene.primitives();
        for (std::size_t n = 0; n < prims.size(); ++n) {
            CAPTURE(n);
            const bool isCut =
                n >= plan.walls.size() && n < plan.walls.size() + design.openings.size();
            CHECK(prims[n].op == (isCut ? Op::Subtract : Op::Union));
        }
        CHECK(prims[prims.size() - 2].material == kMaterialFloor);
        CHECK(prims.back().material == kMaterialRoof);
    }

    TEST_CASE("P5.4 the wall volume of one closed room is exact on an aligned grid")
    {
        Design design = loadDesign("single_room.json");
        design.openings.clear();
        SceneOptions options;
        options.includeRoof = false;
        const Scene scene = buildScene(design, realize(design), options);

        GridGeometry3D grid;
        grid.nx = 150;
        grid.ny = 190;
        grid.nz = 54;
        grid.dx = 0.05f;
        grid.origin = Vec3(1.025f, 2.025f, 0.0f);
        const MaterialCounts counts = countMaterials(voxelize(scene, grid));

        const std::size_t perLayer = 1680;
        CHECK(counts[kMaterialWall] == perLayer * 54);
        CHECK(counts[kMaterialFloor] == 0);
    }

    TEST_CASE("P5.4 neighbors stand outside the lot, only when given")
    {
        const Design design = loadDesign("four_rooms_m.json");
        checkProbes(design, SceneOptions{},
                    {
                        {"no left neighbor by default", Vec3(-1.5f, 8.0f, 3.0f), 0},
                    });

        SceneOptions options;
        options.neighbors = {
            {Side::Left, 6.0, 3.0},
            {Side::Right, 6.0, 3.0},
            {Side::Front, 4.0, 2.0},
            {Side::Rear, 9.0, 5.0},
        };
        checkProbes(design, options,
                    {
                        {"left neighbor", Vec3(-1.5f, 8.0f, 3.0f), kMaterialNeighbor},
                        {"right neighbor", Vec3(13.5f, 8.0f, 3.0f), kMaterialNeighbor},
                        {"front neighbor", Vec3(6.0f, -1.0f, 1.0f), kMaterialNeighbor},
                        {"rear neighbor", Vec3(6.0f, 20.0f, 8.0f), kMaterialNeighbor},
                        {"above the left neighbor", Vec3(-1.5f, 8.0f, 6.5f), 0},
                        {"beyond the left neighbor", Vec3(-3.5f, 8.0f, 3.0f), 0},
                        {"inside the lot", Vec3(1.0f, 8.0f, 3.0f), 0},
                    });
    }

    TEST_CASE("P5.4 bad scene options throw")
    {
        const Design design = loadDesign("four_rooms_m.json");
        const RealizedPlan plan = realize(design);
        SceneOptions thin;
        thin.wallThickness = 0.0;
        CHECK_THROWS_AS(buildScene(design, plan, thin), std::invalid_argument);
        SceneOptions flat;
        flat.neighbors = {{Side::Left, 0.0, 3.0}};
        CHECK_THROWS_AS(buildBoxes(design, plan, flat), std::invalid_argument);
    }

    TEST_CASE("P5.4 a window with head below sill cuts nothing and does not throw")
    {
        Design design = loadDesign("four_rooms_m.json");
        for (Opening& opening : design.openings) {
            if (opening.id == "w1") {
                opening.head = 0.5;
            }
        }
        const RealizedPlan plan = realize(design);
        CHECK_NOTHROW(buildScene(design, plan, SceneOptions{}));
        checkProbes(design, SceneOptions{},
                    {
                        {"w1 is solid wall", Vec3(2.0f, 9.5f, 1.5f), kMaterialWall},
                    });
    }

    TEST_CASE("P5.4 box difference")
    {
        const SceneBox solid = box(0, 0, 0, 4, 4, 4);

        std::vector<SceneBox> apart;
        subtractBox(solid, box(5, 5, 5, 6, 6, 6), apart);
        REQUIRE(apart.size() == 1);
        CHECK(volume(apart[0]) == 64.0f);

        std::vector<SceneBox> touching;
        subtractBox(solid, box(4, 0, 0, 5, 4, 4), touching);
        CHECK(touching.size() == 1);

        std::vector<SceneBox> inner;
        subtractBox(solid, box(1, 1, 1, 2, 2, 2), inner);
        CHECK(inner.size() == 6);
        float total = 0.0f;
        for (const SceneBox& piece : inner) {
            total += volume(piece);
            CHECK(piece.material == 1);
        }
        CHECK(total == 63.0f);
        CHECK(boxMaterialAt(inner, Vec3(1.5f, 1.5f, 1.5f)) == 0);
        CHECK(boxMaterialAt(inner, Vec3(0.5f, 1.5f, 1.5f)) == 1);
        CHECK(boxMaterialAt(inner, Vec3(1.5f, 1.5f, 3.5f)) == 1);

        std::vector<SceneBox> through;
        subtractBox(solid, box(1, -1, 1, 3, 5, 3), through);
        CHECK(through.size() == 4);
        float throughTotal = 0.0f;
        for (const SceneBox& piece : through) {
            throughTotal += volume(piece);
        }
        CHECK(throughTotal == 64.0f - 16.0f);

        std::vector<SceneBox> whole;
        subtractBox(solid, box(-1, -1, -1, 5, 5, 5), whole);
        CHECK(whole.empty());
    }
}

#include "core/Colormap.h"
#include "core/Image.h"
#include "domains/architecture/DesignIO.h"
#include "domains/architecture/PlanView.h"
#include "domains/architecture/Realize.h"

#include <doctest/doctest.h>

#include <nlohmann/json.hpp>

#include <cmath>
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

PlanView viewOf(const Design& design, const SceneOptions& scene = SceneOptions{},
                const PlanViewOptions& view = PlanViewOptions{})
{
    return makePlanView(design, realize(design), scene, view);
}

int cellX(const PlanView& view, double x)
{
    return static_cast<int>(std::floor((x - view.geometry.x0) / view.geometry.dx));
}

int cellY(const PlanView& view, double y)
{
    return static_cast<int>(std::floor((y - view.geometry.y0) / view.geometry.dx));
}

float valueAt(const PlanView& view, double x, double y)
{
    return view.values.at(cellX(view, x), cellY(view, y));
}

struct Probe
{
    const char* what;
    double x;
    double y;
    float value;
};

void checkProbes(const PlanView& view, const std::vector<Probe>& probes)
{
    for (const Probe& probe : probes) {
        CAPTURE(probe.what);
        CHECK(valueAt(view, probe.x, probe.y) == probe.value);
    }
}

}

TEST_SUITE("gate_p5")
{
    TEST_CASE("P5.5 the plan view of four_rooms_m covers the lot plus the margin")
    {
        const PlanView view = viewOf(loadDesign("four_rooms_m.json"));
        CHECK(view.geometry.nx == 280);
        CHECK(view.geometry.ny == 360);
        CHECK(view.geometry.dx == 0.05f);
        CHECK(view.geometry.x0 == -1.0f);
        CHECK(view.geometry.y0 == -1.0f);
        CHECK(view.values.nx() == 280);
        CHECK(view.values.ny() == 360);
    }

    TEST_CASE("P5.5 walls, gaps, rooms, lot and ground in four_rooms_m")
    {
        const PlanView view = viewOf(loadDesign("four_rooms_m.json"));
        checkProbes(view, {
                              {"entry-kitchen wall", 6.0, 3.6, kPlanWall},
                              {"front wall beside the door", 2.5, 3.0, kPlanWall},
                              {"door d2 gap, entry side", 5.97, 4.5, kPlanRoom},
                              {"door d2 gap, kitchen side", 6.03, 4.5, kPlanRoom},
                              {"window w1 gap, inside", 2.03, 9.5, kPlanRoom},
                              {"window w1 gap, outside", 1.97, 9.5, kPlanLot},
                              {"exterior door d0 gap, inside", 4.0, 3.03, kPlanRoom},
                              {"exterior door d0 gap, outside", 4.0, 2.97, kPlanLot},
                              {"entry room", 4.0, 4.5, kPlanRoom},
                              {"bedroom", 8.0, 9.5, kPlanRoom},
                              {"lot outside the house", 1.0, 1.0, kPlanLot},
                              {"ground outside the lot", -0.5, 8.0, kPlanGround},
                          });
    }

    TEST_CASE("P5.5 a cut below the sill shows the window as wall")
    {
        PlanViewOptions low;
        low.cutHeight = 0.5;
        const PlanView view = viewOf(loadDesign("four_rooms_m.json"), SceneOptions{}, low);
        checkProbes(view, {
                              {"window w1 below its sill", 2.0, 9.5, kPlanWall},
                              {"door d2 is still open", 6.0, 4.5, kPlanRoom},
                          });
    }

    TEST_CASE("P5.5 neighbors widen the view and show only if taller than the cut")
    {
        const Design design = loadDesign("four_rooms_m.json");
        SceneOptions tall;
        tall.neighbors = {{Side::Left, 6.0, 3.0}};
        const PlanView withTall = viewOf(design, tall);
        CHECK(withTall.geometry.x0 == -4.0f);
        CHECK(withTall.geometry.nx == 340);
        checkProbes(withTall, {{"left neighbor", -1.5, 8.0, kPlanNeighbor}});

        SceneOptions low;
        low.neighbors = {{Side::Left, 1.0, 3.0}};
        checkProbes(viewOf(design, low), {{"neighbor below the cut", -1.5, 8.0, kPlanGround}});
    }

    TEST_CASE("P5.5 the street side is at the bottom of the image")
    {
        const PlanView view = viewOf(loadDesign("four_rooms_m.json"));
        const ImageRgb8 image = colorize(view.values, ValueRange{0.0, 1.0}, Colormap::Viridis);
        const int i = cellX(view, 2.5);
        const int frontWall = cellY(view, 3.0);
        const int rearWall = cellY(view, 13.0);
        CHECK(image.pixel(i, view.geometry.ny - 1 - frontWall) == mapColor(Colormap::Viridis, 1.0));
        CHECK(frontWall < rearWall);
        CHECK(image.pixel(i, view.geometry.ny - 1) == mapColor(Colormap::Viridis, 0.0));
    }

    TEST_CASE("P5.5 bad view options throw")
    {
        const Design design = loadDesign("four_rooms_m.json");
        PlanViewOptions flat;
        flat.cutHeight = 0.0;
        CHECK_THROWS_AS(viewOf(design, SceneOptions{}, flat), std::invalid_argument);
        PlanViewOptions coarse;
        coarse.dx = 0.0f;
        CHECK_THROWS_AS(viewOf(design, SceneOptions{}, coarse), std::invalid_argument);
        PlanViewOptions negative;
        negative.margin = -1.0;
        CHECK_THROWS_AS(viewOf(design, SceneOptions{}, negative), std::invalid_argument);
        PlanViewOptions tiny;
        tiny.dx = 0.001f;
        CHECK_THROWS_AS(viewOf(design, SceneOptions{}, tiny), std::invalid_argument);
    }

    TEST_CASE("P5.5 plan PNGs for checking by eye")
    {
        const std::filesystem::path dir(MORPHOGEN_TEST_OUTPUT_DIR);
        std::filesystem::create_directories(dir);
        CHECK(writePlanPng(viewOf(loadDesign("four_rooms_m.json")),
                           dir / "gate_p5_plan_four_rooms.png"));
        CHECK(writePlanPng(viewOf(loadDesign("appendix_a.json")),
                           dir / "gate_p5_plan_appendix_a.png"));
        CHECK(writePlanPng(viewOf(loadDesign("circulation_m.json")),
                           dir / "gate_p5_plan_circulation.png"));
    }
}

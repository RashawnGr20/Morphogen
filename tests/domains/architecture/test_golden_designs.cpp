#include "domains/architecture/DesignIO.h"
#include "domains/architecture/Realize.h"
#include "domains/architecture/Validate.h"

#include <doctest/doctest.h>

#include <nlohmann/json.hpp>

#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace morphogen::architecture;
using nlohmann::json;

namespace {

struct ExpectedRoom
{
    std::string id;
    RoomType type;
    double x0;
    double y0;
    double x1;
    double y1;
};

struct Golden
{
    const char* file;
    LengthUnit units;
    std::vector<ExpectedRoom> rooms;
    std::size_t walls;
    std::size_t exteriorWalls;
};

Design loadGolden(const char* name)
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

bool near(double a, double b, double tolerance)
{
    return std::abs(a - b) <= tolerance;
}

void checkGolden(const Golden& golden)
{
    CAPTURE(golden.file);
    const Design design = loadGolden(golden.file);
    CHECK(design.units == golden.units);
    const RealizedPlan plan = realize(design);
    CHECK(validate(design, plan).empty());

    REQUIRE(plan.rooms.size() == golden.rooms.size());
    for (std::size_t n = 0; n < golden.rooms.size(); ++n) {
        const ExpectedRoom& e = golden.rooms[n];
        const RealizedRoom& r = plan.rooms[n];
        CAPTURE(e.id);
        CHECK(r.id == e.id);
        CHECK(r.type == e.type);
        CHECK(near(fromMeters(r.rect.x0, golden.units), e.x0, 1e-9));
        CHECK(near(fromMeters(r.rect.y0, golden.units), e.y0, 1e-9));
        CHECK(near(fromMeters(r.rect.x1, golden.units), e.x1, 1e-9));
        CHECK(near(fromMeters(r.rect.y1, golden.units), e.y1, 1e-9));
    }

    CHECK(plan.walls.size() == golden.walls);
    std::size_t exteriorWalls = 0;
    double exteriorLength = 0.0;
    std::vector<double> bordered(plan.rooms.size(), 0.0);
    for (const WallSegment& w : plan.walls) {
        if (w.exterior()) {
            ++exteriorWalls;
            exteriorLength += w.length();
        }
        for (const int room : {w.low, w.high}) {
            if (room != -1) {
                bordered[static_cast<std::size_t>(room)] += w.length();
            }
        }
    }
    CHECK(exteriorWalls == golden.exteriorWalls);
    const Rect& f = design.footprint;
    CHECK(near(exteriorLength, 2.0 * (f.width() + f.depth()), 1e-12));
    for (std::size_t n = 0; n < plan.rooms.size(); ++n) {
        const Rect& r = plan.rooms[n].rect;
        CHECK(near(bordered[n], 2.0 * (r.width() + r.depth()), 1e-12));
    }
    for (const PlacedOpening& opening : plan.openings) {
        CHECK(opening.issue == PlacementIssue::None);
    }
}

const WallSegment& wallAt(const RealizedPlan& plan, Orientation orientation, int low, int high)
{
    std::size_t found = plan.walls.size();
    for (std::size_t n = 0; n < plan.walls.size(); ++n) {
        const WallSegment& w = plan.walls[n];
        if (w.orientation == orientation && w.low == low && w.high == high) {
            found = n;
        }
    }
    REQUIRE_MESSAGE(found < plan.walls.size(), "no wall between rooms " << low << " and " << high);
    return plan.walls[found];
}

}

TEST_SUITE("gate_p4")
{
    TEST_CASE("golden: one room fills the footprint")
    {
        checkGolden({"single_room.json",
                     LengthUnit::Meters,
                     {{"studio", RoomType::Living, 2, 3, 8, 11}},
                     4,
                     4});
    }

    TEST_CASE("golden: two rooms, split x 0.25")
    {
        checkGolden(
            {"two_rooms.json",
             LengthUnit::Meters,
             {{"hall", RoomType::Hall, 1, 2, 3, 7}, {"living", RoomType::Living, 3, 2, 9, 7}},
             7,
             6});
    }

    TEST_CASE("golden: Appendix A with the missing door added")
    {
        checkGolden({"appendix_a_connected.json",
                     LengthUnit::Feet,
                     {{"living", RoomType::Living, 3, 15, 13.8, 47},
                      {"entry", RoomType::Entry, 13.8, 15, 27, 27.8},
                      {"bed1", RoomType::Bedroom, 13.8, 27.8, 27, 47}},
                     10,
                     7});
    }

    TEST_CASE("golden: a six-room house in feet, with x = 33 cut in both branches")
    {
        checkGolden({"six_rooms_ft.json",
                     LengthUnit::Feet,
                     {{"entry", RoomType::Entry, 5, 20, 15, 32},
                      {"living", RoomType::Living, 15, 20, 33, 32},
                      {"kitchen", RoomType::Kitchen, 33, 20, 45, 32},
                      {"bed1", RoomType::Bedroom, 5, 32, 25, 50},
                      {"bath", RoomType::Bathroom, 25, 32, 33, 50},
                      {"bed2", RoomType::Bedroom, 33, 32, 45, 50}},
                     18,
                     10});
        const RealizedPlan plan = realize(loadGolden("six_rooms_ft.json"));
        CHECK(wallAt(plan, Orientation::Vertical, 1, 2).at ==
              wallAt(plan, Orientation::Vertical, 4, 5).at);
    }

    TEST_CASE("golden: a four-room house in meters, with y = 6 cut in both branches")
    {
        checkGolden({"four_rooms_m.json",
                     LengthUnit::Meters,
                     {{"entry", RoomType::Entry, 2, 3, 6, 6},
                      {"living", RoomType::Living, 2, 6, 6, 13},
                      {"kitchen", RoomType::Kitchen, 6, 3, 10, 6},
                      {"bed1", RoomType::Bedroom, 6, 6, 10, 13}},
                     12,
                     8});
        const RealizedPlan plan = realize(loadGolden("four_rooms_m.json"));
        CHECK(wallAt(plan, Orientation::Horizontal, 0, 1).at ==
              wallAt(plan, Orientation::Horizontal, 2, 3).at);
    }
}

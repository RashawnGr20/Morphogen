#include "domains/architecture/DesignIO.h"
#include "domains/architecture/Realize.h"

#include <doctest/doctest.h>

#include <nlohmann/json.hpp>

#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

using namespace morphogen::architecture;
using nlohmann::json;

namespace {

constexpr auto H = Orientation::Horizontal;
constexpr auto V = Orientation::Vertical;

struct ExpectedWall
{
    Orientation orientation;
    double at;
    double from;
    double to;
    int low;
    int high;
    std::optional<Side> side;
};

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

Design metersDesign(const Rect& footprint, std::vector<LayoutNode> layout)
{
    Design design;
    design.units = LengthUnit::Meters;
    design.footprint = footprint;
    design.ceilingHeight = 2.7;
    design.layout = std::move(layout);
    return design;
}

bool near(double a, double b, double tolerance)
{
    return std::abs(a - b) <= tolerance;
}

void checkRect(const Rect& r, double x0, double y0, double x1, double y1, LengthUnit unit,
               double tolerance)
{
    CHECK(near(fromMeters(r.x0, unit), x0, tolerance));
    CHECK(near(fromMeters(r.y0, unit), y0, tolerance));
    CHECK(near(fromMeters(r.x1, unit), x1, tolerance));
    CHECK(near(fromMeters(r.y1, unit), y1, tolerance));
}

void checkWalls(const RealizedPlan& plan, const std::vector<ExpectedWall>& expected,
                LengthUnit unit, double tolerance)
{
    REQUIRE(plan.walls.size() == expected.size());
    for (std::size_t n = 0; n < expected.size(); ++n) {
        CAPTURE(n);
        const WallSegment& w = plan.walls[n];
        const ExpectedWall& e = expected[n];
        CHECK(w.orientation == e.orientation);
        CHECK(near(fromMeters(w.at, unit), e.at, tolerance));
        CHECK(near(fromMeters(w.from, unit), e.from, tolerance));
        CHECK(near(fromMeters(w.to, unit), e.to, tolerance));
        CHECK(w.low == e.low);
        CHECK(w.high == e.high);
        CHECK(w.side == e.side);
        CHECK(w.exterior() == (e.low == -1 || e.high == -1));
    }
}

void checkWallOrder(const RealizedPlan& plan)
{
    for (std::size_t n = 1; n < plan.walls.size(); ++n) {
        const WallSegment& a = plan.walls[n - 1];
        const WallSegment& b = plan.walls[n];
        CAPTURE(n);
        CHECK(std::tie(a.orientation, a.at, a.from) < std::tie(b.orientation, b.at, b.from));
    }
}

void checkWallTotals(const RealizedPlan& plan, const Rect& footprint, double tolerance)
{
    double exterior = 0.0;
    std::vector<double> bordered(plan.rooms.size(), 0.0);
    for (const WallSegment& w : plan.walls) {
        if (w.exterior()) {
            exterior += w.length();
        }
        for (const int room : {w.low, w.high}) {
            if (room != -1) {
                bordered[static_cast<std::size_t>(room)] += w.length();
            }
        }
    }
    CHECK(near(exterior, 2.0 * (footprint.width() + footprint.depth()), tolerance));
    for (std::size_t n = 0; n < plan.rooms.size(); ++n) {
        CAPTURE(n);
        const Rect& r = plan.rooms[n].rect;
        CHECK(near(bordered[n], 2.0 * (r.width() + r.depth()), tolerance));
    }
}

std::vector<LayoutNode> crossBranchLayout()
{
    return {
        Split{SplitAxis::X, 0.5, 1, 4},  Split{SplitAxis::Y, 0.12, 2, 3},
        Room{"a1", RoomType::Storage},   Room{"a2", RoomType::Storage},
        Split{SplitAxis::Y, 0.15, 5, 8}, Split{SplitAxis::Y, 0.8, 6, 7},
        Room{"b1", RoomType::Storage},   Room{"b2", RoomType::Storage},
        Room{"b3", RoomType::Storage},
    };
}

Opening window(const std::string& room, Side side, double pos, double width)
{
    Opening opening;
    opening.id = "w";
    opening.where = OnExterior{room, side};
    opening.pos = pos;
    opening.width = width;
    opening.sill = 0.9;
    opening.head = 2.1;
    return opening;
}

Opening door(const std::string& a, const std::string& b)
{
    Opening opening;
    opening.id = "d";
    opening.kind = OpeningKind::Door;
    opening.where = BetweenRooms{{a, b}};
    opening.width = 0.9;
    return opening;
}

}

TEST_SUITE("gate_p4")
{
    TEST_CASE("a single room is the footprint, with four exterior walls")
    {
        const Design design = metersDesign(Rect{1.0, 2.0, 5.0, 5.0}, {Room{"r", RoomType::Office}});
        const RealizedPlan plan = realize(design);
        REQUIRE(plan.rooms.size() == 1);
        CHECK(plan.rooms[0].id == "r");
        CHECK(plan.rooms[0].type == RoomType::Office);
        CHECK(plan.rooms[0].node == 0);
        CHECK(plan.rooms[0].path == "/layout");
        checkRect(plan.rooms[0].rect, 1, 2, 5, 5, LengthUnit::Meters, 0.0);
        checkWalls(plan,
                   {
                       {H, 2, 1, 5, -1, 0, Side::Front},
                       {H, 5, 1, 5, 0, -1, Side::Rear},
                       {V, 1, 2, 5, -1, 0, Side::Left},
                       {V, 5, 2, 5, 0, -1, Side::Right},
                   },
                   LengthUnit::Meters, 0.0);
    }

    TEST_CASE("two rooms: the cut is shared exactly, and the interior wall appears once")
    {
        const Design design = metersDesign(
            Rect{0.0, 0.0, 8.0, 4.0}, {Split{SplitAxis::X, 0.25, 1, 2}, Room{"a", RoomType::Hall},
                                       Room{"b", RoomType::Living}});
        const RealizedPlan plan = realize(design);
        REQUIRE(plan.rooms.size() == 2);
        checkRect(plan.rooms[0].rect, 0, 0, 2, 4, LengthUnit::Meters, 0.0);
        checkRect(plan.rooms[1].rect, 2, 0, 8, 4, LengthUnit::Meters, 0.0);
        CHECK(plan.rooms[0].rect.x1 == plan.rooms[1].rect.x0);
        CHECK(plan.rooms[0].path == "/layout/a");
        CHECK(plan.rooms[1].path == "/layout/b");
        CHECK(plan.rooms[1].node == 2);
        checkWalls(plan,
                   {
                       {H, 0, 0, 2, -1, 0, Side::Front},
                       {H, 0, 2, 8, -1, 1, Side::Front},
                       {H, 4, 0, 2, 0, -1, Side::Rear},
                       {H, 4, 2, 8, 1, -1, Side::Rear},
                       {V, 0, 0, 4, -1, 0, Side::Left},
                       {V, 2, 0, 4, 0, 1, std::nullopt},
                       {V, 8, 0, 4, 1, -1, Side::Right},
                   },
                   LengthUnit::Meters, 0.0);
        checkWallTotals(plan, design.footprint, 0.0);
    }

    TEST_CASE("the Appendix A design: hand-computed rooms, 10 walls and placed openings")
    {
        const Design design = loadDesign("appendix_a.json");
        const RealizedPlan plan = realize(design);
        const LengthUnit ft = LengthUnit::Feet;

        REQUIRE(plan.rooms.size() == 3);
        CHECK(plan.rooms[0].id == "living");
        CHECK(plan.rooms[0].path == "/layout/a");
        CHECK(plan.rooms[1].id == "entry");
        CHECK(plan.rooms[1].path == "/layout/b/a");
        CHECK(plan.rooms[2].id == "bed1");
        CHECK(plan.rooms[2].path == "/layout/b/b");
        checkRect(plan.rooms[0].rect, 3, 15, 13.8, 47, ft, 1e-9);
        checkRect(plan.rooms[1].rect, 13.8, 15, 27, 27.8, ft, 1e-9);
        checkRect(plan.rooms[2].rect, 13.8, 27.8, 27, 47, ft, 1e-9);

        checkWalls(plan,
                   {
                       {H, 15, 3, 13.8, -1, 0, Side::Front},
                       {H, 15, 13.8, 27, -1, 1, Side::Front},
                       {H, 27.8, 13.8, 27, 1, 2, std::nullopt},
                       {H, 47, 3, 13.8, 0, -1, Side::Rear},
                       {H, 47, 13.8, 27, 2, -1, Side::Rear},
                       {V, 3, 15, 47, -1, 0, Side::Left},
                       {V, 13.8, 15, 27.8, 0, 1, std::nullopt},
                       {V, 13.8, 27.8, 47, 0, 2, std::nullopt},
                       {V, 27, 15, 27.8, 1, -1, Side::Right},
                       {V, 27, 27.8, 47, 2, -1, Side::Right},
                   },
                   ft, 1e-9);
        checkWallOrder(plan);
        checkWallTotals(plan, design.footprint, 1e-12);

        double exterior = 0.0;
        int exteriorCount = 0;
        for (const WallSegment& w : plan.walls) {
            if (w.exterior()) {
                exterior += w.length();
                ++exteriorCount;
            }
        }
        CHECK(exteriorCount == 7);
        CHECK(near(fromMeters(exterior, ft), 112.0, 1e-9));

        REQUIRE(plan.openings.size() == 3);
        CHECK(plan.openings[0].issue == PlacementIssue::None);
        CHECK(plan.openings[0].wall == 0);
        CHECK(near(fromMeters(plan.openings[0].from, ft), 5.4, 1e-9));
        CHECK(near(fromMeters(plan.openings[0].to, ft), 11.4, 1e-9));
        CHECK(plan.openings[1].issue == PlacementIssue::None);
        CHECK(plan.openings[1].wall == 6);
        CHECK(
            near(fromMeters(0.5 * (plan.openings[1].from + plan.openings[1].to), ft), 21.4, 1e-9));
        CHECK(plan.openings[2].issue == PlacementIssue::None);
        CHECK(plan.openings[2].wall == 1);
        CHECK(near(fromMeters(plan.openings[2].from, ft), 18.9, 1e-9));
        CHECK(near(fromMeters(plan.openings[2].to, ft), 21.9, 1e-9));
    }

    TEST_CASE("lines that differ only by rounding are one line, with no sliver walls")
    {
        const Design design = metersDesign(Rect{0.0, 0.0, 8.0, 10.0}, crossBranchLayout());
        const RealizedPlan plan = realize(design);
        REQUIRE(plan.rooms.size() == 5);
        const double a1Top = plan.rooms[0].rect.y1;
        const double b1Top = plan.rooms[2].rect.y1;
        CHECK(a1Top == 1.2);
        CHECK(b1Top != a1Top);
        CHECK(near(b1Top, a1Top, 1e-12));

        checkWalls(plan,
                   {
                       {H, 0, 0, 4, -1, 0, Side::Front},
                       {H, 0, 4, 8, -1, 2, Side::Front},
                       {H, 1.2, 0, 4, 0, 1, std::nullopt},
                       {H, 1.2, 4, 8, 2, 3, std::nullopt},
                       {H, 1.5, 4, 8, 3, 4, std::nullopt},
                       {H, 10, 0, 4, 1, -1, Side::Rear},
                       {H, 10, 4, 8, 4, -1, Side::Rear},
                       {V, 0, 0, 1.2, -1, 0, Side::Left},
                       {V, 0, 1.2, 10, -1, 1, Side::Left},
                       {V, 4, 0, 1.2, 0, 2, std::nullopt},
                       {V, 4, 1.2, 1.5, 1, 3, std::nullopt},
                       {V, 4, 1.5, 10, 1, 4, std::nullopt},
                       {V, 8, 0, 1.2, 2, -1, Side::Right},
                       {V, 8, 1.2, 1.5, 3, -1, Side::Right},
                       {V, 8, 1.5, 10, 4, -1, Side::Right},
                   },
                   LengthUnit::Meters, 1e-12);
        CHECK(plan.walls[2].at == plan.walls[3].at);
        checkWallOrder(plan);
        checkWallTotals(plan, design.footprint, 1e-12);
    }

    TEST_CASE("a three-level nested tree in meters realizes exactly")
    {
        const Design design =
            metersDesign(Rect{0.0, 0.0, 8.0, 8.0},
                         {Split{SplitAxis::Y, 0.5, 1, 6}, Split{SplitAxis::X, 0.25, 2, 3},
                          Room{"r1", RoomType::Bathroom}, Split{SplitAxis::Y, 0.5, 4, 5},
                          Room{"r2a", RoomType::Bedroom}, Room{"r2b", RoomType::Office},
                          Room{"r3", RoomType::Living}});
        const RealizedPlan plan = realize(design);
        REQUIRE(plan.rooms.size() == 4);
        CHECK(plan.rooms[0].id == "r1");
        CHECK(plan.rooms[0].path == "/layout/a/a");
        CHECK(plan.rooms[1].path == "/layout/a/b/a");
        CHECK(plan.rooms[2].path == "/layout/a/b/b");
        CHECK(plan.rooms[3].path == "/layout/b");
        checkRect(plan.rooms[0].rect, 0, 0, 2, 4, LengthUnit::Meters, 0.0);
        checkRect(plan.rooms[1].rect, 2, 0, 8, 2, LengthUnit::Meters, 0.0);
        checkRect(plan.rooms[2].rect, 2, 2, 8, 4, LengthUnit::Meters, 0.0);
        checkRect(plan.rooms[3].rect, 0, 4, 8, 8, LengthUnit::Meters, 0.0);
        checkWallOrder(plan);
        checkWallTotals(plan, design.footprint, 0.0);
        CHECK(plan.walls.size() == 13);
    }

    TEST_CASE("opening placement records each issue instead of failing")
    {
        Design design = loadDesign("appendix_a.json");
        design.openings = {
            window("ghost", Side::Front, 0.5, 1.0),
            window("living", Side::Right, 0.5, 1.0),
            window("living", Side::Front, 0.95, toMeters(6, LengthUnit::Feet)),
            door("living", "entry"),
            door("entry", "nobody"),
            window("living", Side::Left, 0.5, 1.0),
        };
        const RealizedPlan plan = realize(design);
        REQUIRE(plan.openings.size() == 6);
        CHECK(plan.openings[0].issue == PlacementIssue::UnknownRoom);
        CHECK(plan.openings[0].wall == -1);
        CHECK(plan.openings[1].issue == PlacementIssue::NotOnExterior);
        CHECK(plan.openings[2].issue == PlacementIssue::OutOfRange);
        CHECK(plan.openings[2].wall == 0);
        CHECK(near(fromMeters(plan.openings[2].to, LengthUnit::Feet), 16.26, 1e-9));
        CHECK(plan.openings[3].issue == PlacementIssue::None);
        CHECK(plan.openings[3].wall == 6);
        CHECK(plan.openings[4].issue == PlacementIssue::UnknownRoom);
        CHECK(plan.openings[5].issue == PlacementIssue::None);
        CHECK(plan.openings[5].wall == 5);

        Design cross = metersDesign(Rect{0.0, 0.0, 8.0, 10.0}, crossBranchLayout());
        cross.openings = {door("a1", "b2"), door("a2", "b2"), window("b2", Side::Left, 0.5, 0.2)};
        const RealizedPlan crossPlan = realize(cross);
        CHECK(crossPlan.openings[0].issue == PlacementIssue::NoSharedWall);
        CHECK(crossPlan.openings[1].issue == PlacementIssue::OutOfRange);
        CHECK(crossPlan.openings[1].wall == 10);
        CHECK(crossPlan.openings[2].issue == PlacementIssue::NotOnExterior);
    }

    TEST_CASE("a broken hand-built tree is an engine bug and throws")
    {
        CHECK_THROWS_AS(realize(metersDesign(Rect{0, 0, 1, 1}, {})), std::logic_error);
        CHECK_THROWS_AS(realize(metersDesign(Rect{0, 0, 1, 1}, {Split{SplitAxis::X, 0.5, 1, 7},
                                                                Room{"a", RoomType::Hall}})),
                        std::logic_error);
        CHECK_THROWS_AS(realize(metersDesign(Rect{0, 0, 1, 1}, {Split{SplitAxis::X, 0.5, 1, 1},
                                                                Room{"a", RoomType::Hall}})),
                        std::logic_error);
        CHECK_THROWS_AS(realize(metersDesign(Rect{0, 0, 1, 1}, {Split{SplitAxis::X, 0.5, 0, 0}})),
                        std::logic_error);
    }

    TEST_CASE("toJson reports the plan in the input units")
    {
        Design design = loadDesign("appendix_a.json");
        design.openings.push_back(window("living", Side::Right, 0.5, 1.0));
        const json out = toJson(realize(design), design);
        CAPTURE(out.dump());

        CHECK(out.at("units") == "ft");
        CHECK(out.at("footprint") == json{{"x", 3}, {"y", 15}, {"w", 24}, {"d", 32}});
        REQUIRE(out.at("rooms").size() == 3);
        CHECK(out.at("rooms")[0] ==
              json::parse(R"({"id":"living","type":"living","path":"/layout/a",
            "x":3,"y":15,"w":10.8,"d":32,"area":345.6})"));
        CHECK(out.at("rooms")[1].at("area") == 168.96);
        CHECK(out.at("rooms")[2].at("area") == 253.44);

        REQUIRE(out.at("walls").size() == 10);
        CHECK(out.at("walls")[0] == json::parse(R"({"x0":3,"y0":15,"x1":13.8,"y1":15,
            "exterior":true,"side":"front","rooms":["living"]})"));
        CHECK(out.at("walls")[2] == json::parse(R"({"x0":13.8,"y0":27.8,"x1":27,"y1":27.8,
            "exterior":false,"side":null,"rooms":["entry","bed1"]})"));
        CHECK(out.at("walls")[6] == json::parse(R"({"x0":13.8,"y0":15,"x1":13.8,"y1":27.8,
            "exterior":false,"side":null,"rooms":["living","entry"]})"));

        REQUIRE(out.at("openings").size() == 4);
        CHECK(out.at("openings")[0] == json::parse(R"({"id":"w1","kind":"window","placed":true,
            "wall":0,"x0":5.4,"y0":15,"x1":11.4,"y1":15})"));
        CHECK(out.at("openings")[1] == json::parse(R"({"id":"d1","kind":"door","placed":true,
            "wall":6,"x0":13.8,"y0":19.9,"x1":13.8,"y1":22.9})"));
        CHECK(out.at("openings")[3] == json::parse(R"({"id":"w","kind":"window","placed":false,
            "wall":null,"x0":null,"y0":null,"x1":null,"y1":null})"));
    }
}

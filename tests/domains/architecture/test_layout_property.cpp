#include "domains/architecture/DesignIO.h"
#include "domains/architecture/Realize.h"
#include "domains/architecture/Rules.h"

#include <doctest/doctest.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

using namespace morphogen::architecture;
using nlohmann::json;

namespace {

constexpr int kTrees = 1000;
constexpr std::uint32_t kSeed = 4;

std::uint32_t below(std::mt19937& rng, std::uint32_t n)
{
    return rng() % n;
}

json randomNode(std::mt19937& rng, int rooms, int& nextId)
{
    if (rooms == 1) {
        const auto type =
            static_cast<RoomType>(below(rng, static_cast<std::uint32_t>(kRoomTypeCount)));
        return {{"id", "r" + std::to_string(nextId++)}, {"type", spelling(type)}};
    }
    const int inA = 1 + static_cast<int>(below(rng, static_cast<std::uint32_t>(rooms - 1)));
    const char* axis = below(rng, 2) == 0 ? "x" : "y";
    const double ratio = static_cast<double>(50 + below(rng, 901)) / 1000.0;
    json a = randomNode(rng, inA, nextId);
    json b = randomNode(rng, rooms - inA, nextId);
    return {{"split", axis}, {"ratio", ratio}, {"a", std::move(a)}, {"b", std::move(b)}};
}

json randomDesign(std::mt19937& rng, int rooms)
{
    const std::uint32_t wCm = 500 + below(rng, 2501);
    const std::uint32_t dCm = 500 + below(rng, 2501);
    int nextId = 0;
    json layout = randomNode(rng, rooms, nextId);
    return {
        {"schema_version", 1},
        {"domain", "architecture"},
        {"units", "m"},
        {"site",
         {{"lot", {{"w", (wCm + 200) / 100.0}, {"d", (dCm + 400) / 100.0}}},
          {"setbacks", {{"front", 2}, {"rear", 2}, {"left", 1}, {"right", 1}}},
          {"north_deg", 0},
          {"latitude_deg", 43.7}}},
        {"footprint", {{"x", 1}, {"y", 2}, {"w", wCm / 100.0}, {"d", dCm / 100.0}}},
        {"ceiling_height", 2.7},
        {"layout", std::move(layout)},
        {"openings", json::array()},
        {"entry", "d0"},
    };
}

bool touchesLine(const Rect& r, const WallSegment& w, bool roomAbove)
{
    const double t = kGeometryTolerance;
    if (w.orientation == Orientation::Horizontal) {
        const double edge = roomAbove ? r.y0 : r.y1;
        return std::abs(edge - w.at) <= t && r.x0 - t <= w.from && w.to <= r.x1 + t;
    }
    const double edge = roomAbove ? r.x0 : r.x1;
    return std::abs(edge - w.at) <= t && r.y0 - t <= w.from && w.to <= r.y1 + t;
}

}

TEST_SUITE("gate_p4")
{
    TEST_CASE("property: 1000 random trees tile the footprint, and their walls add up")
    {
        std::mt19937 rng(kSeed);
        std::size_t totalRooms = 0;
        std::size_t totalWalls = 0;
        double worstArea = 0.0;
        double worstOverlapShare = 0.0;
        double worstExterior = 0.0;
        double worstPerimeter = 0.0;
        for (int tree = 0; tree < kTrees; ++tree) {
            const int rooms = 1 + static_cast<int>(below(rng, 20));
            const json document = randomDesign(rng, rooms);
            CAPTURE(tree);
            CAPTURE(document.dump());

            const ParsedDesign parsed = parseDesign(document);
            REQUIRE(parsed.errors.empty());
            REQUIRE(parsed.design.has_value());
            const Design& design = *parsed.design;
            const RealizedPlan plan = realize(design);
            REQUIRE(plan.rooms.size() == static_cast<std::size_t>(rooms));
            totalRooms += plan.rooms.size();
            totalWalls += plan.walls.size();

            const Rect& f = design.footprint;
            const double footprintArea = f.area();
            double areaSum = 0.0;
            double worstOverlap = 0.0;
            bool inside = true;
            for (std::size_t i = 0; i < plan.rooms.size(); ++i) {
                const Rect& a = plan.rooms[i].rect;
                areaSum += a.area();
                inside = inside && a.x0 >= f.x0 && a.y0 >= f.y0 && a.x1 <= f.x1 && a.y1 <= f.y1 &&
                         a.x0 < a.x1 && a.y0 < a.y1;
                for (std::size_t j = i + 1; j < plan.rooms.size(); ++j) {
                    const Rect& b = plan.rooms[j].rect;
                    const double ox = std::min(a.x1, b.x1) - std::max(a.x0, b.x0);
                    const double oy = std::min(a.y1, b.y1) - std::max(a.y0, b.y0);
                    if (ox > 0.0 && oy > 0.0) {
                        worstOverlap = std::max(worstOverlap, ox * oy);
                    }
                }
            }
            CHECK(std::abs(areaSum - footprintArea) <= 1e-12 * footprintArea);
            CHECK(worstOverlap <= 1e-12 * footprintArea);
            worstArea = std::max(worstArea, std::abs(areaSum - footprintArea) / footprintArea);
            worstOverlapShare = std::max(worstOverlapShare, worstOverlap / footprintArea);
            CHECK(inside);

            const double perimeter = 2.0 * (f.width() + f.depth());
            double exterior = 0.0;
            std::vector<double> bordered(plan.rooms.size(), 0.0);
            bool wallsTouch = true;
            for (const WallSegment& w : plan.walls) {
                wallsTouch = wallsTouch && w.from < w.to && (w.low != -1 || w.high != -1);
                if (w.exterior()) {
                    exterior += w.length();
                }
                if (w.low != -1) {
                    const auto low = static_cast<std::size_t>(w.low);
                    bordered[low] += w.length();
                    wallsTouch = wallsTouch && touchesLine(plan.rooms[low].rect, w, false);
                }
                if (w.high != -1) {
                    const auto high = static_cast<std::size_t>(w.high);
                    bordered[high] += w.length();
                    wallsTouch = wallsTouch && touchesLine(plan.rooms[high].rect, w, true);
                }
            }
            CHECK(std::abs(exterior - perimeter) <= 1e-12 * perimeter);
            worstExterior = std::max(worstExterior, std::abs(exterior - perimeter) / perimeter);
            CHECK(wallsTouch);
            double worstPerimeterError = 0.0;
            for (std::size_t n = 0; n < plan.rooms.size(); ++n) {
                const Rect& r = plan.rooms[n].rect;
                const double roomPerimeter = 2.0 * (r.width() + r.depth());
                worstPerimeterError = std::max(
                    worstPerimeterError, std::abs(bordered[n] - roomPerimeter) / roomPerimeter);
            }
            CHECK(worstPerimeterError <= 1e-12);
            worstPerimeter = std::max(worstPerimeter, worstPerimeterError);

            const json written = toJson(design);
            const ParsedDesign reread = parseDesign(written);
            REQUIRE(reread.errors.empty());
            REQUIRE(reread.design.has_value());
            CHECK(toJson(*reread.design) == written);
            const RealizedPlan replan = realize(*reread.design);
            REQUIRE(replan.rooms.size() == plan.rooms.size());
            bool sameRooms = true;
            for (std::size_t n = 0; n < plan.rooms.size(); ++n) {
                const Rect& a = plan.rooms[n].rect;
                const Rect& b = replan.rooms[n].rect;
                sameRooms = sameRooms && plan.rooms[n].id == replan.rooms[n].id && a.x0 == b.x0 &&
                            a.y0 == b.y0 && a.x1 == b.x1 && a.y1 == b.y1;
            }
            CHECK(sameRooms);
        }
        MESSAGE("realized " << kTrees << " trees: " << totalRooms << " rooms, " << totalWalls
                            << " walls; worst relative errors: area " << worstArea << ", overlap "
                            << worstOverlapShare << ", exterior " << worstExterior
                            << ", room perimeter " << worstPerimeter);
    }
}

#include "domains/architecture/DesignIO.h"
#include "domains/architecture/PlanMetrics.h"
#include "domains/architecture/Realize.h"

#include <doctest/doctest.h>

#include <nlohmann/json.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <variant>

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

Metrics geometryMetrics(const Design& design)
{
    Metrics metrics;
    addGeometryMetrics(metrics, design, realize(design));
    return metrics;
}

void checkExact(const Metrics& metrics, const std::string& name, double value,
                const std::string& unit)
{
    CAPTURE(name);
    const MetricValue* found = metrics.find(name);
    REQUIRE(found != nullptr);
    CHECK(found->value == value);
    CHECK(found->unit == unit);
}

void checkNear(const Metrics& metrics, const std::string& name, double value,
               const std::string& unit, double tolerance)
{
    CAPTURE(name);
    const MetricValue* found = metrics.find(name);
    REQUIRE(found != nullptr);
    CHECK(std::abs(found->value - value) <= tolerance);
    CHECK(found->unit == unit);
}

void checkRatio(const Metrics& metrics, const std::string& name, double value)
{
    checkNear(metrics, name, value, "1", 1e-12 * std::abs(value));
}

constexpr double kRoundedTolerance = 5e-7;

}

TEST_SUITE("gate_p5")
{
    TEST_CASE("P5.1 geometry metrics of four_rooms_m are exact")
    {
        const Metrics m = geometryMetrics(loadDesign("four_rooms_m.json"));

        checkExact(m, "total_area", 80.0, "m2");
        checkExact(m, "lot_coverage", 80.0 / 192.0, "1");
        checkExact(m, "geometry.min_room_dim", 3.0, "m");
        checkExact(m, "geometry.window_area", 3.96, "m2");

        checkExact(m, "rooms.entry.area", 12.0, "m2");
        checkExact(m, "rooms.living.area", 28.0, "m2");
        checkExact(m, "rooms.kitchen.area", 12.0, "m2");
        checkExact(m, "rooms.bed1.area", 28.0, "m2");

        checkExact(m, "rooms.entry.aspect", 4.0 / 3.0, "1");
        checkExact(m, "rooms.living.aspect", 1.75, "1");
        checkExact(m, "rooms.kitchen.aspect", 4.0 / 3.0, "1");
        checkExact(m, "rooms.bed1.aspect", 1.75, "1");

        checkRatio(m, "rooms.living.glazing_ratio", 1.8 * 1.2 / 28.0);
        checkRatio(m, "rooms.bed1.glazing_ratio", 1.5 * 1.2 / 28.0);
        checkExact(m, "rooms.entry.glazing_ratio", 0.0, "1");
        checkExact(m, "rooms.kitchen.glazing_ratio", 0.0, "1");

        checkExact(m, "count.entry", 1.0, "count");
        checkExact(m, "count.living", 1.0, "count");
        checkExact(m, "count.kitchen", 1.0, "count");
        checkExact(m, "count.bedroom", 1.0, "count");
        checkExact(m, "count.bathroom", 0.0, "count");
        checkExact(m, "count.dining", 0.0, "count");
    }

    TEST_CASE("P5.1 geometry metrics of six_rooms_ft are in feet")
    {
        const Metrics m = geometryMetrics(loadDesign("six_rooms_ft.json"));

        checkNear(m, "total_area", 1200.0, "ft2", kRoundedTolerance);
        checkRatio(m, "lot_coverage", 1200.0 / 3500.0);
        checkNear(m, "geometry.min_room_dim", 8.0, "ft", kRoundedTolerance);
        checkNear(m, "geometry.window_area", 64.0, "ft2", kRoundedTolerance);

        checkNear(m, "rooms.entry.area", 120.0, "ft2", kRoundedTolerance);
        checkNear(m, "rooms.living.area", 216.0, "ft2", kRoundedTolerance);
        checkNear(m, "rooms.kitchen.area", 144.0, "ft2", kRoundedTolerance);
        checkNear(m, "rooms.bed1.area", 360.0, "ft2", kRoundedTolerance);
        checkNear(m, "rooms.bath.area", 144.0, "ft2", kRoundedTolerance);
        checkNear(m, "rooms.bed2.area", 216.0, "ft2", kRoundedTolerance);

        checkRatio(m, "rooms.entry.aspect", 1.2);
        checkRatio(m, "rooms.living.aspect", 1.5);
        checkRatio(m, "rooms.kitchen.aspect", 1.0);
        checkRatio(m, "rooms.bed1.aspect", 20.0 / 18.0);
        checkRatio(m, "rooms.bath.aspect", 2.25);
        checkRatio(m, "rooms.bed2.aspect", 1.5);

        checkRatio(m, "rooms.living.glazing_ratio", 24.0 / 216.0);
        checkRatio(m, "rooms.bed1.glazing_ratio", 20.0 / 360.0);
        checkRatio(m, "rooms.bed2.glazing_ratio", 20.0 / 216.0);
        checkExact(m, "rooms.bath.glazing_ratio", 0.0, "1");

        checkExact(m, "count.bedroom", 2.0, "count");
        checkExact(m, "count.bathroom", 1.0, "count");
        checkExact(m, "count.office", 0.0, "count");
    }

    TEST_CASE("P5.1 geometry metrics of the Appendix A design")
    {
        const Metrics m = geometryMetrics(loadDesign("appendix_a.json"));

        checkNear(m, "total_area", 768.0, "ft2", kRoundedTolerance);
        checkRatio(m, "lot_coverage", 768.0 / 1800.0);
        checkNear(m, "geometry.min_room_dim", 10.8, "ft", kRoundedTolerance);
        checkNear(m, "rooms.living.area", 345.6, "ft2", kRoundedTolerance);
        checkNear(m, "rooms.entry.area", 168.96, "ft2", kRoundedTolerance);
        checkNear(m, "rooms.bed1.area", 253.44, "ft2", kRoundedTolerance);
        checkRatio(m, "rooms.living.aspect", 32.0 / 10.8);
        checkRatio(m, "rooms.entry.aspect", 13.2 / 12.8);
        checkRatio(m, "rooms.bed1.aspect", 19.2 / 13.2);
        checkRatio(m, "rooms.living.glazing_ratio", 27.0 / 345.6);
        checkNear(m, "geometry.window_area", 27.0, "ft2", kRoundedTolerance);
    }

    TEST_CASE("P5.1 every room type is counted and every name and unit is well formed")
    {
        const Metrics m = geometryMetrics(loadDesign("six_rooms_ft.json"));
        for (std::size_t t = 0; t < kRoomTypeCount; ++t) {
            const std::string name = std::string("count.") + spelling(static_cast<RoomType>(t));
            CAPTURE(name);
            CHECK(m.has(name));
        }
        const std::set<std::string> units = {"ft", "ft2", "m", "m2", "1", "count"};
        for (const auto& [name, value] : m) {
            CAPTURE(name);
            CHECK(isValidMetricName(name));
            CHECK(units.count(value.unit) == 1);
        }
        CHECK(m.size() == 4 + 3 * 6 + kRoomTypeCount);
    }

    TEST_CASE("P5.1 a duplicated room id gets no per-room metrics and does not throw")
    {
        Design design = loadDesign("four_rooms_m.json");
        for (LayoutNode& node : design.layout) {
            if (Room* room = std::get_if<Room>(&node); room != nullptr && room->id == "kitchen") {
                room->id = "entry";
            }
        }
        Metrics m;
        CHECK_NOTHROW(addGeometryMetrics(m, design, realize(design)));
        CHECK_FALSE(m.has("rooms.entry.area"));
        CHECK_FALSE(m.has("rooms.entry.aspect"));
        CHECK(m.has("rooms.living.area"));
        checkExact(m, "total_area", 80.0, "m2");
        checkExact(m, "count.entry", 1.0, "count");
        checkExact(m, "count.kitchen", 1.0, "count");
    }
}

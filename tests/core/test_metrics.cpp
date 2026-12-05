#include "core/Metrics.h"

#include <doctest/doctest.h>

#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using morphogen::isValidMetricName;
using morphogen::Metrics;
using morphogen::MetricValue;

TEST_SUITE("gate_p3")
{
    TEST_CASE("metric names are lowercase parts of letters, digits and '_' joined by single dots")
    {
        CHECK(isValidMetricName("a"));
        CHECK(isValidMetricName("total_area"));
        CHECK(isValidMetricName("count.bedroom"));
        CHECK(isValidMetricName("rooms.living.sun_hours.dec21"));
        CHECK(isValidMetricName("x_1.y2"));
        CHECK(isValidMetricName("_.0"));

        CHECK_FALSE(isValidMetricName(""));
        CHECK_FALSE(isValidMetricName("."));
        CHECK_FALSE(isValidMetricName(".a"));
        CHECK_FALSE(isValidMetricName("a."));
        CHECK_FALSE(isValidMetricName("a..b"));
        CHECK_FALSE(isValidMetricName("A"));
        CHECK_FALSE(isValidMetricName("total_Area"));
        CHECK_FALSE(isValidMetricName("a b"));
        CHECK_FALSE(isValidMetricName("a-b"));
        CHECK_FALSE(isValidMetricName("a/b"));
        CHECK_FALSE(isValidMetricName("\xC3\xA4"));
    }

    TEST_CASE("add stores value and unit, and find returns them or nullptr")
    {
        Metrics m;
        CHECK(m.empty());
        m.add("total_area", 1250.0, "ft2");
        m.add("count.bedroom", 2.0, "count");
        CHECK(m.size() == 2);
        CHECK_FALSE(m.empty());
        CHECK(m.has("total_area"));
        CHECK_FALSE(m.has("total"));

        const MetricValue* area = m.find("total_area");
        REQUIRE(area != nullptr);
        CHECK(area->value == 1250.0);
        CHECK(area->unit == "ft2");
        CHECK(m.find("count.bedrooms") == nullptr);
    }

    TEST_CASE("add rejects bad names, non-finite values, empty units and duplicates")
    {
        Metrics m;
        CHECK_THROWS_AS(m.add("Total", 1.0, "1"), std::invalid_argument);
        CHECK_THROWS_AS(m.add("a..b", 1.0, "1"), std::invalid_argument);
        CHECK_THROWS_AS(m.add("x", std::numeric_limits<double>::quiet_NaN(), "1"),
                        std::invalid_argument);
        CHECK_THROWS_AS(m.add("x", std::numeric_limits<double>::infinity(), "1"),
                        std::invalid_argument);
        CHECK_THROWS_AS(m.add("x", -std::numeric_limits<double>::infinity(), "1"),
                        std::invalid_argument);
        CHECK_THROWS_AS(m.add("x", 1.0, ""), std::invalid_argument);
        CHECK(m.empty());

        m.add("x", 1.0, "1");
        CHECK_THROWS_AS(m.add("x", 2.0, "1"), std::logic_error);
        REQUIRE(m.find("x") != nullptr);
        CHECK(m.find("x")->value == 1.0);
        CHECK(m.size() == 1);
    }

    TEST_CASE("names, iteration and JSON come out sorted by name whatever the insertion order")
    {
        Metrics m;
        m.add("rooms.living.area", 30.0, "m2");
        m.add("count.bedroom", 2.0, "count");
        m.add("total_area", 110.5, "m2");
        m.add("rooms.bed1.area", 12.25, "m2");

        const std::vector<std::string> expected = {"count.bedroom", "rooms.bed1.area",
                                                   "rooms.living.area", "total_area"};
        CHECK(m.names() == expected);

        std::vector<std::string> iterated;
        for (const auto& entry : m) {
            iterated.push_back(entry.first);
        }
        CHECK(iterated == expected);

        CHECK(morphogen::toJson(m).dump() == R"({"count.bedroom":{"unit":"count","value":2.0},)"
                                             R"("rooms.bed1.area":{"unit":"m2","value":12.25},)"
                                             R"("rooms.living.area":{"unit":"m2","value":30.0},)"
                                             R"("total_area":{"unit":"m2","value":110.5}})");
        CHECK(morphogen::toJson(Metrics()).dump() == "{}");
    }
}

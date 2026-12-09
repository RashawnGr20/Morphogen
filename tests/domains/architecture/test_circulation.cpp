#include "domains/architecture/Circulation.h"
#include "domains/architecture/DesignIO.h"
#include "domains/architecture/PlanMetrics.h"
#include "domains/architecture/Realize.h"
#include "domains/architecture/Validate.h"

#include <doctest/doctest.h>

#include <nlohmann/json.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>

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

Metrics circulationMetrics(const Design& design)
{
    Metrics metrics;
    addCirculationMetrics(metrics, design, realize(design));
    return metrics;
}

void checkLength(const Metrics& metrics, const std::string& name, double value,
                 const std::string& unit)
{
    CAPTURE(name);
    const MetricValue* found = metrics.find(name);
    REQUIRE(found != nullptr);
    CHECK(std::abs(found->value - value) <= 1e-12 * std::abs(value));
    CHECK(found->unit == unit);
}

void checkRounded(const Metrics& metrics, const std::string& name, double value,
                  const std::string& unit)
{
    CAPTURE(name);
    const MetricValue* found = metrics.find(name);
    REQUIRE(found != nullptr);
    CHECK(std::abs(found->value - value) <= 5e-7);
    CHECK(found->unit == unit);
}

void connect(CirculationGraph& graph, int a, int b, double length)
{
    graph.edges[static_cast<std::size_t>(a)].push_back({b, length});
    graph.edges[static_cast<std::size_t>(b)].push_back({a, length});
}

}

TEST_SUITE("gate_p5")
{
    TEST_CASE("P5.2 Dijkstra on a hand-built graph")
    {
        CirculationGraph graph;
        graph.points.resize(5);
        graph.edges.resize(5);
        connect(graph, 0, 1, 10.0);
        connect(graph, 0, 2, 1.0);
        connect(graph, 2, 3, 1.0);
        connect(graph, 3, 1, 1.0);

        const std::vector<double> dist = shortestDistances(graph, 0);
        REQUIRE(dist.size() == 5);
        CHECK(dist[0] == 0.0);
        CHECK(dist[1] == 3.0);
        CHECK(dist[2] == 1.0);
        CHECK(dist[3] == 2.0);
        CHECK(dist[4] == std::numeric_limits<double>::infinity());

        CHECK_THROWS_AS(shortestDistances(graph, -1), std::invalid_argument);
        CHECK_THROWS_AS(shortestDistances(graph, 5), std::invalid_argument);
    }

    TEST_CASE("P5.2 the graph of four_rooms_m has room centers, then door midpoints")
    {
        const Design design = loadDesign("four_rooms_m.json");
        const CirculationGraph graph = buildCirculationGraph(design, realize(design));
        REQUIRE(graph.roomCount == 4);
        REQUIRE(graph.points.size() == 8);
        CHECK(graph.points[0].x == 4.0);
        CHECK(graph.points[0].y == 4.5);
        CHECK(graph.points[3].x == 8.0);
        CHECK(graph.points[3].y == 9.5);
        CHECK(graph.entryNode == 4);
        CHECK(graph.points[4].x == 4.0);
        CHECK(graph.points[4].y == 3.0);
        CHECK(graph.points[6].x == 6.0);
        CHECK(graph.points[6].y == 4.5);
        CHECK(graph.edges[4].size() == 3);
    }

    TEST_CASE("P5.2 entry distances of four_rooms_m go through doors, not walls")
    {
        const Metrics m = circulationMetrics(loadDesign("four_rooms_m.json"));
        checkLength(m, "reachable_from_entry", 1.0, "1");
        checkLength(m, "circulation.entry_to.entry", 1.5, "m");
        checkLength(m, "circulation.entry_to.living", 6.5, "m");
        checkLength(m, "circulation.entry_to.kitchen", 4.5, "m");
        checkRounded(m, "circulation.entry_to.bed1", 5.0 + std::sqrt(16.25), "m");
        CHECK(m.find("circulation.entry_to.bed1")->value > std::hypot(8.0 - 4.0, 9.5 - 3.0));
        CHECK_FALSE(m.has("circulation.kitchen_to_dining"));
        CHECK_FALSE(m.has("circulation.bed_to_bath.bed1"));
    }

    TEST_CASE("P5.2 circulation_m: kitchen to dining and each bedroom to its nearest bathroom")
    {
        const Design design = loadDesign("circulation_m.json");
        CHECK(validate(design, realize(design)).empty());
        const Metrics m = circulationMetrics(design);

        const double s2 = std::sqrt(2.0);
        const double s13 = std::sqrt(13.0);
        const double s2425 = std::sqrt(24.25);
        checkLength(m, "reachable_from_entry", 1.0, "1");
        checkRounded(m, "circulation.entry_to.entry", 2.0, "m");
        checkRounded(m, "circulation.entry_to.kitchen", 2.0 * s2 + 3.0, "m");
        checkRounded(m, "circulation.entry_to.dining", 2.0 * s2 + 9.0, "m");
        checkRounded(m, "circulation.entry_to.bath1", 6.0, "m");
        checkRounded(m, "circulation.entry_to.bed1", 2.0 * s2 + s13 + 2.0, "m");
        checkRounded(m, "circulation.entry_to.bath2", 2.0 * s2 + 2.0 * s13 + 1.5, "m");
        checkRounded(m, "circulation.entry_to.bed2", 2.0 * s2 + 8.0 + s2425, "m");
        checkRounded(m, "circulation.kitchen_to_dining", 6.0, "m");
        checkRounded(m, "circulation.bed_to_bath.bed1", 4.5, "m");
        checkRounded(m, "circulation.bed_to_bath.bed2", 3.5 + s2425 + 2.0 * s13, "m");
    }

    TEST_CASE("P5.2 a room with no door is unreachable and has no distance")
    {
        const Metrics unreachable = circulationMetrics(loadDesign("appendix_a.json"));
        checkLength(unreachable, "reachable_from_entry", 0.0, "1");
        CHECK(unreachable.has("circulation.entry_to.living"));
        CHECK(unreachable.has("circulation.entry_to.entry"));
        CHECK_FALSE(unreachable.has("circulation.entry_to.bed1"));

        const Metrics connected = circulationMetrics(loadDesign("appendix_a_connected.json"));
        checkLength(connected, "reachable_from_entry", 1.0, "1");
        CHECK(connected.has("circulation.entry_to.bed1"));
    }

    TEST_CASE("P5.2 no entry door means nothing is reachable from the entry")
    {
        Design design = loadDesign("four_rooms_m.json");
        design.entry = "d1";
        const Metrics m = circulationMetrics(design);
        checkLength(m, "reachable_from_entry", 0.0, "1");
        CHECK_FALSE(m.has("circulation.entry_to.entry"));
        CHECK_FALSE(m.has("circulation.entry_to.living"));
    }

    TEST_CASE("P5.2 a door that is not placed is not a connection")
    {
        Design design = loadDesign("four_rooms_m.json");
        for (Opening& opening : design.openings) {
            if (opening.id == "d3") {
                opening.pos = 0.99;
            }
        }
        const RealizedPlan plan = realize(design);
        Metrics m;
        addCirculationMetrics(m, design, plan);
        checkLength(m, "reachable_from_entry", 0.0, "1");
        CHECK_FALSE(m.has("circulation.entry_to.bed1"));
        CHECK(m.has("circulation.entry_to.living"));
    }

    TEST_CASE("P5.2 distances in a feet design are in feet")
    {
        const Metrics m = circulationMetrics(loadDesign("six_rooms_ft.json"));
        const MetricValue* toEntry = m.find("circulation.entry_to.entry");
        REQUIRE(toEntry != nullptr);
        CHECK(toEntry->unit == "ft");
        CHECK(std::abs(toEntry->value - 6.0) <= 5e-7);
        checkLength(m, "reachable_from_entry", 1.0, "1");
    }
}

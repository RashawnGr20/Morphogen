#include "domains/architecture/Cost.h"
#include "domains/architecture/DesignIO.h"
#include "domains/architecture/PlanMetrics.h"
#include "domains/architecture/Realize.h"

#include <doctest/doctest.h>

#include <nlohmann/json.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <variant>

using namespace morphogen;
using namespace morphogen::architecture;
using nlohmann::json;

namespace {

std::filesystem::path dataPath(const char* name)
{
    return std::filesystem::path(MORPHOGEN_TEST_DATA_DIR) / "architecture" / name;
}

json loadJson(const char* name)
{
    std::ifstream in(dataPath(name));
    REQUIRE_MESSAGE(in.good(), "missing test data file " << dataPath(name).string());
    return json::parse(in);
}

Design loadDesign(const char* name)
{
    const ParsedDesign parsed = parseDesign(loadJson(name));
    REQUIRE(parsed.errors.empty());
    REQUIRE(parsed.design.has_value());
    return *parsed.design;
}

void setRoomType(Design& design, const std::string& id, RoomType type)
{
    for (LayoutNode& node : design.layout) {
        if (Room* room = std::get_if<Room>(&node); room != nullptr && room->id == id) {
            room->type = type;
        }
    }
}

json placeholderFile()
{
    return loadJson("cost_placeholder.json");
}

void checkSingleError(const json& document, const std::string& code, const std::string& path)
{
    const ParsedCostModel parsed = parseCostModel(document);
    CHECK_FALSE(parsed.model.has_value());
    REQUIRE(parsed.errors.size() == 1);
    CHECK(parsed.errors[0].code == code);
    REQUIRE(parsed.errors[0].path.has_value());
    CHECK(*parsed.errors[0].path == path);
    CHECK_FALSE(parsed.errors[0].hint.empty());
}

}

TEST_SUITE("gate_p5")
{
    TEST_CASE("P5.3 the sample cost file equals the built-in placeholder model")
    {
        const ParsedCostModel parsed = parseCostModel(placeholderFile());
        REQUIRE(parsed.errors.empty());
        REQUIRE(parsed.model.has_value());
        const CostModel builtIn = placeholderCostModel();
        CHECK(parsed.model->areaRatePerM2 == builtIn.areaRatePerM2);
        CHECK(parsed.model->wetWallRatePerM == builtIn.wetWallRatePerM);
        CHECK(parsed.model->windowRatePerM2 == builtIn.windowRatePerM2);
        CHECK(parsed.model->currency == builtIn.currency);
        CHECK(builtIn.currency == "usd");
    }

    TEST_CASE("P5.3 cost file errors have codes and paths")
    {
        json missing = placeholderFile();
        missing.erase("area_rate_per_m2");
        checkSingleError(missing, "MISSING_FIELD", "/area_rate_per_m2");

        json unknown = placeholderFile();
        unknown["plumbing_factor"] = 3;
        checkSingleError(unknown, "UNKNOWN_FIELD", "/plumbing_factor");

        json negative = placeholderFile();
        negative["window_rate_per_m2"] = -1;
        checkSingleError(negative, "INVALID_VALUE", "/window_rate_per_m2");

        json wrongType = placeholderFile();
        wrongType["wet_wall_rate_per_m"] = "1500";
        checkSingleError(wrongType, "INVALID_TYPE", "/wet_wall_rate_per_m");

        json kind = placeholderFile();
        kind["kind"] = "constraints";
        checkSingleError(kind, "INVALID_VALUE", "/kind");

        json currency = placeholderFile();
        currency["currency"] = "US$";
        checkSingleError(currency, "INVALID_VALUE", "/currency");

        json version = placeholderFile();
        version["schema_version"] = 2;
        checkSingleError(version, "UNSUPPORTED_SCHEMA_VERSION", "/schema_version");

        checkSingleError(json::array(), "INVALID_TYPE", "");

        json zero = placeholderFile();
        zero["window_rate_per_m2"] = 0;
        zero.erase("note");
        const ParsedCostModel parsed = parseCostModel(zero);
        CHECK(parsed.errors.empty());
        REQUIRE(parsed.model.has_value());
        CHECK(parsed.model->windowRatePerM2 == 0.0);
    }

    TEST_CASE("P5.3 wet walls and cost of four_rooms_m")
    {
        const Design design = loadDesign("four_rooms_m.json");
        const RealizedPlan plan = realize(design);
        CHECK(wetWallLength(plan) == 14.0);
        CHECK(std::abs(windowArea(design) - 3.96) <= 1e-12);

        Metrics m;
        addCostMetrics(m, design, plan, placeholderCostModel());
        const MetricValue* wet = m.find("geometry.wet_wall_length");
        REQUIRE(wet != nullptr);
        CHECK(wet->value == 14.0);
        CHECK(wet->unit == "m");
        const MetricValue* cost = m.find("cost.estimate");
        REQUIRE(cost != nullptr);
        CHECK(std::abs(cost->value - 184564.0) <= 1e-9 * 184564.0);
        CHECK(cost->unit == "usd");
    }

    TEST_CASE("P5.3 the cost does not depend on the input units")
    {
        const Design metric = loadDesign("four_rooms_m.json");
        Design feet = metric;
        feet.units = LengthUnit::Feet;

        Metrics inMeters;
        addCostMetrics(inMeters, metric, realize(metric), placeholderCostModel());
        Metrics inFeet;
        addCostMetrics(inFeet, feet, realize(feet), placeholderCostModel());

        CHECK(inFeet.find("cost.estimate")->value == inMeters.find("cost.estimate")->value);
        CHECK(inFeet.find("geometry.wet_wall_length")->unit == "ft");
        CHECK(std::abs(inFeet.find("geometry.wet_wall_length")->value - 14.0 / 0.3048) <= 5e-7);
    }

    TEST_CASE("P5.3 a wall between two wet rooms is counted once")
    {
        Design design = loadDesign("four_rooms_m.json");
        setRoomType(design, "entry", RoomType::Bathroom);
        CHECK(wetWallLength(realize(design)) == 25.0);
    }

    TEST_CASE("P5.3 wet walls of six_rooms_ft")
    {
        Metrics m;
        const Design design = loadDesign("six_rooms_ft.json");
        addCostMetrics(m, design, realize(design), placeholderCostModel());
        CHECK(std::abs(m.find("geometry.wet_wall_length")->value - 100.0) <= 5e-7);
    }

    TEST_CASE("P5.3 cost terms can be checked one by one")
    {
        CostModel only;
        only.currency = "usd";
        only.areaRatePerM2 = 1.0;
        CHECK(estimateCost(only, 80.0, 14.0, 3.96) == 80.0);
        only = CostModel{0.0, 1.0, 0.0, "usd"};
        CHECK(estimateCost(only, 80.0, 14.0, 3.96) == 14.0);
        only = CostModel{0.0, 0.0, 1.0, "usd"};
        CHECK(estimateCost(only, 80.0, 14.0, 3.96) == 3.96);
    }

    TEST_CASE("P5.3 computeMetrics adds geometry, circulation and cost metrics")
    {
        const Design design = loadDesign("circulation_m.json");
        const RealizedPlan plan = realize(design);
        Metrics separate;
        addGeometryMetrics(separate, design, plan);
        addGlazingRuleMetrics(separate, design, plan);
        addCirculationMetrics(separate, design, plan);
        addCostMetrics(separate, design, plan, placeholderCostModel());

        const Metrics all = computeMetrics(design, plan, placeholderCostModel());
        CHECK(all.names() == separate.names());
        CHECK(all.has("total_area"));
        CHECK(all.has("circulation.kitchen_to_dining"));
        CHECK(all.has("cost.estimate"));
        CHECK(all.has("glazing.rooms_below_min"));
        for (const auto& [name, value] : all) {
            CAPTURE(name);
            CHECK(isValidMetricName(name));
            CHECK(value.value == separate.find(name)->value);
        }
    }
}

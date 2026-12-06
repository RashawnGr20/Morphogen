#include "core/Constraints.h"
#include "core/Envelope.h"

#include <doctest/doctest.h>

#include <nlohmann/json.hpp>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

using morphogen::ConstraintOp;
using morphogen::ConstraintSet;
using morphogen::Diagnostic;
using morphogen::Goal;
using morphogen::parseConstraints;
using morphogen::ParsedConstraints;
using nlohmann::json;

namespace {

json loadExample(const char* name)
{
    const std::filesystem::path path =
        std::filesystem::path(MORPHOGEN_TEST_DATA_DIR) / "constraints" / name;
    std::ifstream in(path);
    REQUIRE_MESSAGE(in.good(), "missing test data file " << path.string());
    return json::parse(in);
}

void checkSingleError(const json& document, const std::string& code, const std::string& path)
{
    const ParsedConstraints parsed = parseConstraints(document);
    CAPTURE(document.dump());
    CHECK_FALSE(parsed.constraints.has_value());
    REQUIRE(parsed.errors.size() == 1);
    const Diagnostic& error = parsed.errors[0];
    CHECK(error.code == code);
    REQUIRE(error.path.has_value());
    CHECK(*error.path == path);
    CHECK_FALSE(error.message.empty());
    CHECK_FALSE(error.hint.empty());
}

json hard(const json& clause)
{
    return json{{"hard", json::array({clause})}};
}

json soft(const json& clause)
{
    return json{{"soft", json::array({clause})}};
}

}

TEST_SUITE("gate_p3")
{
    TEST_CASE("the Appendix B architecture example parses with every field in place")
    {
        const ParsedConstraints parsed = parseConstraints(loadExample("architecture_example.json"));
        CHECK(parsed.errors.empty());
        REQUIRE(parsed.constraints.has_value());
        const ConstraintSet& set = *parsed.constraints;
        REQUIRE(set.hard.size() == 3);
        REQUIRE(set.soft.size() == 2);

        CHECK(set.hard[0].metric == "total_area");
        CHECK(set.hard[0].op == ConstraintOp::Le);
        CHECK(set.hard[0].value == 1200.0);
        CHECK(set.hard[1].metric == "count.bedroom");
        CHECK(set.hard[1].op == ConstraintOp::Eq);
        CHECK(set.hard[1].value == 2.0);
        CHECK(set.hard[1].tolerance == morphogen::kDefaultEqTolerance);
        CHECK(set.hard[2].metric == "reachable_from_entry");
        CHECK(set.hard[2].op == ConstraintOp::Eq);
        CHECK(set.hard[2].value == 1.0);

        CHECK(set.soft[0].metric == "rooms.living.sun_hours.dec21");
        CHECK(set.soft[0].goal == Goal::Maximize);
        CHECK(set.soft[0].weight == 2.0);
        CHECK(set.soft[0].scale == 1.0);
        CHECK(set.soft[1].metric == "cost.estimate");
        CHECK(set.soft[1].goal == Goal::Minimize);
        CHECK(set.soft[1].weight == 1.0);
        CHECK(set.soft[1].scale == 10000.0);
    }

    TEST_CASE("the Appendix B airflow example parses with every field in place")
    {
        const ParsedConstraints parsed = parseConstraints(loadExample("airflow_example.json"));
        CHECK(parsed.errors.empty());
        REQUIRE(parsed.constraints.has_value());
        const ConstraintSet& set = *parsed.constraints;
        REQUIRE(set.hard.size() == 2);
        REQUIRE(set.soft.size() == 1);
        CHECK(set.hard[0].metric == "flow.dp_pa");
        CHECK(set.hard[0].op == ConstraintOp::Le);
        CHECK(set.hard[0].value == 15.0);
        CHECK(set.hard[1].metric == "geometry.fin_mass_kg_per_m");
        CHECK(set.hard[1].value == 0.4);
        CHECK(set.soft[0].metric == "thermal.r_th_k_per_w_m");
        CHECK(set.soft[0].goal == Goal::Minimize);
        CHECK(set.soft[0].weight == 2.0);
        CHECK(set.soft[0].scale == 0.01);
    }

    TEST_CASE("an empty object is a valid file, and missing optional fields take their defaults")
    {
        const ParsedConstraints empty = parseConstraints(json::object());
        CHECK(empty.errors.empty());
        REQUIRE(empty.constraints.has_value());
        CHECK(empty.constraints->hard.empty());
        CHECK(empty.constraints->soft.empty());

        const ParsedConstraints withVersion =
            parseConstraints(json{{"schema_version", 1}, {"hard", json::array()}});
        CHECK(withVersion.errors.empty());
        CHECK(withVersion.constraints.has_value());

        const ParsedConstraints defaults = parseConstraints(json{
            {"hard", json::array({{{"metric", "a"}, {"op", "eq"}, {"value", 3}, {"tol", 0.5}}})},
            {"soft", json::array({{{"metric", "b"}, {"goal", "maximize"}}})}});
        CHECK(defaults.errors.empty());
        REQUIRE(defaults.constraints.has_value());
        CHECK(defaults.constraints->hard[0].tolerance == 0.5);
        CHECK(defaults.constraints->soft[0].weight == 1.0);
        CHECK(defaults.constraints->soft[0].scale == 1.0);

        const ParsedConstraints zeroTol =
            parseConstraints(hard({{"metric", "a"}, {"op", "eq"}, {"value", 1}, {"tol", 0}}));
        REQUIRE(zeroTol.constraints.has_value());
        CHECK(zeroTol.constraints->hard[0].tolerance == 0.0);

        const ParsedConstraints zeroWeight =
            parseConstraints(soft({{"metric", "a"}, {"goal", "minimize"}, {"weight", 0}}));
        REQUIRE(zeroWeight.constraints.has_value());
        CHECK(zeroWeight.constraints->soft[0].weight == 0.0);
    }

    TEST_CASE("INVALID_TYPE points at the value with the wrong JSON type")
    {
        checkSingleError(json::array(), "INVALID_TYPE", "");
        checkSingleError(json{{"hard", json::object()}}, "INVALID_TYPE", "/hard");
        checkSingleError(json{{"soft", "x"}}, "INVALID_TYPE", "/soft");
        checkSingleError(json{{"hard", json::array({5})}}, "INVALID_TYPE", "/hard/0");
        checkSingleError(hard({{"metric", "a"}, {"op", "le"}, {"value", "12"}}), "INVALID_TYPE",
                         "/hard/0/value");
        checkSingleError(hard({{"metric", 7}, {"op", "le"}, {"value", 1}}), "INVALID_TYPE",
                         "/hard/0/metric");
        checkSingleError(hard({{"metric", "a"}, {"op", true}, {"value", 1}}), "INVALID_TYPE",
                         "/hard/0/op");
        checkSingleError(soft({{"metric", "a"}, {"goal", "minimize"}, {"scale", "big"}}),
                         "INVALID_TYPE", "/soft/0/scale");
        checkSingleError(json{{"schema_version", "1"}}, "INVALID_TYPE", "/schema_version");
        checkSingleError(json{{"schema_version", 1.5}}, "INVALID_TYPE", "/schema_version");
    }

    TEST_CASE("MISSING_FIELD points at where the required field belongs")
    {
        checkSingleError(hard({{"op", "le"}, {"value", 1}}), "MISSING_FIELD", "/hard/0/metric");
        checkSingleError(hard({{"metric", "a"}, {"value", 1}}), "MISSING_FIELD", "/hard/0/op");
        checkSingleError(hard({{"metric", "a"}, {"op", "le"}}), "MISSING_FIELD", "/hard/0/value");
        checkSingleError(soft({{"metric", "a"}}), "MISSING_FIELD", "/soft/0/goal");
        checkSingleError(soft({{"goal", "maximize"}}), "MISSING_FIELD", "/soft/0/metric");
    }

    TEST_CASE("UNKNOWN_FIELD catches typos at the top level and inside clauses")
    {
        checkSingleError(json{{"hrad", json::array()}}, "UNKNOWN_FIELD", "/hrad");
        checkSingleError(hard({{"metric", "a"}, {"op", "le"}, {"value", 1}, {"target", 2}}),
                         "UNKNOWN_FIELD", "/hard/0/target");
        checkSingleError(soft({{"metric", "a"}, {"goal", "maximize"}, {"wieght", 2}}),
                         "UNKNOWN_FIELD", "/soft/0/wieght");
        checkSingleError(json{{"a/b~c", 1}}, "UNKNOWN_FIELD", "/a~1b~0c");
    }

    TEST_CASE("INVALID_VALUE rejects values of the right type that make no sense")
    {
        checkSingleError(hard({{"metric", "a"}, {"op", "lte"}, {"value", 1}}), "INVALID_VALUE",
                         "/hard/0/op");
        checkSingleError(soft({{"metric", "a"}, {"goal", "max"}}), "INVALID_VALUE", "/soft/0/goal");
        checkSingleError(hard({{"metric", ""}, {"op", "le"}, {"value", 1}}), "INVALID_VALUE",
                         "/hard/0/metric");
        checkSingleError(hard({{"metric", "a"}, {"op", "eq"}, {"value", 1}, {"tol", -1}}),
                         "INVALID_VALUE", "/hard/0/tol");
        checkSingleError(hard({{"metric", "a"}, {"op", "le"}, {"value", 1}, {"tol", 0.1}}),
                         "INVALID_VALUE", "/hard/0/tol");
        checkSingleError(soft({{"metric", "a"}, {"goal", "minimize"}, {"weight", -1}}),
                         "INVALID_VALUE", "/soft/0/weight");
        checkSingleError(soft({{"metric", "a"}, {"goal", "minimize"}, {"scale", 0}}),
                         "INVALID_VALUE", "/soft/0/scale");
        checkSingleError(soft({{"metric", "a"}, {"goal", "minimize"}, {"scale", -2}}),
                         "INVALID_VALUE", "/soft/0/scale");
        checkSingleError(hard({{"metric", "a"},
                               {"op", "le"},
                               {"value", std::numeric_limits<double>::infinity()}}),
                         "INVALID_VALUE", "/hard/0/value");
        checkSingleError(soft({{"metric", "a"}, {"goal", "minimize"}, {"weight", std::nan("")}}),
                         "INVALID_VALUE", "/soft/0/weight");
    }

    TEST_CASE("an out-of-range number never reaches the parser as infinity")
    {
        json parsed;
        CHECK_THROWS_AS(parsed =
                            json::parse(R"({"hard":[{"metric":"a","op":"le","value":1e400}]})"),
                        json::out_of_range);
        CHECK(parsed.is_null());
    }

    TEST_CASE("UNSUPPORTED_SCHEMA_VERSION rejects any version but 1")
    {
        checkSingleError(json{{"schema_version", 2}}, "UNSUPPORTED_SCHEMA_VERSION",
                         "/schema_version");
        checkSingleError(json{{"schema_version", 0}}, "UNSUPPORTED_SCHEMA_VERSION",
                         "/schema_version");
    }

    TEST_CASE("every mistake in a file is reported in one pass, and bad clauses are not kept")
    {
        const json document = json::parse(R"({
            "schema_version": 1,
            "extra": true,
            "hard": [
                { "metric": "total_area", "op": "le", "value": 1200 },
                { "metric": "count.bedroom", "op": "equals", "value": 2, "tol": 0.1 },
                { "metric": "x", "op": "ge" }
            ],
            "soft": [
                { "metric": "cost", "goal": "minimize", "scale": 0 }
            ]
        })");
        const ParsedConstraints parsed = parseConstraints(document);
        CHECK_FALSE(parsed.constraints.has_value());
        std::vector<std::string> found;
        for (const Diagnostic& e : parsed.errors) {
            REQUIRE(e.path.has_value());
            found.push_back(e.code + " " + *e.path);
        }
        const std::vector<std::string> expected = {
            "UNKNOWN_FIELD /extra",
            "INVALID_VALUE /hard/1/op",
            "MISSING_FIELD /hard/2/value",
            "INVALID_VALUE /soft/0/scale",
        };
        CHECK(found == expected);
    }

    TEST_CASE("operators and goals print as their file spellings")
    {
        CHECK(std::string(morphogen::spelling(ConstraintOp::Le)) == "le");
        CHECK(std::string(morphogen::spelling(ConstraintOp::Ge)) == "ge");
        CHECK(std::string(morphogen::spelling(ConstraintOp::Eq)) == "eq");
        CHECK(std::string(morphogen::spelling(Goal::Minimize)) == "minimize");
        CHECK(std::string(morphogen::spelling(Goal::Maximize)) == "maximize");
    }

    TEST_CASE("addError takes a Diagnostic and keeps its path, including none")
    {
        json envelope = morphogen::makeEnvelope();
        morphogen::addError(envelope,
                            Diagnostic{"UNKNOWN_FIELD", std::string("/hard/0/x"), "m", "h"});
        morphogen::addError(envelope, Diagnostic{"NO_COMMAND", std::nullopt, "m2", "h2"});
        CHECK(envelope.at("ok") == false);
        REQUIRE(envelope.at("errors").size() == 2);
        CHECK(envelope.at("errors")[0].at("code") == "UNKNOWN_FIELD");
        CHECK(envelope.at("errors")[0].at("path") == "/hard/0/x");
        CHECK(envelope.at("errors")[0].at("message") == "m");
        CHECK(envelope.at("errors")[0].at("hint") == "h");
        CHECK(envelope.at("errors")[1].at("path").is_null());
    }
}

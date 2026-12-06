#include "core/Evaluation.h"

#include <doctest/doctest.h>

#include <nlohmann/json.hpp>

#include <cstddef>
#include <string>
#include <vector>

using morphogen::ConstraintOp;
using morphogen::ConstraintSet;
using morphogen::evaluate;
using morphogen::Evaluation;
using morphogen::Goal;
using morphogen::HardClause;
using morphogen::Metrics;
using morphogen::SoftClause;
using nlohmann::json;

namespace {

HardClause hardClause(const std::string& metric, ConstraintOp op, double value,
                      double tolerance = morphogen::kDefaultEqTolerance)
{
    HardClause clause;
    clause.metric = metric;
    clause.op = op;
    clause.value = value;
    clause.tolerance = tolerance;
    return clause;
}

SoftClause softClause(const std::string& metric, Goal goal, double weight, double scale)
{
    SoftClause clause;
    clause.metric = metric;
    clause.goal = goal;
    clause.weight = weight;
    clause.scale = scale;
    return clause;
}

std::string hintFor(const std::string& unknown, const Metrics& metrics)
{
    ConstraintSet set;
    set.hard.push_back(hardClause(unknown, ConstraintOp::Le, 1.0));
    const Evaluation result = evaluate(set, metrics);
    REQUIRE(result.errors.size() == 1);
    return result.errors[0].hint;
}

}

TEST_SUITE("gate_p3")
{
    TEST_CASE("each operator passes or fails by hand, with the violation in the metric's unit")
    {
        Metrics metrics;
        metrics.add("total_area", 1250.0, "ft2");
        metrics.add("count.bedroom", 2.0, "count");

        ConstraintSet set;
        set.hard.push_back(hardClause("total_area", ConstraintOp::Le, 1200.0));
        set.hard.push_back(hardClause("total_area", ConstraintOp::Le, 1300.0));
        set.hard.push_back(hardClause("total_area", ConstraintOp::Ge, 1300.0));
        set.hard.push_back(hardClause("total_area", ConstraintOp::Ge, 1200.0));
        set.hard.push_back(hardClause("count.bedroom", ConstraintOp::Eq, 2.0));
        set.hard.push_back(hardClause("count.bedroom", ConstraintOp::Eq, 2.75, 0.5));

        const Evaluation result = evaluate(set, metrics);
        CHECK(result.errors.empty());
        REQUIRE(result.hard.size() == 6);

        const bool passed[] = {false, true, false, true, true, false};
        const double violation[] = {50.0, 0.0, 50.0, 0.0, 0.0, 0.25};
        for (std::size_t n = 0; n < 6; ++n) {
            CAPTURE(n);
            CHECK(result.hard[n].clause.metric == set.hard[n].metric);
            CHECK(result.hard[n].clause.op == set.hard[n].op);
            CHECK(result.hard[n].clause.value == set.hard[n].value);
            REQUIRE(result.hard[n].actual.has_value());
            CHECK(result.hard[n].passed == passed[n]);
            CHECK(result.hard[n].violation == violation[n]);
        }
        CHECK(*result.hard[0].actual == 1250.0);
        CHECK(result.hard[0].unit == "ft2");
        CHECK(result.hard[4].unit == "count");
        CHECK_FALSE(result.feasible);
        CHECK(result.availableMetrics.empty());
    }

    TEST_CASE("feasible means every hard clause passed and there were no errors")
    {
        Metrics metrics;
        metrics.add("total_area", 1100.0, "ft2");

        ConstraintSet set;
        set.hard.push_back(hardClause("total_area", ConstraintOp::Le, 1200.0));
        CHECK(evaluate(set, metrics).feasible);

        set.hard.push_back(hardClause("total_area", ConstraintOp::Ge, 1150.0));
        CHECK_FALSE(evaluate(set, metrics).feasible);

        ConstraintSet softOnly;
        softOnly.soft.push_back(softClause("missing", Goal::Maximize, 1.0, 1.0));
        CHECK_FALSE(evaluate(softOnly, metrics).feasible);
    }

    TEST_CASE("the soft score adds maximize terms and subtracts minimize terms, even if infeasible")
    {
        Metrics metrics;
        metrics.add("rooms.living.sun_hours.dec21", 3.0, "h");
        metrics.add("cost.estimate", 12000.0, "usd");
        metrics.add("total_area", 1250.0, "ft2");

        ConstraintSet set;
        set.hard.push_back(hardClause("total_area", ConstraintOp::Le, 1200.0));
        set.soft.push_back(softClause("rooms.living.sun_hours.dec21", Goal::Maximize, 2.0, 1.0));
        set.soft.push_back(softClause("cost.estimate", Goal::Minimize, 1.0, 10000.0));

        const Evaluation result = evaluate(set, metrics);
        CHECK_FALSE(result.feasible);
        REQUIRE(result.soft.size() == 2);
        CHECK(result.soft[0].contribution == 6.0);
        CHECK(result.soft[0].unit == "h");
        CHECK(result.soft[1].contribution == doctest::Approx(-1.2).epsilon(1e-12));
        CHECK(result.soft[1].unit == "usd");
        CHECK(result.softScore == doctest::Approx(4.8).epsilon(1e-12));
    }

    TEST_CASE("an unknown metric gives UNKNOWN_METRIC at its clause and no actual value")
    {
        Metrics metrics;
        metrics.add("total_area", 1100.0, "ft2");
        metrics.add("count.bedroom", 2.0, "count");
        metrics.add("cost.estimate", 9000.0, "usd");
        metrics.add("rooms.living.area", 30.0, "m2");

        ConstraintSet set;
        set.hard.push_back(hardClause("total_area", ConstraintOp::Le, 1200.0));
        set.hard.push_back(hardClause("count.bedrom", ConstraintOp::Eq, 2.0));
        set.soft.push_back(softClause("cost.estimate", Goal::Minimize, 1.0, 1000.0));
        set.soft.push_back(softClause("sun", Goal::Maximize, 5.0, 1.0));

        const Evaluation result = evaluate(set, metrics);
        CHECK_FALSE(result.feasible);
        CHECK(result.hard[0].passed);
        CHECK_FALSE(result.hard[1].actual.has_value());
        CHECK_FALSE(result.hard[1].passed);
        CHECK(result.hard[1].violation == 0.0);
        CHECK(result.hard[1].unit.empty());
        CHECK_FALSE(result.soft[1].actual.has_value());
        CHECK(result.soft[1].contribution == 0.0);
        CHECK(result.softScore == -9.0);

        REQUIRE(result.errors.size() == 2);
        CHECK(result.errors[0].code == "UNKNOWN_METRIC");
        CHECK(result.errors[0].path == std::string("/hard/1/metric"));
        CHECK(result.errors[0].message == "unknown metric \"count.bedrom\"");
        CHECK(result.errors[0].hint.rfind("did you mean \"count.bedroom\"", 0) == 0);
        CHECK(result.errors[0].hint.find("? 4 metrics are available") != std::string::npos);
        CHECK(result.errors[1].code == "UNKNOWN_METRIC");
        CHECK(result.errors[1].path == std::string("/soft/1/metric"));

        const std::vector<std::string> sorted = {"cost.estimate", "count.bedroom",
                                                 "rooms.living.area", "total_area"};
        CHECK(result.availableMetrics == sorted);
    }

    TEST_CASE("the UNKNOWN_METRIC hint lists up to 3 nearest names, ties broken by name")
    {
        Metrics five;
        five.add("zzzz", 1.0, "1");
        five.add("a.e", 1.0, "1");
        five.add("a.d", 1.0, "1");
        five.add("a.c", 1.0, "1");
        five.add("a.b", 1.0, "1");
        CHECK(hintFor("a.x", five) == "did you mean \"a.b\", \"a.c\" or \"a.d\"? 5 metrics are "
                                      "available");
        CHECK(hintFor("zzz", five) == "did you mean \"zzzz\", \"a.b\" or \"a.c\"? 5 metrics are "
                                      "available");

        Metrics two;
        two.add("b", 1.0, "1");
        two.add("a", 1.0, "1");
        CHECK(hintFor("c", two) == "did you mean \"a\" or \"b\"? 2 metrics are available");

        Metrics one;
        one.add("x", 1.0, "1");
        CHECK(hintFor("y", one) == "did you mean \"x\"? 1 metric is available");

        CHECK(hintFor("y", Metrics()) == "the design has no metrics");
    }

    TEST_CASE("toJson gives the documented shape, with tol only on eq and null when unknown")
    {
        Metrics metrics;
        metrics.add("total_area", 1250.0, "ft2");
        metrics.add("cost.estimate", 12000.0, "usd");

        ConstraintSet set;
        set.hard.push_back(hardClause("total_area", ConstraintOp::Le, 1200.0));
        set.hard.push_back(hardClause("count.bedroom", ConstraintOp::Eq, 2.0, 0.5));
        set.soft.push_back(softClause("cost.estimate", Goal::Minimize, 1.0, 10000.0));

        const json expected = json::parse(R"({
            "feasible": false,
            "soft_score": -1.2,
            "hard": [
                { "metric": "total_area", "op": "le", "value": 1200.0, "actual": 1250.0,
                  "unit": "ft2", "passed": false, "violation": 50.0 },
                { "metric": "count.bedroom", "op": "eq", "value": 2.0, "tol": 0.5,
                  "actual": null, "unit": null, "passed": false, "violation": 0.0 }
            ],
            "soft": [
                { "metric": "cost.estimate", "goal": "minimize", "weight": 1.0, "scale": 10000.0,
                  "actual": 12000.0, "unit": "usd", "contribution": -1.2 }
            ],
            "available_metrics": ["cost.estimate", "total_area"]
        })");
        const json actual = morphogen::toJson(evaluate(set, metrics));
        CAPTURE(actual.dump());
        CHECK(actual == expected);

        const json noUnknown = morphogen::toJson(evaluate(ConstraintSet(), metrics));
        CHECK(noUnknown ==
              json::parse(R"({"feasible":true,"soft_score":0.0,"hard":[],"soft":[]})"));

        ConstraintSet unknownOnly;
        unknownOnly.hard.push_back(hardClause("x", ConstraintOp::Le, 1.0));
        const json empty = morphogen::toJson(evaluate(unknownOnly, Metrics()));
        REQUIRE(empty.contains("available_metrics"));
        CHECK(empty.at("available_metrics") == json::array());
    }
}

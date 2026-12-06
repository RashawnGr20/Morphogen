#include "core/Evaluation.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace morphogen {

namespace {

using nlohmann::json;

constexpr std::size_t kMaxSuggestions = 3;

std::size_t editDistance(const std::string& a, const std::string& b)
{
    std::vector<std::size_t> previous(b.size() + 1);
    std::vector<std::size_t> current(b.size() + 1);
    for (std::size_t j = 0; j <= b.size(); ++j) {
        previous[j] = j;
    }
    for (std::size_t i = 1; i <= a.size(); ++i) {
        current[0] = i;
        for (std::size_t j = 1; j <= b.size(); ++j) {
            const std::size_t substitute = previous[j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1);
            current[j] = std::min({previous[j] + 1, current[j - 1] + 1, substitute});
        }
        std::swap(previous, current);
    }
    return previous[b.size()];
}

std::string unknownMetricHint(const std::string& name, const std::vector<std::string>& available)
{
    if (available.empty()) {
        return "the design has no metrics";
    }
    std::vector<std::pair<std::size_t, std::string>> ranked;
    ranked.reserve(available.size());
    for (const std::string& candidate : available) {
        ranked.emplace_back(editDistance(name, candidate), candidate);
    }
    std::sort(ranked.begin(), ranked.end());
    const std::size_t shown = std::min(kMaxSuggestions, ranked.size());

    std::string hint = "did you mean ";
    for (std::size_t n = 0; n < shown; ++n) {
        if (n > 0) {
            hint += (n + 1 == shown) ? " or " : ", ";
        }
        hint += "\"" + ranked[n].second + "\"";
    }
    hint += "? " + std::to_string(available.size()) +
            (available.size() == 1 ? " metric is available" : " metrics are available");
    return hint;
}

const MetricValue* lookUp(const std::string& metric, const std::string& path,
                          const Metrics& metrics, Evaluation& evaluation)
{
    const MetricValue* found = metrics.find(metric);
    if (found == nullptr) {
        if (evaluation.errors.empty()) {
            evaluation.availableMetrics = metrics.names();
        }
        evaluation.errors.push_back(
            Diagnostic{"UNKNOWN_METRIC", path, "unknown metric \"" + metric + "\"",
                       unknownMetricHint(metric, evaluation.availableMetrics)});
    }
    return found;
}

void judge(HardResult& result, double actual)
{
    const HardClause& clause = result.clause;
    double excess = 0.0;
    switch (clause.op) {
    case ConstraintOp::Le:
        excess = actual - clause.value;
        break;
    case ConstraintOp::Ge:
        excess = clause.value - actual;
        break;
    case ConstraintOp::Eq:
        excess = std::abs(actual - clause.value) - clause.tolerance;
        break;
    }
    result.passed = excess <= 0.0;
    result.violation = result.passed ? 0.0 : excess;
}

json actualJson(const std::optional<double>& actual)
{
    return actual ? json(*actual) : json(nullptr);
}

json unitJson(const std::optional<double>& actual, const std::string& unit)
{
    return actual ? json(unit) : json(nullptr);
}

}

Evaluation evaluate(const ConstraintSet& constraints, const Metrics& metrics)
{
    Evaluation evaluation;
    bool allPassed = true;

    for (std::size_t n = 0; n < constraints.hard.size(); ++n) {
        HardResult result;
        result.clause = constraints.hard[n];
        const MetricValue* found = lookUp(
            result.clause.metric, "/hard/" + std::to_string(n) + "/metric", metrics, evaluation);
        if (found != nullptr) {
            result.actual = found->value;
            result.unit = found->unit;
            judge(result, found->value);
        }
        allPassed = allPassed && result.passed;
        evaluation.hard.push_back(std::move(result));
    }

    for (std::size_t n = 0; n < constraints.soft.size(); ++n) {
        SoftResult result;
        result.clause = constraints.soft[n];
        const MetricValue* found = lookUp(
            result.clause.metric, "/soft/" + std::to_string(n) + "/metric", metrics, evaluation);
        if (found != nullptr) {
            result.actual = found->value;
            result.unit = found->unit;
            const double term = result.clause.weight * found->value / result.clause.scale;
            result.contribution = result.clause.goal == Goal::Maximize ? term : -term;
            evaluation.softScore += result.contribution;
        }
        evaluation.soft.push_back(std::move(result));
    }

    evaluation.feasible = allPassed && evaluation.errors.empty();
    return evaluation;
}

json toJson(const Evaluation& evaluation)
{
    json hard = json::array();
    for (const HardResult& result : evaluation.hard) {
        json entry = {
            {"metric", result.clause.metric},
            {"op", spelling(result.clause.op)},
            {"value", result.clause.value},
            {"actual", actualJson(result.actual)},
            {"unit", unitJson(result.actual, result.unit)},
            {"passed", result.passed},
            {"violation", result.violation},
        };
        if (result.clause.op == ConstraintOp::Eq) {
            entry["tol"] = result.clause.tolerance;
        }
        hard.push_back(std::move(entry));
    }

    json soft = json::array();
    for (const SoftResult& result : evaluation.soft) {
        soft.push_back({
            {"metric", result.clause.metric},
            {"goal", spelling(result.clause.goal)},
            {"weight", result.clause.weight},
            {"scale", result.clause.scale},
            {"actual", actualJson(result.actual)},
            {"unit", unitJson(result.actual, result.unit)},
            {"contribution", result.contribution},
        });
    }

    json out = {
        {"feasible", evaluation.feasible},
        {"soft_score", evaluation.softScore},
        {"hard", std::move(hard)},
        {"soft", std::move(soft)},
    };
    const bool unknownMetric =
        std::any_of(evaluation.errors.begin(), evaluation.errors.end(),
                    [](const Diagnostic& error) { return error.code == "UNKNOWN_METRIC"; });
    if (unknownMetric) {
        out["available_metrics"] = evaluation.availableMetrics;
    }
    return out;
}

}

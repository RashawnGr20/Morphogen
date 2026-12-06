#pragma once
#include "core/Constraints.h"
#include "core/Diagnostic.h"
#include "core/Metrics.h"

#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <vector>

namespace morphogen {

struct HardResult
{
    HardClause clause;
    std::optional<double> actual;
    std::string unit;
    bool passed = false;
    double violation = 0.0;
};

struct SoftResult
{
    SoftClause clause;
    std::optional<double> actual;
    std::string unit;
    double contribution = 0.0;
};

struct Evaluation
{
    std::vector<HardResult> hard;
    std::vector<SoftResult> soft;
    bool feasible = false;
    double softScore = 0.0;
    std::vector<Diagnostic> errors;
    std::vector<std::string> availableMetrics;
};

Evaluation evaluate(const ConstraintSet& constraints, const Metrics& metrics);

nlohmann::json toJson(const Evaluation& evaluation);

}

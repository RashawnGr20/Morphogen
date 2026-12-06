#pragma once
#include "core/Diagnostic.h"

#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <vector>

namespace morphogen {

constexpr int kConstraintSchemaVersion = 1;
constexpr double kDefaultEqTolerance = 1e-9;

enum class ConstraintOp
{
    Le,
    Ge,
    Eq
};

enum class Goal
{
    Minimize,
    Maximize
};

struct HardClause
{
    std::string metric;
    ConstraintOp op = ConstraintOp::Le;
    double value = 0.0;
    double tolerance = kDefaultEqTolerance;
};

struct SoftClause
{
    std::string metric;
    Goal goal = Goal::Minimize;
    double weight = 1.0;
    double scale = 1.0;
};

struct ConstraintSet
{
    std::vector<HardClause> hard;
    std::vector<SoftClause> soft;
};

struct ParsedConstraints
{
    std::optional<ConstraintSet> constraints;
    std::vector<Diagnostic> errors;
};

ParsedConstraints parseConstraints(const nlohmann::json& document);

const char* spelling(ConstraintOp op);
const char* spelling(Goal goal);

}

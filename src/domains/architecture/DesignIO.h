#pragma once
#include "core/Diagnostic.h"
#include "domains/architecture/Design.h"

#include <nlohmann/json.hpp>

#include <optional>
#include <vector>

namespace morphogen::architecture {

struct ParsedDesign
{
    std::optional<Design> design;
    std::vector<Diagnostic> errors;
};

ParsedDesign parseDesign(const nlohmann::json& document);

nlohmann::json toJson(const Design& design);

double toOutputLength(double meters, LengthUnit unit);
double toOutputArea(double squareMeters, LengthUnit unit);

}

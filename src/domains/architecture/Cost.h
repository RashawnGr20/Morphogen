#pragma once
#include "core/Diagnostic.h"
#include "domains/architecture/Design.h"
#include "domains/architecture/Realize.h"

#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <vector>

namespace morphogen::architecture {

constexpr int kCostSchemaVersion = 1;

struct CostModel
{
    double areaRatePerM2 = 0.0;
    double wetWallRatePerM = 0.0;
    double windowRatePerM2 = 0.0;
    std::string currency;
};

CostModel placeholderCostModel();

struct ParsedCostModel
{
    std::optional<CostModel> model;
    std::vector<Diagnostic> errors;
};

ParsedCostModel parseCostModel(const nlohmann::json& document);

bool isWetRoom(RoomType type);
double wetWallLength(const RealizedPlan& plan);
double windowArea(const Opening& window);
double windowArea(const Design& design);
std::vector<double> roomWindowAreas(const Design& design, const RealizedPlan& plan);
double estimateCost(const CostModel& cost, double floorAreaM2, double wetWallM,
                    double windowAreaM2);

}

#pragma once
#include "core/Metrics.h"
#include "domains/architecture/Cost.h"
#include "domains/architecture/Design.h"
#include "domains/architecture/Realize.h"

namespace morphogen::architecture {

void addGeometryMetrics(Metrics& out, const Design& design, const RealizedPlan& plan);
void addGlazingRuleMetrics(Metrics& out, const Design& design, const RealizedPlan& plan);
void addCirculationMetrics(Metrics& out, const Design& design, const RealizedPlan& plan);
void addCostMetrics(Metrics& out, const Design& design, const RealizedPlan& plan,
                    const CostModel& cost);

Metrics computeMetrics(const Design& design, const RealizedPlan& plan, const CostModel& cost);

}

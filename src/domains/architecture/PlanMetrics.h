#pragma once
#include "core/Metrics.h"
#include "domains/architecture/Design.h"
#include "domains/architecture/Realize.h"

namespace morphogen::architecture {

void addGeometryMetrics(Metrics& out, const Design& design, const RealizedPlan& plan);
void addCirculationMetrics(Metrics& out, const Design& design, const RealizedPlan& plan);

}

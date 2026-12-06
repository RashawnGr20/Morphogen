#pragma once
#include "core/Diagnostic.h"
#include "domains/architecture/Design.h"
#include "domains/architecture/Realize.h"

#include <vector>

namespace morphogen::architecture {

std::vector<Diagnostic> validate(const Design& design, const RealizedPlan& plan);

}

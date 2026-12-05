#pragma once
#include "core/Grid.h"

namespace morphogen {

constexpr int kDebugPatternNx = 32;
constexpr int kDebugPatternNy = 24;

Grid2D<float> makeDebugPattern();

}

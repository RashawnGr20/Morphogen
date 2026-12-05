#include "core/DebugPattern.h"

namespace morphogen {

namespace {

void fillRect(Grid2D<float>& grid, int i0, int i1, int j0, int j1, float value)
{
    for (int j = j0; j < j1; ++j) {
        for (int i = i0; i < i1; ++i) {
            grid.at(i, j) = value;
        }
    }
}

}

Grid2D<float> makeDebugPattern()
{
    Grid2D<float> grid(kDebugPatternNx, kDebugPatternNy);
    const float last = static_cast<float>(kDebugPatternNx - 1);
    for (int j = 0; j < kDebugPatternNy; ++j) {
        for (int i = 0; i < kDebugPatternNx; ++i) {
            grid.at(i, j) = 0.6f * static_cast<float>(i) / last;
        }
    }
    fillRect(grid, 6, 9, 4, 20, 1.0f);
    fillRect(grid, 6, 20, 17, 20, 1.0f);
    fillRect(grid, 6, 16, 11, 14, 1.0f);
    return grid;
}

}

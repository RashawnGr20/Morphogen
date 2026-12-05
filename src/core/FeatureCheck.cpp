#include "core/FeatureCheck.h"

#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

namespace morphogen {

namespace {

struct Extent
{
    int n[3];
    int axes;
};

std::size_t strideOf(const Extent& e, int axis)
{
    if (axis == 0) {
        return 1;
    }
    if (axis == 1) {
        return static_cast<std::size_t>(e.n[0]);
    }
    return static_cast<std::size_t>(e.n[0]) * static_cast<std::size_t>(e.n[1]);
}

template <class LineOp> void forEachLine(const Extent& e, int axis, LineOp op)
{
    const int a1 = (axis + 1) % 3;
    const int a2 = (axis + 2) % 3;
    const std::size_t stride = strideOf(e, axis);
    for (int c2 = 0; c2 < e.n[a2]; ++c2) {
        for (int c1 = 0; c1 < e.n[a1]; ++c1) {
            const std::size_t start = static_cast<std::size_t>(c1) * strideOf(e, a1) +
                                      static_cast<std::size_t>(c2) * strideOf(e, a2);
            op(start, stride, e.n[axis]);
        }
    }
}

void erodeLine(std::vector<std::uint8_t>& cells, std::size_t start, std::size_t stride, int length,
               int w)
{
    int run = 0;
    for (int t = length - 1; t >= 0; --t) {
        std::uint8_t& cell = cells[start + static_cast<std::size_t>(t) * stride];
        run = cell != 0 ? run + 1 : 0;
        cell = run >= w ? 1 : 0;
    }
}

void dilateLine(std::vector<std::uint8_t>& cells, std::size_t start, std::size_t stride, int length,
                int w)
{
    int remaining = 0;
    for (int t = 0; t < length; ++t) {
        std::uint8_t& cell = cells[start + static_cast<std::size_t>(t) * stride];
        if (cell != 0) {
            remaining = w;
        }
        cell = remaining > 0 ? 1 : 0;
        if (remaining > 0) {
            --remaining;
        }
    }
}

bool openingKeepsAll(const std::vector<std::uint8_t>& inside, const Extent& e, int w,
                     std::vector<std::uint8_t>& work)
{
    for (int axis = 0; axis < e.axes; ++axis) {
        if (w > e.n[axis]) {
            return false;
        }
    }
    work = inside;
    for (int axis = 0; axis < e.axes; ++axis) {
        forEachLine(e, axis, [&work, w](std::size_t start, std::size_t stride, int length) {
            erodeLine(work, start, stride, length, w);
        });
    }
    for (int axis = 0; axis < e.axes; ++axis) {
        forEachLine(e, axis, [&work, w](std::size_t start, std::size_t stride, int length) {
            dilateLine(work, start, stride, length, w);
        });
    }
    for (std::size_t n = 0; n < inside.size(); ++n) {
        if (inside[n] != 0 && work[n] == 0) {
            return false;
        }
    }
    return true;
}

std::optional<int> minFeature(const std::uint8_t* cells, std::size_t count, const Extent& e,
                              std::uint8_t material, int limit)
{
    if (limit < 1) {
        throw std::invalid_argument("minFeatureCells: limit must be at least 1, got " +
                                    std::to_string(limit));
    }
    std::vector<std::uint8_t> inside(count, 0);
    bool any = false;
    for (std::size_t n = 0; n < count; ++n) {
        if (cells[n] == material) {
            inside[n] = 1;
            any = true;
        }
    }
    if (!any) {
        return std::nullopt;
    }
    std::vector<std::uint8_t> work;
    int best = 1;
    for (int w = 2; w <= limit; ++w) {
        if (!openingKeepsAll(inside, e, w, work)) {
            break;
        }
        best = w;
    }
    return best;
}

}

std::optional<int> minFeatureCells(const Grid2D<std::uint8_t>& mask, std::uint8_t material,
                                   int limit)
{
    const Extent e{{mask.nx(), mask.ny(), 1}, 2};
    return minFeature(mask.data(), mask.size(), e, material, limit);
}

std::optional<int> minFeatureCells(const Grid3D<std::uint8_t>& mask, std::uint8_t material,
                                   int limit)
{
    const Extent e{{mask.nx(), mask.ny(), mask.nz()}, 3};
    return minFeature(mask.data(), mask.size(), e, material, limit);
}

}

#include "domains/architecture/PlanView.h"

#include "core/Png.h"
#include "core/Voxelize.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>

namespace morphogen::architecture {

namespace {

struct Extent
{
    double x0 = 0.0;
    double y0 = 0.0;
    double x1 = 0.0;
    double y1 = 0.0;
};

void checkView(const PlanViewOptions& view)
{
    if (!(view.cutHeight > 0.0) || !std::isfinite(view.cutHeight)) {
        throw std::invalid_argument("PlanViewOptions: cutHeight must be positive and finite");
    }
    if (!(view.dx > 0.0f) || !std::isfinite(view.dx)) {
        throw std::invalid_argument("PlanViewOptions: dx must be positive and finite");
    }
    if (!(view.margin >= 0.0) || !std::isfinite(view.margin)) {
        throw std::invalid_argument("PlanViewOptions: margin must be finite and not negative");
    }
}

Extent planExtent(const Design& design, const SceneOptions& scene, double margin)
{
    const double half = 0.5 * scene.wallThickness;
    const Rect& f = design.footprint;
    const Lot& lot = design.site.lot;
    Extent e{std::min(0.0, f.x0 - half), std::min(0.0, f.y0 - half), std::max(lot.w, f.x1 + half),
             std::max(lot.d, f.y1 + half)};
    for (const Neighbor& neighbor : scene.neighbors) {
        switch (neighbor.side) {
        case Side::Front:
            e.y0 = std::min(e.y0, -neighbor.depth);
            break;
        case Side::Rear:
            e.y1 = std::max(e.y1, lot.d + neighbor.depth);
            break;
        case Side::Left:
            e.x0 = std::min(e.x0, -neighbor.depth);
            break;
        case Side::Right:
            e.x1 = std::max(e.x1, lot.w + neighbor.depth);
            break;
        }
    }
    return {e.x0 - margin, e.y0 - margin, e.x1 + margin, e.y1 + margin};
}

int cellsAlong(double length, float dx)
{
    const double cells = std::ceil(length / static_cast<double>(dx));
    if (!(cells < static_cast<double>(std::numeric_limits<int>::max()))) {
        return std::numeric_limits<int>::max();
    }
    return std::max(1, static_cast<int>(cells));
}

bool inside(const Rect& rect, double x, double y)
{
    return rect.x0 <= x && x <= rect.x1 && rect.y0 <= y && y <= rect.y1;
}

float shade(std::uint8_t material, const Design& design, const RealizedPlan& plan, double x,
            double y)
{
    if (material == kMaterialWall) {
        return kPlanWall;
    }
    if (material == kMaterialNeighbor) {
        return kPlanNeighbor;
    }
    for (const RealizedRoom& room : plan.rooms) {
        if (inside(room.rect, x, y)) {
            return kPlanRoom;
        }
    }
    const Rect lot{0.0, 0.0, design.site.lot.w, design.site.lot.d};
    return inside(lot, x, y) ? kPlanLot : kPlanGround;
}

}

GridGeometry2D planViewGeometry(const Design& design, const SceneOptions& scene,
                                const PlanViewOptions& view)
{
    checkView(view);
    const Extent e = planExtent(design, scene, view.margin);
    GridGeometry2D geometry;
    geometry.nx = cellsAlong(e.x1 - e.x0, view.dx);
    geometry.ny = cellsAlong(e.y1 - e.y0, view.dx);
    geometry.dx = view.dx;
    geometry.x0 = static_cast<float>(e.x0);
    geometry.y0 = static_cast<float>(e.y0);
    return geometry;
}

std::size_t cellCount(const GridGeometry2D& geometry)
{
    return static_cast<std::size_t>(geometry.nx) * static_cast<std::size_t>(geometry.ny);
}

PlanView makePlanView(const Design& design, const RealizedPlan& plan, const SceneOptions& scene,
                      const PlanViewOptions& view)
{
    const GridGeometry2D geometry = planViewGeometry(design, scene, view);
    if (cellCount(geometry) > kMaxPlanCells) {
        throw std::invalid_argument("makePlanView: " + std::to_string(geometry.nx) + " x " +
                                    std::to_string(geometry.ny) + " cells is more than " +
                                    std::to_string(kMaxPlanCells));
    }
    const int nx = geometry.nx;
    const int ny = geometry.ny;

    SceneOptions noRoof = scene;
    noRoof.includeRoof = false;
    GridGeometry3D layer;
    layer.nx = nx;
    layer.ny = ny;
    layer.nz = 1;
    layer.dx = view.dx;
    layer.origin =
        Vec3(geometry.x0, geometry.y0, static_cast<float>(view.cutHeight) - 0.5f * view.dx);
    const Grid2D<std::uint8_t> materials =
        sliceZ(voxelize(buildScene(design, plan, noRoof), layer), 0);

    Grid2D<float> values(nx, ny);
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            const Vec3 c = geometry.cellCenter(i, j);
            values.at(i, j) = shade(materials.at(i, j), design, plan, c.x, c.y);
        }
    }
    return PlanView{geometry, std::move(values)};
}

bool writePlanPng(const PlanView& view, const std::filesystem::path& path, int upscale)
{
    return writePng(view.values, path, ValueRange{0.0, 1.0}, Colormap::Viridis, upscale);
}

}

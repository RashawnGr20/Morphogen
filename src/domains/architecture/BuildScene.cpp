#include "domains/architecture/BuildScene.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>

namespace morphogen::architecture {

namespace {

struct Layout
{
    std::vector<SceneBox> walls;
    std::vector<SceneBox> cuts;
    std::vector<SceneBox> after;
};

SceneBox makeSceneBox(double x0, double y0, double z0, double x1, double y1, double z1,
                      std::uint8_t material)
{
    return {Vec3(static_cast<float>(x0), static_cast<float>(y0), static_cast<float>(z0)),
            Vec3(static_cast<float>(x1), static_cast<float>(y1), static_cast<float>(z1)), material};
}

void requirePositive(double value, const char* name)
{
    if (!(value > 0.0) || !std::isfinite(value)) {
        throw std::invalid_argument(std::string("SceneOptions: ") + name +
                                    " must be positive and finite, got " + std::to_string(value));
    }
}

void checkOptions(const SceneOptions& options)
{
    requirePositive(options.wallThickness, "wallThickness");
    requirePositive(options.slabThickness, "slabThickness");
    requirePositive(options.doorHeight, "doorHeight");
    for (const Neighbor& neighbor : options.neighbors) {
        requirePositive(neighbor.height, "neighbor height");
        requirePositive(neighbor.depth, "neighbor depth");
    }
}

SceneBox wallBox(const WallSegment& wall, double half, double height)
{
    if (wall.orientation == Orientation::Horizontal) {
        return makeSceneBox(wall.from - half, wall.at - half, 0.0, wall.to + half, wall.at + half,
                            height, kMaterialWall);
    }
    return makeSceneBox(wall.at - half, wall.from - half, 0.0, wall.at + half, wall.to + half,
                        height, kMaterialWall);
}

bool cutHeights(const Opening& opening, double ceiling, const SceneOptions& options, double& z0,
                double& z1)
{
    const double bottom = opening.kind == OpeningKind::Door ? 0.0 : opening.sill;
    const double top =
        opening.kind == OpeningKind::Door ? std::min(options.doorHeight, ceiling) : opening.head;
    z0 = bottom <= kGeometryTolerance ? -kCutoutMargin : bottom;
    z1 = top >= ceiling - kGeometryTolerance ? ceiling + kCutoutMargin : top;
    return z1 > z0;
}

SceneBox neighborBox(const Neighbor& neighbor, const Lot& lot)
{
    switch (neighbor.side) {
    case Side::Front:
        return makeSceneBox(0.0, -neighbor.depth, 0.0, lot.w, 0.0, neighbor.height,
                            kMaterialNeighbor);
    case Side::Rear:
        return makeSceneBox(0.0, lot.d, 0.0, lot.w, lot.d + neighbor.depth, neighbor.height,
                            kMaterialNeighbor);
    case Side::Left:
        return makeSceneBox(-neighbor.depth, 0.0, 0.0, 0.0, lot.d, neighbor.height,
                            kMaterialNeighbor);
    case Side::Right:
        return makeSceneBox(lot.w, 0.0, 0.0, lot.w + neighbor.depth, lot.d, neighbor.height,
                            kMaterialNeighbor);
    }
    throw std::logic_error("neighborBox: unknown side");
}

Layout layOut(const Design& design, const RealizedPlan& plan, const SceneOptions& options)
{
    checkOptions(options);
    const double half = 0.5 * options.wallThickness;
    const double ceiling = design.ceilingHeight;
    Layout layout;

    for (const WallSegment& wall : plan.walls) {
        layout.walls.push_back(wallBox(wall, half, ceiling));
    }

    const double depth = half + kCutoutMargin;
    for (std::size_t n = 0; n < design.openings.size(); ++n) {
        const PlacedOpening& placed = plan.openings[n];
        double z0 = 0.0;
        double z1 = 0.0;
        if (placed.issue != PlacementIssue::None ||
            !cutHeights(design.openings[n], ceiling, options, z0, z1)) {
            continue;
        }
        const WallSegment& wall = plan.walls[static_cast<std::size_t>(placed.wall)];
        if (wall.orientation == Orientation::Horizontal) {
            layout.cuts.push_back(
                makeSceneBox(placed.from, wall.at - depth, z0, placed.to, wall.at + depth, z1, 0));
        } else {
            layout.cuts.push_back(
                makeSceneBox(wall.at - depth, placed.from, z0, wall.at + depth, placed.to, z1, 0));
        }
    }

    const Rect& f = design.footprint;
    layout.after.push_back(makeSceneBox(f.x0 - half, f.y0 - half, -options.slabThickness,
                                        f.x1 + half, f.y1 + half, 0.0, kMaterialFloor));
    if (options.includeRoof) {
        layout.after.push_back(makeSceneBox(f.x0 - half, f.y0 - half, ceiling, f.x1 + half,
                                            f.y1 + half, ceiling + options.slabThickness,
                                            kMaterialRoof));
    }
    for (const Neighbor& neighbor : options.neighbors) {
        layout.after.push_back(neighborBox(neighbor, design.site.lot));
    }
    return layout;
}

bool overlaps(const SceneBox& a, const SceneBox& b)
{
    return a.lo.x < b.hi.x && b.lo.x < a.hi.x && a.lo.y < b.hi.y && b.lo.y < a.hi.y &&
           a.lo.z < b.hi.z && b.lo.z < a.hi.z;
}

bool contains(const SceneBox& box, Vec3 p)
{
    return box.lo.x <= p.x && p.x <= box.hi.x && box.lo.y <= p.y && p.y <= box.hi.y &&
           box.lo.z <= p.z && p.z <= box.hi.z;
}

}

Scene buildScene(const Design& design, const RealizedPlan& plan, const SceneOptions& options)
{
    const Layout layout = layOut(design, plan, options);
    Scene scene;
    for (const SceneBox& box : layout.walls) {
        scene.add(makeBox(box.lo, box.hi), Op::Union, box.material);
    }
    for (const SceneBox& box : layout.cuts) {
        scene.add(makeBox(box.lo, box.hi), Op::Subtract);
    }
    for (const SceneBox& box : layout.after) {
        scene.add(makeBox(box.lo, box.hi), Op::Union, box.material);
    }
    return scene;
}

std::vector<SceneBox> buildBoxes(const Design& design, const RealizedPlan& plan,
                                 const SceneOptions& options)
{
    const Layout layout = layOut(design, plan, options);
    std::vector<SceneBox> pieces = layout.walls;
    for (const SceneBox& cut : layout.cuts) {
        std::vector<SceneBox> next;
        for (const SceneBox& piece : pieces) {
            subtractBox(piece, cut, next);
        }
        pieces = std::move(next);
    }
    pieces.insert(pieces.end(), layout.after.begin(), layout.after.end());
    return pieces;
}

void subtractBox(const SceneBox& solid, const SceneBox& hole, std::vector<SceneBox>& out)
{
    if (!overlaps(solid, hole)) {
        out.push_back(solid);
        return;
    }
    SceneBox rest = solid;
    if (hole.lo.x > rest.lo.x) {
        out.push_back({rest.lo, Vec3(hole.lo.x, rest.hi.y, rest.hi.z), solid.material});
        rest.lo.x = hole.lo.x;
    }
    if (hole.hi.x < rest.hi.x) {
        out.push_back({Vec3(hole.hi.x, rest.lo.y, rest.lo.z), rest.hi, solid.material});
        rest.hi.x = hole.hi.x;
    }
    if (hole.lo.y > rest.lo.y) {
        out.push_back({rest.lo, Vec3(rest.hi.x, hole.lo.y, rest.hi.z), solid.material});
        rest.lo.y = hole.lo.y;
    }
    if (hole.hi.y < rest.hi.y) {
        out.push_back({Vec3(rest.lo.x, hole.hi.y, rest.lo.z), rest.hi, solid.material});
        rest.hi.y = hole.hi.y;
    }
    if (hole.lo.z > rest.lo.z) {
        out.push_back({rest.lo, Vec3(rest.hi.x, rest.hi.y, hole.lo.z), solid.material});
    }
    if (hole.hi.z < rest.hi.z) {
        out.push_back({Vec3(rest.lo.x, rest.lo.y, hole.hi.z), rest.hi, solid.material});
    }
}

std::uint8_t boxMaterialAt(const std::vector<SceneBox>& boxes, Vec3 p)
{
    std::uint8_t material = 0;
    for (const SceneBox& box : boxes) {
        if (contains(box, p)) {
            material = box.material;
        }
    }
    return material;
}

}

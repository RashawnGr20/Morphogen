#pragma once
#include "core/Scene.h"
#include "core/Vec3.h"
#include "domains/architecture/Design.h"
#include "domains/architecture/Realize.h"
#include "domains/architecture/Rules.h"

#include <cstdint>
#include <vector>

namespace morphogen::architecture {

struct Neighbor
{
    Side side = Side::Left;
    double height = 0.0;
    double depth = 0.0;
};

struct SceneOptions
{
    double wallThickness = kWallThickness;
    double slabThickness = kSlabThickness;
    double doorHeight = kDoorHeight;
    bool includeRoof = true;
    std::vector<Neighbor> neighbors;
};

struct SceneBox
{
    Vec3 lo;
    Vec3 hi;
    std::uint8_t material = 0;
};

Scene buildScene(const Design& design, const RealizedPlan& plan, const SceneOptions& options);
std::vector<SceneBox> buildBoxes(const Design& design, const RealizedPlan& plan,
                                 const SceneOptions& options);

void subtractBox(const SceneBox& solid, const SceneBox& hole, std::vector<SceneBox>& out);
std::uint8_t boxMaterialAt(const std::vector<SceneBox>& boxes, Vec3 p);

}

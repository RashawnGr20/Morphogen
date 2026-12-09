#pragma once
#include "core/Grid.h"
#include "core/GridGeometry.h"
#include "domains/architecture/BuildScene.h"
#include "domains/architecture/Design.h"
#include "domains/architecture/Realize.h"

#include <cstddef>
#include <filesystem>

namespace morphogen::architecture {

constexpr float kPlanGround = 0.0f;
constexpr float kPlanLot = 0.2f;
constexpr float kPlanRoom = 0.45f;
constexpr float kPlanNeighbor = 0.8f;
constexpr float kPlanWall = 1.0f;

constexpr std::size_t kMaxPlanCells = 16'000'000;

struct PlanViewOptions
{
    double cutHeight = 1.2;
    float dx = 0.05f;
    double margin = 1.0;
};

struct PlanView
{
    GridGeometry2D geometry;
    Grid2D<float> values;
};

GridGeometry2D planViewGeometry(const Design& design, const SceneOptions& scene,
                                const PlanViewOptions& view);

std::size_t cellCount(const GridGeometry2D& geometry);

PlanView makePlanView(const Design& design, const RealizedPlan& plan, const SceneOptions& scene,
                      const PlanViewOptions& view);

bool writePlanPng(const PlanView& view, const std::filesystem::path& path, int upscale = 2);

}

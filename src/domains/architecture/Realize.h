#pragma once
#include "domains/architecture/Design.h"

#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <vector>

namespace morphogen::architecture {

struct RealizedRoom
{
    std::string id;
    RoomType type = RoomType::Living;
    Rect rect;
    int node = -1;
    std::string path;
};

enum class Orientation
{
    Horizontal,
    Vertical
};

struct WallSegment
{
    Orientation orientation = Orientation::Horizontal;
    double at = 0.0;
    double from = 0.0;
    double to = 0.0;
    int low = -1;
    int high = -1;
    std::optional<Side> side;

    bool exterior() const;
    double length() const;
};

enum class PlacementIssue
{
    None,
    UnknownRoom,
    NotOnExterior,
    NoSharedWall,
    OutOfRange
};

struct PlacedOpening
{
    PlacementIssue issue = PlacementIssue::None;
    int wall = -1;
    double from = 0.0;
    double to = 0.0;
};

struct RealizedPlan
{
    std::vector<RealizedRoom> rooms;
    std::vector<WallSegment> walls;
    std::vector<PlacedOpening> openings;
};

RealizedPlan realize(const Design& design);

int findRoom(const RealizedPlan& plan, const std::string& id);

nlohmann::json toJson(const RealizedPlan& plan, const Design& design);

}

#include "domains/architecture/Realize.h"

#include "domains/architecture/DesignIO.h"
#include "domains/architecture/Rules.h"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <variant>

namespace morphogen::architecture {

namespace {

using nlohmann::json;

struct Edge
{
    Orientation orientation = Orientation::Horizontal;
    double at = 0.0;
    double from = 0.0;
    double to = 0.0;
    int room = -1;
    bool roomOnHighSide = false;
};

void walk(const Design& design, int index, const Rect& rect, const std::string& path,
          std::vector<char>& visited, std::vector<RealizedRoom>& rooms)
{
    if (index < 0 || static_cast<std::size_t>(index) >= design.layout.size()) {
        throw std::logic_error("layout child index " + std::to_string(index) +
                               " is out of range at " + path);
    }
    if (visited[static_cast<std::size_t>(index)] != 0) {
        throw std::logic_error("layout node " + std::to_string(index) + " is reached twice, at " +
                               path);
    }
    visited[static_cast<std::size_t>(index)] = 1;

    const LayoutNode& node = design.layout[static_cast<std::size_t>(index)];
    if (const Room* room = std::get_if<Room>(&node)) {
        rooms.push_back(RealizedRoom{room->id, room->type, rect, index, path});
        return;
    }
    const Split& split = std::get<Split>(node);
    Rect a = rect;
    Rect b = rect;
    if (split.axis == SplitAxis::X) {
        const double cut = rect.x0 + split.ratio * (rect.x1 - rect.x0);
        a.x1 = cut;
        b.x0 = cut;
    } else {
        const double cut = rect.y0 + split.ratio * (rect.y1 - rect.y0);
        a.y1 = cut;
        b.y0 = cut;
    }
    walk(design, split.a, a, path + "/a", visited, rooms);
    walk(design, split.b, b, path + "/b", visited, rooms);
}

std::vector<Edge> roomEdges(const std::vector<RealizedRoom>& rooms)
{
    std::vector<Edge> edges;
    edges.reserve(rooms.size() * 4);
    for (std::size_t n = 0; n < rooms.size(); ++n) {
        const Rect& r = rooms[n].rect;
        const int room = static_cast<int>(n);
        edges.push_back({Orientation::Horizontal, r.y0, r.x0, r.x1, room, true});
        edges.push_back({Orientation::Horizontal, r.y1, r.x0, r.x1, room, false});
        edges.push_back({Orientation::Vertical, r.x0, r.y0, r.y1, room, true});
        edges.push_back({Orientation::Vertical, r.x1, r.y0, r.y1, room, false});
    }
    return edges;
}

std::optional<Side> exteriorSide(Orientation orientation, int low, int high)
{
    if (low == -1) {
        return orientation == Orientation::Horizontal ? Side::Front : Side::Left;
    }
    if (high == -1) {
        return orientation == Orientation::Horizontal ? Side::Rear : Side::Right;
    }
    return std::nullopt;
}

int coveringRoom(const std::vector<Edge>& line, double point, bool highSide)
{
    int found = -1;
    for (const Edge& edge : line) {
        if (edge.roomOnHighSide == highSide && edge.from < point && point < edge.to) {
            if (found != -1) {
                throw std::logic_error("two rooms overlap along a wall line");
            }
            found = edge.room;
        }
    }
    return found;
}

void cutLine(const std::vector<Edge>& line, std::vector<WallSegment>& walls)
{
    std::vector<double> points;
    for (const Edge& edge : line) {
        points.push_back(edge.from);
        points.push_back(edge.to);
    }
    std::sort(points.begin(), points.end());
    std::vector<double> breaks;
    for (const double p : points) {
        if (breaks.empty() || p - breaks.back() > kGeometryTolerance) {
            breaks.push_back(p);
        }
    }

    const Orientation orientation = line.front().orientation;
    const double at = line.front().at;
    for (std::size_t n = 0; n + 1 < breaks.size(); ++n) {
        const double mid = 0.5 * (breaks[n] + breaks[n + 1]);
        const int low = coveringRoom(line, mid, false);
        const int high = coveringRoom(line, mid, true);
        if (low == -1 && high == -1) {
            continue;
        }
        if (!walls.empty()) {
            WallSegment& last = walls.back();
            if (last.orientation == orientation && last.at == at && last.low == low &&
                last.high == high && breaks[n] - last.to <= kGeometryTolerance) {
                last.to = breaks[n + 1];
                continue;
            }
        }
        walls.push_back(WallSegment{orientation, at, breaks[n], breaks[n + 1], low, high,
                                    exteriorSide(orientation, low, high)});
    }
}

std::vector<WallSegment> buildWalls(const std::vector<RealizedRoom>& rooms)
{
    std::vector<Edge> edges = roomEdges(rooms);
    std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) {
        return std::tie(a.orientation, a.at, a.from) < std::tie(b.orientation, b.at, b.from);
    });

    std::vector<WallSegment> walls;
    std::size_t start = 0;
    while (start < edges.size()) {
        std::size_t end = start + 1;
        while (end < edges.size() && edges[end].orientation == edges[start].orientation &&
               edges[end].at - edges[start].at <= kGeometryTolerance) {
            ++end;
        }
        std::vector<Edge> line(edges.begin() + static_cast<std::ptrdiff_t>(start),
                               edges.begin() + static_cast<std::ptrdiff_t>(end));
        for (Edge& edge : line) {
            edge.at = edges[start].at;
        }
        cutLine(line, walls);
        start = end;
    }
    return walls;
}

int findWall(const std::vector<WallSegment>& walls, Orientation orientation, int low, int high)
{
    for (std::size_t n = 0; n < walls.size(); ++n) {
        const WallSegment& w = walls[n];
        if (w.orientation == orientation && w.low == low && w.high == high) {
            return static_cast<int>(n);
        }
    }
    return -1;
}

int exteriorWall(const std::vector<WallSegment>& walls, int room, Side side)
{
    switch (side) {
    case Side::Front:
        return findWall(walls, Orientation::Horizontal, -1, room);
    case Side::Rear:
        return findWall(walls, Orientation::Horizontal, room, -1);
    case Side::Left:
        return findWall(walls, Orientation::Vertical, -1, room);
    case Side::Right:
        return findWall(walls, Orientation::Vertical, room, -1);
    }
    return -1;
}

int sharedWall(const std::vector<WallSegment>& walls, int a, int b)
{
    for (std::size_t n = 0; n < walls.size(); ++n) {
        const WallSegment& w = walls[n];
        if ((w.low == a && w.high == b) || (w.low == b && w.high == a)) {
            return static_cast<int>(n);
        }
    }
    return -1;
}

PlacedOpening place(const Opening& opening, const RealizedPlan& plan)
{
    PlacedOpening placed;
    int wall = -1;
    if (const OnExterior* outside = std::get_if<OnExterior>(&opening.where)) {
        const int room = findRoom(plan, outside->room);
        if (room == -1) {
            placed.issue = PlacementIssue::UnknownRoom;
            return placed;
        }
        wall = exteriorWall(plan.walls, room, outside->side);
        if (wall == -1) {
            placed.issue = PlacementIssue::NotOnExterior;
            return placed;
        }
    } else {
        const BetweenRooms& between = std::get<BetweenRooms>(opening.where);
        const int a = findRoom(plan, between.rooms[0]);
        const int b = findRoom(plan, between.rooms[1]);
        if (a == -1 || b == -1) {
            placed.issue = PlacementIssue::UnknownRoom;
            return placed;
        }
        wall = sharedWall(plan.walls, a, b);
        if (wall == -1) {
            placed.issue = PlacementIssue::NoSharedWall;
            return placed;
        }
    }

    const WallSegment& w = plan.walls[static_cast<std::size_t>(wall)];
    const double center = w.from + opening.pos * (w.to - w.from);
    placed.wall = wall;
    placed.from = center - 0.5 * opening.width;
    placed.to = center + 0.5 * opening.width;
    if (placed.from < w.from - kGeometryTolerance || placed.to > w.to + kGeometryTolerance) {
        placed.issue = PlacementIssue::OutOfRange;
    }
    return placed;
}

void putEnds(json& out, Orientation orientation, double at, double from, double to, LengthUnit unit)
{
    const bool horizontal = orientation == Orientation::Horizontal;
    out["x0"] = toOutputLength(horizontal ? from : at, unit);
    out["y0"] = toOutputLength(horizontal ? at : from, unit);
    out["x1"] = toOutputLength(horizontal ? to : at, unit);
    out["y1"] = toOutputLength(horizontal ? at : to, unit);
}

}

bool WallSegment::exterior() const
{
    return low == -1 || high == -1;
}

double WallSegment::length() const
{
    return to - from;
}

RealizedPlan realize(const Design& design)
{
    if (design.layout.empty()) {
        throw std::logic_error("realize needs a layout with at least one node");
    }
    RealizedPlan plan;
    std::vector<char> visited(design.layout.size(), 0);
    walk(design, 0, design.footprint, "/layout", visited, plan.rooms);
    plan.walls = buildWalls(plan.rooms);
    plan.openings.reserve(design.openings.size());
    for (const Opening& opening : design.openings) {
        plan.openings.push_back(place(opening, plan));
    }
    return plan;
}

int findRoom(const RealizedPlan& plan, const std::string& id)
{
    for (std::size_t n = 0; n < plan.rooms.size(); ++n) {
        if (plan.rooms[n].id == id) {
            return static_cast<int>(n);
        }
    }
    return -1;
}

json toJson(const RealizedPlan& plan, const Design& design)
{
    const LengthUnit unit = design.units;

    json rooms = json::array();
    for (const RealizedRoom& room : plan.rooms) {
        rooms.push_back({
            {"id", room.id},
            {"type", spelling(room.type)},
            {"path", room.path},
            {"x", toOutputLength(room.rect.x0, unit)},
            {"y", toOutputLength(room.rect.y0, unit)},
            {"w", toOutputLength(room.rect.width(), unit)},
            {"d", toOutputLength(room.rect.depth(), unit)},
            {"area", toOutputArea(room.rect.area(), unit)},
        });
    }

    json walls = json::array();
    for (const WallSegment& wall : plan.walls) {
        json entry = {
            {"exterior", wall.exterior()},
            {"side", wall.side ? json(spelling(*wall.side)) : json(nullptr)},
            {"rooms", json::array()},
        };
        putEnds(entry, wall.orientation, wall.at, wall.from, wall.to, unit);
        for (const int room : {wall.low, wall.high}) {
            if (room != -1) {
                entry["rooms"].push_back(plan.rooms[static_cast<std::size_t>(room)].id);
            }
        }
        walls.push_back(std::move(entry));
    }

    json openings = json::array();
    for (std::size_t n = 0; n < plan.openings.size(); ++n) {
        const PlacedOpening& placed = plan.openings[n];
        const Opening& opening = design.openings[n];
        json entry = {
            {"id", opening.id},
            {"kind", spelling(opening.kind)},
            {"placed", placed.issue == PlacementIssue::None},
        };
        if (placed.issue == PlacementIssue::None) {
            const WallSegment& wall = plan.walls[static_cast<std::size_t>(placed.wall)];
            entry["wall"] = placed.wall;
            putEnds(entry, wall.orientation, wall.at, placed.from, placed.to, unit);
        } else {
            for (const char* key : {"wall", "x0", "y0", "x1", "y1"}) {
                entry[key] = nullptr;
            }
        }
        openings.push_back(std::move(entry));
    }

    const Rect& f = design.footprint;
    return json{
        {"units", spelling(unit)},
        {"footprint",
         {
             {"x", toOutputLength(f.x0, unit)},
             {"y", toOutputLength(f.y0, unit)},
             {"w", toOutputLength(f.width(), unit)},
             {"d", toOutputLength(f.depth(), unit)},
         }},
        {"rooms", std::move(rooms)},
        {"walls", std::move(walls)},
        {"openings", std::move(openings)},
    };
}

}

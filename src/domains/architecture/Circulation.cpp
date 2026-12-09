#include "domains/architecture/Circulation.h"

#include <cmath>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <limits>
#include <queue>
#include <stdexcept>
#include <utility>
#include <variant>

namespace morphogen::architecture {

namespace {

Point2 center(const Rect& rect)
{
    return {0.5 * (rect.x0 + rect.x1), 0.5 * (rect.y0 + rect.y1)};
}

Point2 midpoint(const WallSegment& wall, const PlacedOpening& placed)
{
    const double along = 0.5 * (placed.from + placed.to);
    if (wall.orientation == Orientation::Horizontal) {
        return {along, wall.at};
    }
    return {wall.at, along};
}

double distance(Point2 a, Point2 b)
{
    return std::hypot(a.x - b.x, a.y - b.y);
}

bool isEntryDoor(const Opening& opening, const Design& design)
{
    return opening.kind == OpeningKind::Door && opening.id == design.entry &&
           std::holds_alternative<OnExterior>(opening.where);
}

}

CirculationGraph buildCirculationGraph(const Design& design, const RealizedPlan& plan)
{
    CirculationGraph graph;
    graph.roomCount = static_cast<int>(plan.rooms.size());
    std::vector<std::vector<int>> members(plan.rooms.size());
    for (std::size_t n = 0; n < plan.rooms.size(); ++n) {
        graph.points.push_back(center(plan.rooms[n].rect));
        members[n].push_back(static_cast<int>(n));
    }

    for (std::size_t n = 0; n < design.openings.size(); ++n) {
        const Opening& opening = design.openings[n];
        const PlacedOpening& placed = plan.openings[n];
        if (opening.kind != OpeningKind::Door || placed.issue != PlacementIssue::None) {
            continue;
        }
        const WallSegment& wall = plan.walls[static_cast<std::size_t>(placed.wall)];
        const int node = static_cast<int>(graph.points.size());
        graph.points.push_back(midpoint(wall, placed));
        for (const int room : {wall.low, wall.high}) {
            if (room != -1) {
                members[static_cast<std::size_t>(room)].push_back(node);
            }
        }
        if (graph.entryNode == -1 && isEntryDoor(opening, design)) {
            graph.entryNode = node;
        }
    }

    graph.edges.resize(graph.points.size());
    for (const std::vector<int>& room : members) {
        for (std::size_t i = 0; i < room.size(); ++i) {
            for (std::size_t j = i + 1; j < room.size(); ++j) {
                const int a = room[i];
                const int b = room[j];
                const double length = distance(graph.points[static_cast<std::size_t>(a)],
                                               graph.points[static_cast<std::size_t>(b)]);
                graph.edges[static_cast<std::size_t>(a)].push_back({b, length});
                graph.edges[static_cast<std::size_t>(b)].push_back({a, length});
            }
        }
    }
    return graph;
}

std::vector<double> shortestDistances(const CirculationGraph& graph, int source)
{
    if (source < 0 || static_cast<std::size_t>(source) >= graph.edges.size()) {
        throw std::invalid_argument("shortestDistances: source node out of range");
    }
    std::vector<double> dist(graph.edges.size(), std::numeric_limits<double>::infinity());
    using Entry = std::pair<double, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> pending;
    dist[static_cast<std::size_t>(source)] = 0.0;
    pending.push({0.0, source});
    while (!pending.empty()) {
        const auto [d, node] = pending.top();
        pending.pop();
        if (d > dist[static_cast<std::size_t>(node)]) {
            continue;
        }
        for (const GraphEdge& edge : graph.edges[static_cast<std::size_t>(node)]) {
            const double candidate = d + edge.length;
            if (candidate < dist[static_cast<std::size_t>(edge.to)]) {
                dist[static_cast<std::size_t>(edge.to)] = candidate;
                pending.push({candidate, edge.to});
            }
        }
    }
    return dist;
}

}

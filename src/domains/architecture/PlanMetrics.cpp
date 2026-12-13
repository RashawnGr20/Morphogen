#include "domains/architecture/PlanMetrics.h"

#include "domains/architecture/Circulation.h"
#include "domains/architecture/DesignIO.h"
#include "domains/architecture/Rules.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace morphogen::architecture {

namespace {

std::map<std::string, int> idCounts(const RealizedPlan& plan)
{
    std::map<std::string, int> counts;
    for (const RealizedRoom& room : plan.rooms) {
        ++counts[room.id];
    }
    return counts;
}

double nearestOfType(const std::vector<double>& dist, const RealizedPlan& plan, RoomType type)
{
    double best = std::numeric_limits<double>::infinity();
    for (std::size_t n = 0; n < plan.rooms.size(); ++n) {
        if (plan.rooms[n].type == type) {
            best = std::min(best, dist[n]);
        }
    }
    return best;
}

}

void addGeometryMetrics(Metrics& out, const Design& design, const RealizedPlan& plan)
{
    const LengthUnit unit = design.units;
    const std::string length = spelling(unit);
    const std::string area = length + "2";

    double totalArea = 0.0;
    double minDim = 0.0;
    bool first = true;
    for (const RealizedRoom& room : plan.rooms) {
        totalArea += room.rect.area();
        const double shortSide = std::min(room.rect.width(), room.rect.depth());
        minDim = first ? shortSide : std::min(minDim, shortSide);
        first = false;
    }
    out.add("total_area", toOutputArea(totalArea, unit), area);
    out.add("lot_coverage", design.footprint.area() / (design.site.lot.w * design.site.lot.d), "1");
    if (!first) {
        out.add("geometry.min_room_dim", toOutputLength(minDim, unit), length);
    }

    const std::vector<double> roomWindowArea = roomWindowAreas(design, plan);
    out.add("geometry.window_area", toOutputArea(windowArea(design), unit), area);

    const std::map<std::string, int> counts = idCounts(plan);
    for (std::size_t n = 0; n < plan.rooms.size(); ++n) {
        const RealizedRoom& room = plan.rooms[n];
        if (counts.at(room.id) != 1) {
            continue;
        }
        const double w = room.rect.width();
        const double d = room.rect.depth();
        const std::string prefix = "rooms." + room.id + ".";
        out.add(prefix + "area", toOutputArea(room.rect.area(), unit), area);
        out.add(prefix + "aspect", std::max(w, d) / std::min(w, d), "1");
        out.add(prefix + "glazing_ratio", roomWindowArea[n] / room.rect.area(), "1");
    }

    for (std::size_t t = 0; t < kRoomTypeCount; ++t) {
        const RoomType type = static_cast<RoomType>(t);
        const auto count =
            std::count_if(plan.rooms.begin(), plan.rooms.end(),
                          [type](const RealizedRoom& room) { return room.type == type; });
        out.add(std::string("count.") + spelling(type), static_cast<double>(count), "count");
    }
}

void addGlazingRuleMetrics(Metrics& out, const Design& design, const RealizedPlan& plan)
{
    const std::vector<double> windows = roomWindowAreas(design, plan);
    double below = 0.0;
    double minHabitable = std::numeric_limits<double>::infinity();
    for (std::size_t n = 0; n < plan.rooms.size(); ++n) {
        const RealizedRoom& room = plan.rooms[n];
        const double ratio = windows[n] / room.rect.area();
        if (ratio < minimumGlazing(room.type) - kGlazingTolerance) {
            below += 1.0;
        }
        if (isHabitable(room.type)) {
            minHabitable = std::min(minHabitable, ratio);
        }
    }
    out.add("glazing.rooms_below_min", below, "count");
    if (std::isfinite(minHabitable)) {
        out.add("glazing.min_habitable_ratio", minHabitable, "1");
    }
}

void addCirculationMetrics(Metrics& out, const Design& design, const RealizedPlan& plan)
{
    const LengthUnit unit = design.units;
    const std::string length = spelling(unit);
    const CirculationGraph graph = buildCirculationGraph(design, plan);

    std::vector<double> fromEntry(plan.rooms.size(), std::numeric_limits<double>::infinity());
    if (graph.entryNode != -1) {
        const std::vector<double> dist = shortestDistances(graph, graph.entryNode);
        std::copy(dist.begin(), dist.begin() + graph.roomCount, fromEntry.begin());
    }
    const bool allReached =
        std::all_of(fromEntry.begin(), fromEntry.end(), [](double d) { return std::isfinite(d); });
    out.add("reachable_from_entry", allReached ? 1.0 : 0.0, "1");

    const std::map<std::string, int> counts = idCounts(plan);
    for (std::size_t n = 0; n < plan.rooms.size(); ++n) {
        const RealizedRoom& room = plan.rooms[n];
        if (counts.at(room.id) == 1 && std::isfinite(fromEntry[n])) {
            out.add("circulation.entry_to." + room.id, toOutputLength(fromEntry[n], unit), length);
        }
    }

    double kitchenToDining = std::numeric_limits<double>::infinity();
    for (std::size_t n = 0; n < plan.rooms.size(); ++n) {
        if (plan.rooms[n].type == RoomType::Kitchen) {
            const std::vector<double> dist = shortestDistances(graph, static_cast<int>(n));
            kitchenToDining =
                std::min(kitchenToDining, nearestOfType(dist, plan, RoomType::Dining));
        }
    }
    if (std::isfinite(kitchenToDining)) {
        out.add("circulation.kitchen_to_dining", toOutputLength(kitchenToDining, unit), length);
    }

    for (std::size_t n = 0; n < plan.rooms.size(); ++n) {
        const RealizedRoom& room = plan.rooms[n];
        if (room.type != RoomType::Bedroom || counts.at(room.id) != 1) {
            continue;
        }
        const std::vector<double> dist = shortestDistances(graph, static_cast<int>(n));
        const double toBath = nearestOfType(dist, plan, RoomType::Bathroom);
        if (std::isfinite(toBath)) {
            out.add("circulation.bed_to_bath." + room.id, toOutputLength(toBath, unit), length);
        }
    }
}

void addCostMetrics(Metrics& out, const Design& design, const RealizedPlan& plan,
                    const CostModel& cost)
{
    double floorArea = 0.0;
    for (const RealizedRoom& room : plan.rooms) {
        floorArea += room.rect.area();
    }
    const double wetWall = wetWallLength(plan);
    out.add("geometry.wet_wall_length", toOutputLength(wetWall, design.units),
            spelling(design.units));
    out.add("cost.estimate", estimateCost(cost, floorArea, wetWall, windowArea(design)),
            cost.currency);
}

Metrics computeMetrics(const Design& design, const RealizedPlan& plan, const CostModel& cost)
{
    Metrics metrics;
    addGeometryMetrics(metrics, design, plan);
    addGlazingRuleMetrics(metrics, design, plan);
    addCirculationMetrics(metrics, design, plan);
    addCostMetrics(metrics, design, plan, cost);
    return metrics;
}

}

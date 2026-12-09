#include "domains/architecture/PlanMetrics.h"

#include "domains/architecture/DesignIO.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <variant>
#include <vector>

namespace morphogen::architecture {

namespace {

double windowAreaOf(const Opening& opening)
{
    return opening.width * (opening.head - opening.sill);
}

std::map<std::string, int> idCounts(const RealizedPlan& plan)
{
    std::map<std::string, int> counts;
    for (const RealizedRoom& room : plan.rooms) {
        ++counts[room.id];
    }
    return counts;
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

    std::vector<double> roomWindowArea(plan.rooms.size(), 0.0);
    double totalWindowArea = 0.0;
    for (const Opening& opening : design.openings) {
        if (opening.kind != OpeningKind::Window) {
            continue;
        }
        totalWindowArea += windowAreaOf(opening);
        if (const OnExterior* outside = std::get_if<OnExterior>(&opening.where)) {
            const int room = findRoom(plan, outside->room);
            if (room != -1) {
                roomWindowArea[static_cast<std::size_t>(room)] += windowAreaOf(opening);
            }
        }
    }
    out.add("geometry.window_area", toOutputArea(totalWindowArea, unit), area);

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

}

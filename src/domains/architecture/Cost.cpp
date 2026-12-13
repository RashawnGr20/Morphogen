#include "domains/architecture/Cost.h"

#include "core/JsonReader.h"
#include "domains/architecture/Rules.h"

#include <cstddef>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace morphogen::architecture {

namespace {

bool isRoomWet(const RealizedPlan& plan, int room)
{
    return room != -1 && isWetRoom(plan.rooms[static_cast<std::size_t>(room)].type);
}

bool isCurrencyWord(const std::string& text)
{
    if (text.empty()) {
        return false;
    }
    for (const char c : text) {
        if (c < 'a' || c > 'z') {
            return false;
        }
    }
    return true;
}

void readRate(JsonReader& reader, const char* key, double& out)
{
    const std::string hint = std::string("write \"") + key + "\": a number >= 0, in SI units";
    if (reader.number(key, out, Need::Required, hint) == ReadStatus::Ok && out < 0.0) {
        reader.report("INVALID_VALUE", key, std::string(key) + " is negative", hint);
    }
}

}

CostModel placeholderCostModel()
{
    return {kPlaceholderAreaRatePerM2, kPlaceholderWetWallRatePerM, kPlaceholderWindowRatePerM2,
            kPlaceholderCurrency};
}

ParsedCostModel parseCostModel(const nlohmann::json& document)
{
    ParsedCostModel result;
    std::vector<Diagnostic>& errors = result.errors;
    if (!expectObject(document, "", "a cost file must be a JSON object",
                      "see tests/data/architecture/cost_placeholder.json", errors)) {
        return result;
    }
    JsonReader reader(document, "", errors);
    reader.allowOnly({"schema_version", "kind", "note", "currency", "area_rate_per_m2",
                      "wet_wall_rate_per_m", "window_rate_per_m2"});

    long long version = 0;
    if (reader.integer("schema_version", version, Need::Required, "write \"schema_version\": 1") ==
            ReadStatus::Ok &&
        version != kCostSchemaVersion) {
        reader.report("UNSUPPORTED_SCHEMA_VERSION", "schema_version",
                      "schema_version " + std::to_string(version) + " is not supported",
                      "this engine reads cost files with schema_version 1");
    }

    const std::string kindHint = "write \"kind\": \"architecture_cost\"";
    std::string kind;
    if (reader.string("kind", kind, Need::Required, kindHint) == ReadStatus::Ok &&
        kind != "architecture_cost") {
        reader.report("INVALID_VALUE", "kind", "kind \"" + kind + "\" is not a cost file",
                      kindHint);
    }

    std::string note;
    reader.string("note", note, Need::Optional, "note is free text");

    CostModel model;
    const std::string currencyHint = "currency is a lowercase word such as \"usd\"";
    if (reader.string("currency", model.currency, Need::Required, currencyHint) == ReadStatus::Ok &&
        !isCurrencyWord(model.currency)) {
        reader.report("INVALID_VALUE", "currency",
                      "currency \"" + model.currency + "\" is not a lowercase word", currencyHint);
    }
    readRate(reader, "area_rate_per_m2", model.areaRatePerM2);
    readRate(reader, "wet_wall_rate_per_m", model.wetWallRatePerM);
    readRate(reader, "window_rate_per_m2", model.windowRatePerM2);

    if (errors.empty()) {
        result.model = std::move(model);
    }
    return result;
}

bool isWetRoom(RoomType type)
{
    return type == RoomType::Kitchen || type == RoomType::Bathroom || type == RoomType::Laundry;
}

double wetWallLength(const RealizedPlan& plan)
{
    double total = 0.0;
    for (const WallSegment& wall : plan.walls) {
        if (isRoomWet(plan, wall.low) || isRoomWet(plan, wall.high)) {
            total += wall.length();
        }
    }
    return total;
}

double windowArea(const Opening& window)
{
    return window.width * (window.head - window.sill);
}

double windowArea(const Design& design)
{
    double total = 0.0;
    for (const Opening& opening : design.openings) {
        if (opening.kind == OpeningKind::Window) {
            total += windowArea(opening);
        }
    }
    return total;
}

std::vector<double> roomWindowAreas(const Design& design, const RealizedPlan& plan)
{
    std::vector<double> areas(plan.rooms.size(), 0.0);
    for (const Opening& opening : design.openings) {
        if (opening.kind != OpeningKind::Window) {
            continue;
        }
        if (const OnExterior* outside = std::get_if<OnExterior>(&opening.where)) {
            const int room = findRoom(plan, outside->room);
            if (room != -1) {
                areas[static_cast<std::size_t>(room)] += windowArea(opening);
            }
        }
    }
    return areas;
}

double estimateCost(const CostModel& cost, double floorAreaM2, double wetWallM, double windowAreaM2)
{
    return floorAreaM2 * cost.areaRatePerM2 + wetWallM * cost.wetWallRatePerM +
           windowAreaM2 * cost.windowRatePerM2;
}

}

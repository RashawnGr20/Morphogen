#include "domains/architecture/DesignIO.h"

#include "core/JsonReader.h"
#include "domains/architecture/Rules.h"

#include <cmath>
#include <cstddef>
#include <string>
#include <utility>

namespace morphogen::architecture {

namespace {

using nlohmann::json;

constexpr int kMaxDepth = kMaxRooms - 1;
constexpr double kOutputScale = 1e6;

const char* const kNodeHint = "a split node has split, ratio, a, b; a room node has id, type";
const char* const kIdHint =
    "ids use lowercase letters, digits and _, e.g. \"bed1\" or \"living_room\"";

std::string inQuotes(const std::string& text)
{
    return "\"" + text + "\"";
}

std::string numberText(double value)
{
    return json(value).dump();
}

bool isValidId(const std::string& id)
{
    if (id.empty()) {
        return false;
    }
    for (const char c : id) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok) {
            return false;
        }
    }
    return true;
}

std::string roomTypeList()
{
    std::string text;
    for (std::size_t n = 0; n < kRoomTypeCount; ++n) {
        if (n > 0) {
            text += ", ";
        }
        text += spelling(static_cast<RoomType>(n));
    }
    return text;
}

enum class Range
{
    Positive,
    NonNegative,
    Any
};

class DesignParser
{
  public:
    explicit DesignParser(std::vector<Diagnostic>& errors) : errors_(errors)
    {}

    Design parse(const json& document)
    {
        Design design;
        JsonReader top(document, "", errors_);
        top.allowOnly({"schema_version", "domain", "units", "site", "footprint", "ceiling_height",
                       "layout", "openings", "entry"});

        long long version = 0;
        if (top.integer("schema_version", version, Need::Required, "write \"schema_version\": 1") ==
                ReadStatus::Ok &&
            version != kDesignSchemaVersion) {
            top.report("UNSUPPORTED_SCHEMA_VERSION", "schema_version",
                       "schema_version " + std::to_string(version) + " is not supported",
                       "this engine reads designs with schema_version 1");
        }

        std::string domain;
        if (top.string("domain", domain, Need::Required, "write \"domain\": \"architecture\"") ==
                ReadStatus::Ok &&
            domain != "architecture") {
            top.report("INVALID_VALUE", "domain",
                       "domain " + inQuotes(domain) + " is not supported",
                       "this design format is for \"domain\": \"architecture\"");
        }

        std::string units;
        const char* unitsHint = "units must be \"ft\" or \"m\"";
        if (top.string("units", units, Need::Required, unitsHint) == ReadStatus::Ok) {
            if (const auto unit = lengthUnitFromSpelling(units)) {
                design.units = *unit;
                unitsKnown_ = true;
            } else {
                top.report("INVALID_VALUE", "units", "unknown units " + inQuotes(units), unitsHint);
            }
        }
        units_ = design.units;

        if (const json* site = top.object("site", Need::Required,
                                          "site holds lot, setbacks, north_deg, latitude_deg")) {
            parseSite(*site, top.pathOf("site"), design.site);
        }
        if (const json* footprint =
                top.object("footprint", Need::Required, "footprint holds x, y, w, d")) {
            parseFootprint(*footprint, top.pathOf("footprint"), design.footprint);
        }
        readLength(top, "ceiling_height", design.ceilingHeight, Range::Positive);

        if (const json* layout =
                top.object("layout", Need::Required, "layout is the root split or room node")) {
            int rooms = 0;
            parseNode(*layout, top.pathOf("layout"), 0, design.layout, rooms);
            if (rooms > kMaxRooms) {
                addDiagnostic(errors_, "INVALID_VALUE", top.pathOf("layout"),
                              "the layout has " + std::to_string(rooms) + " rooms",
                              "a design has at most " + std::to_string(kMaxRooms) + " rooms");
            }
        }

        if (const json* openings =
                top.array("openings", Need::Required, "openings lists windows and doors")) {
            for (std::size_t n = 0; n < openings->size(); ++n) {
                parseOpening((*openings)[n], top.pathOf("openings") + "/" + std::to_string(n),
                             design.openings);
            }
        }

        top.string("entry", design.entry, Need::Required, "entry is the id of an exterior door");
        return design;
    }

  private:
    std::string unitText() const
    {
        return unitsKnown_ ? std::string(spelling(units_)) : std::string("the design's units");
    }

    void readLength(JsonReader& reader, const char* key, double& out, Range range)
    {
        double value = 0.0;
        const std::string hint = std::string(key) + " is a length in " + unitText();
        if (reader.number(key, value, Need::Required, hint) != ReadStatus::Ok) {
            return;
        }
        if (range == Range::Positive && !(value > 0.0)) {
            reader.report("INVALID_VALUE", key,
                          std::string(key) + " must be greater than 0, got " + numberText(value),
                          hint);
        } else if (range == Range::NonNegative && value < 0.0) {
            reader.report("INVALID_VALUE", key,
                          std::string(key) + " must not be negative, got " + numberText(value),
                          hint);
        }
        out = toMeters(value, units_);
    }

    void readAngle(JsonReader& reader, const char* key, double& out, double low, double high,
                   bool highIncluded, const std::string& hint)
    {
        double value = 0.0;
        if (reader.number(key, value, Need::Required, hint) != ReadStatus::Ok) {
            return;
        }
        const bool inRange = value >= low && (highIncluded ? value <= high : value < high);
        if (!inRange) {
            reader.report("INVALID_VALUE", key,
                          std::string(key) + " is out of range, got " + numberText(value), hint);
        }
        out = value;
    }

    void parseSite(const json& site, const std::string& path, Site& out)
    {
        JsonReader reader(site, path, errors_);
        reader.allowOnly({"lot", "setbacks", "north_deg", "latitude_deg"});
        if (const json* lot = reader.object("lot", Need::Required, "lot holds w and d")) {
            JsonReader lotReader(*lot, reader.pathOf("lot"), errors_);
            lotReader.allowOnly({"w", "d"});
            readLength(lotReader, "w", out.lot.w, Range::Positive);
            readLength(lotReader, "d", out.lot.d, Range::Positive);
        }
        if (const json* setbacks = reader.object("setbacks", Need::Required,
                                                 "setbacks holds front, rear, left, right")) {
            JsonReader setbackReader(*setbacks, reader.pathOf("setbacks"), errors_);
            setbackReader.allowOnly({"front", "rear", "left", "right"});
            readLength(setbackReader, "front", out.setbacks.front, Range::NonNegative);
            readLength(setbackReader, "rear", out.setbacks.rear, Range::NonNegative);
            readLength(setbackReader, "left", out.setbacks.left, Range::NonNegative);
            readLength(setbackReader, "right", out.setbacks.right, Range::NonNegative);
        }
        readAngle(reader, "north_deg", out.northDeg, 0.0, 360.0, false,
                  "north_deg is the compass bearing of the lot's +y axis, from 0 up to but not "
                  "including 360");
        readAngle(reader, "latitude_deg", out.latitudeDeg, -90.0, 90.0, true,
                  "latitude_deg is from -90 (south pole) to 90 (north pole)");
    }

    void parseFootprint(const json& footprint, const std::string& path, Rect& out)
    {
        JsonReader reader(footprint, path, errors_);
        reader.allowOnly({"x", "y", "w", "d"});
        double x = 0.0;
        double y = 0.0;
        double w = 0.0;
        double d = 0.0;
        readLength(reader, "x", x, Range::Any);
        readLength(reader, "y", y, Range::Any);
        readLength(reader, "w", w, Range::Positive);
        readLength(reader, "d", d, Range::Positive);
        out = Rect{x, y, x + w, y + d};
    }

    int parseNode(const json& node, const std::string& path, int depth,
                  std::vector<LayoutNode>& layout, int& rooms)
    {
        if (depth > kMaxDepth) {
            addDiagnostic(errors_, "INVALID_VALUE", path,
                          "the layout is nested deeper than " + std::to_string(kMaxDepth) +
                              " levels",
                          "a design has at most " + std::to_string(kMaxRooms) + " rooms");
            return -1;
        }
        JsonReader reader(node, path, errors_);
        if (reader.has("split")) {
            return parseSplit(reader, depth, layout, rooms);
        }
        return parseRoom(reader, layout, rooms);
    }

    int parseSplit(JsonReader& reader, int depth, std::vector<LayoutNode>& layout, int& rooms)
    {
        reader.allowOnly({"split", "ratio", "a", "b"}, kNodeHint);
        const int index = static_cast<int>(layout.size());
        layout.push_back(Split{});
        Split split;

        std::string axis;
        const char* axisHint = "split must be \"x\" or \"y\"";
        if (reader.string("split", axis, Need::Required, axisHint) == ReadStatus::Ok) {
            if (const auto parsed = splitAxisFromSpelling(axis)) {
                split.axis = *parsed;
            } else {
                reader.report("INVALID_VALUE", "split", "unknown split " + inQuotes(axis),
                              axisHint);
            }
        }

        const char* ratioHint = "ratio is the fraction of the parent given to a, e.g. 0.4";
        if (reader.number("ratio", split.ratio, Need::Required, ratioHint) == ReadStatus::Ok &&
            !(split.ratio > 0.0 && split.ratio < 1.0)) {
            reader.report("BAD_RATIO", "ratio",
                          "ratio " + numberText(split.ratio) + " is not between 0 and 1",
                          ratioHint);
        }

        const char* childHint = "a split node needs both a and b";
        if (const json* a = reader.object("a", Need::Required, childHint)) {
            split.a = parseNode(*a, reader.pathOf("a"), depth + 1, layout, rooms);
        }
        if (const json* b = reader.object("b", Need::Required, childHint)) {
            split.b = parseNode(*b, reader.pathOf("b"), depth + 1, layout, rooms);
        }
        layout[static_cast<std::size_t>(index)] = split;
        return index;
    }

    int parseRoom(JsonReader& reader, std::vector<LayoutNode>& layout, int& rooms)
    {
        reader.allowOnly({"id", "type"}, kNodeHint);
        Room room;
        readId(reader, room.id);

        std::string type;
        const std::string typeHint = "room types are: " + roomTypeList();
        if (reader.string("type", type, Need::Required, typeHint) == ReadStatus::Ok) {
            if (const auto parsed = roomTypeFromSpelling(type)) {
                room.type = *parsed;
            } else {
                reader.report("INVALID_VALUE", "type", "unknown room type " + inQuotes(type),
                              typeHint);
            }
        }
        ++rooms;
        layout.push_back(std::move(room));
        return static_cast<int>(layout.size()) - 1;
    }

    void readId(JsonReader& reader, std::string& id)
    {
        if (reader.string("id", id, Need::Required, kIdHint) == ReadStatus::Ok && !isValidId(id)) {
            reader.report("INVALID_VALUE", "id",
                          "id " + inQuotes(id) + " may only use lowercase letters, digits and _",
                          kIdHint);
        }
    }

    void readSide(JsonReader& reader, Side& side)
    {
        std::string text;
        const char* hint = "side must be \"front\", \"rear\", \"left\" or \"right\"";
        if (reader.string("side", text, Need::Required, hint) == ReadStatus::Ok) {
            if (const auto parsed = sideFromSpelling(text)) {
                side = *parsed;
            } else {
                reader.report("INVALID_VALUE", "side", "unknown side " + inQuotes(text), hint);
            }
        }
    }

    void parseOpening(const json& value, const std::string& path, std::vector<Opening>& out)
    {
        if (!expectObject(value, path, "an opening must be an object",
                          "write {\"id\": \"w1\", \"kind\": \"window\", ...}", errors_)) {
            return;
        }
        JsonReader reader(value, path, errors_);
        Opening opening;

        std::string kind;
        const char* kindHint = "kind must be \"window\" or \"door\"";
        if (reader.string("kind", kind, Need::Required, kindHint) != ReadStatus::Ok) {
            return;
        }
        const auto parsedKind = openingKindFromSpelling(kind);
        if (!parsedKind) {
            reader.report("INVALID_VALUE", "kind", "unknown kind " + inQuotes(kind), kindHint);
            return;
        }
        opening.kind = *parsedKind;

        if (opening.kind == OpeningKind::Window) {
            reader.allowOnly({"id", "kind", "room", "side", "pos", "width", "sill", "head"},
                             "a window has id, kind, room, side, pos, width, sill, head");
            parseExterior(reader, opening);
            readLength(reader, "sill", opening.sill, Range::Any);
            readLength(reader, "head", opening.head, Range::Any);
        } else if (reader.has("room") && reader.has("between")) {
            reader.reportHere("INVALID_VALUE", "a door cannot have both room and between",
                              "an exterior door has room and side; an interior door has between");
            return;
        } else if (reader.has("between")) {
            reader.allowOnly({"id", "kind", "between", "pos", "width"},
                             "an interior door has id, kind, between, pos, width");
            readId(reader, opening.id);
            opening.where = parseBetween(reader);
        } else if (reader.has("room")) {
            reader.allowOnly({"id", "kind", "room", "side", "pos", "width", "to"},
                             "an exterior door has id, kind, room, side, pos, width and optionally "
                             "to");
            parseExterior(reader, opening);
            std::string to;
            if (reader.string("to", to, Need::Optional, "") == ReadStatus::Ok && to != "exterior") {
                reader.report("INVALID_VALUE", "to", "to must be \"exterior\", got " + inQuotes(to),
                              "to is optional; a door with room and side always leads outside");
            }
        } else {
            reader.reportHere("INVALID_VALUE", "a door needs either room and side, or between",
                              "an exterior door has room and side; an interior door has between");
            return;
        }

        reader.number("pos", opening.pos, Need::Required,
                      "pos is the fraction along the wall from its low-coordinate end, e.g. 0.5");
        readLength(reader, "width", opening.width, Range::Positive);
        out.push_back(std::move(opening));
    }

    void parseExterior(JsonReader& reader, Opening& opening)
    {
        readId(reader, opening.id);
        OnExterior where;
        reader.string("room", where.room, Need::Required, "room is the id of the room it opens");
        readSide(reader, where.side);
        opening.where = std::move(where);
    }

    BetweenRooms parseBetween(JsonReader& reader)
    {
        BetweenRooms between;
        const char* hint = "write \"between\": [\"entry\", \"living\"]";
        const json* list = reader.array("between", Need::Required, hint);
        if (list == nullptr) {
            return between;
        }
        if (list->size() != 2) {
            reader.report("INVALID_VALUE", "between",
                          "between must name exactly 2 rooms, got " + std::to_string(list->size()),
                          hint);
            return between;
        }
        bool bothStrings = true;
        for (std::size_t n = 0; n < 2; ++n) {
            const json& item = (*list)[n];
            if (!item.is_string()) {
                addDiagnostic(
                    errors_, "INVALID_TYPE", reader.pathOf("between") + "/" + std::to_string(n),
                    std::string("a room id must be a string, got ") + item.type_name(), hint);
                bothStrings = false;
                continue;
            }
            between.rooms[n] = item.get<std::string>();
        }
        if (bothStrings && between.rooms[0] == between.rooms[1]) {
            reader.report("INVALID_VALUE", "between",
                          "a door cannot connect " + inQuotes(between.rooms[0]) + " to itself",
                          "name two different rooms");
        }
        return between;
    }

    std::vector<Diagnostic>& errors_;
    LengthUnit units_ = LengthUnit::Meters;
    bool unitsKnown_ = false;
};

json nodeJson(const Design& design, int index)
{
    const LayoutNode& node = design.layout.at(static_cast<std::size_t>(index));
    if (const Room* room = std::get_if<Room>(&node)) {
        return json{{"id", room->id}, {"type", spelling(room->type)}};
    }
    const Split& split = std::get<Split>(node);
    return json{
        {"split", spelling(split.axis)},
        {"ratio", split.ratio},
        {"a", nodeJson(design, split.a)},
        {"b", nodeJson(design, split.b)},
    };
}

json openingJson(const Opening& opening, LengthUnit unit)
{
    json out = {
        {"id", opening.id},
        {"kind", spelling(opening.kind)},
        {"pos", opening.pos},
        {"width", toOutputLength(opening.width, unit)},
    };
    if (const OnExterior* outside = std::get_if<OnExterior>(&opening.where)) {
        out["room"] = outside->room;
        out["side"] = spelling(outside->side);
        if (opening.kind == OpeningKind::Door) {
            out["to"] = "exterior";
        }
    } else {
        const BetweenRooms& between = std::get<BetweenRooms>(opening.where);
        out["between"] = {between.rooms[0], between.rooms[1]};
    }
    if (opening.kind == OpeningKind::Window) {
        out["sill"] = toOutputLength(opening.sill, unit);
        out["head"] = toOutputLength(opening.head, unit);
    }
    return out;
}

double roundForOutput(double value)
{
    const double rounded = std::round(value * kOutputScale) / kOutputScale;
    return rounded == 0.0 ? 0.0 : rounded;
}

}

double toOutputLength(double meters, LengthUnit unit)
{
    return roundForOutput(fromMeters(meters, unit));
}

double toOutputArea(double squareMeters, LengthUnit unit)
{
    return roundForOutput(fromMeters(fromMeters(squareMeters, unit), unit));
}

ParsedDesign parseDesign(const json& document)
{
    ParsedDesign result;
    if (!expectObject(document, "", "a design must be a JSON object",
                      "write {\"schema_version\": 1, \"domain\": \"architecture\", ...}",
                      result.errors)) {
        return result;
    }
    DesignParser parser(result.errors);
    Design design = parser.parse(document);
    if (result.errors.empty()) {
        result.design = std::move(design);
    }
    return result;
}

json toJson(const Design& design)
{
    const LengthUnit unit = design.units;
    const Site& site = design.site;
    json openings = json::array();
    for (const Opening& opening : design.openings) {
        openings.push_back(openingJson(opening, unit));
    }
    return json{
        {"schema_version", kDesignSchemaVersion},
        {"domain", "architecture"},
        {"units", spelling(unit)},
        {"site",
         {
             {"lot",
              {{"w", toOutputLength(site.lot.w, unit)}, {"d", toOutputLength(site.lot.d, unit)}}},
             {"setbacks",
              {
                  {"front", toOutputLength(site.setbacks.front, unit)},
                  {"rear", toOutputLength(site.setbacks.rear, unit)},
                  {"left", toOutputLength(site.setbacks.left, unit)},
                  {"right", toOutputLength(site.setbacks.right, unit)},
              }},
             {"north_deg", site.northDeg},
             {"latitude_deg", site.latitudeDeg},
         }},
        {"footprint",
         {
             {"x", toOutputLength(design.footprint.x0, unit)},
             {"y", toOutputLength(design.footprint.y0, unit)},
             {"w", toOutputLength(design.footprint.width(), unit)},
             {"d", toOutputLength(design.footprint.depth(), unit)},
         }},
        {"ceiling_height", toOutputLength(design.ceilingHeight, unit)},
        {"layout", design.layout.empty() ? json::object() : nodeJson(design, 0)},
        {"openings", std::move(openings)},
        {"entry", design.entry},
    };
}

}

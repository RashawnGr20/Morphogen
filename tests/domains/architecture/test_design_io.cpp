#include "domains/architecture/DesignIO.h"

#include <doctest/doctest.h>

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <variant>
#include <vector>

using namespace morphogen::architecture;
using morphogen::Diagnostic;
using nlohmann::json;

namespace {

json loadDesign(const char* name)
{
    const std::filesystem::path path =
        std::filesystem::path(MORPHOGEN_TEST_DATA_DIR) / "architecture" / name;
    std::ifstream in(path);
    REQUIRE_MESSAGE(in.good(), "missing test data file " << path.string());
    return json::parse(in);
}

json with(json document, const char* pointer, const json& value)
{
    document[json::json_pointer(pointer)] = value;
    return document;
}

json without(json document, const char* pointer)
{
    const json::json_pointer target(pointer);
    document[target.parent_pointer()].erase(target.back());
    return document;
}

Diagnostic checkSingleError(const json& document, const std::string& code, const std::string& path)
{
    const ParsedDesign parsed = parseDesign(document);
    CAPTURE(code);
    CAPTURE(path);
    CHECK_FALSE(parsed.design.has_value());
    REQUIRE(parsed.errors.size() == 1);
    const Diagnostic& error = parsed.errors[0];
    CHECK(error.code == code);
    REQUIRE(error.path.has_value());
    CHECK(*error.path == path);
    CHECK_FALSE(error.message.empty());
    CHECK_FALSE(error.hint.empty());
    return error;
}

json balancedLayout(int rooms, int& counter)
{
    if (rooms == 1) {
        return json{{"id", "r" + std::to_string(counter++)}, {"type", "storage"}};
    }
    return json{{"split", "x"},
                {"ratio", 0.5},
                {"a", balancedLayout(rooms / 2, counter)},
                {"b", balancedLayout(rooms - rooms / 2, counter)}};
}

json chainLayout(int splits)
{
    json node = {{"id", "last"}, {"type", "storage"}};
    for (int n = 0; n < splits; ++n) {
        node = json{{"split", "y"},
                    {"ratio", 0.5},
                    {"a", {{"id", "r" + std::to_string(n)}, {"type", "storage"}}},
                    {"b", node}};
    }
    return node;
}

}

TEST_SUITE("gate_p4")
{
    TEST_CASE("the Appendix A example parses verbatim, with every length in meters")
    {
        const ParsedDesign parsed = parseDesign(loadDesign("appendix_a.json"));
        CHECK(parsed.errors.empty());
        REQUIRE(parsed.design.has_value());
        const Design& d = *parsed.design;
        const auto ft = [](double v) { return toMeters(v, LengthUnit::Feet); };

        CHECK(d.units == LengthUnit::Feet);
        CHECK(d.site.lot.w == ft(30));
        CHECK(d.site.lot.d == ft(60));
        CHECK(d.site.setbacks.front == ft(15));
        CHECK(d.site.setbacks.rear == ft(10));
        CHECK(d.site.setbacks.left == ft(3));
        CHECK(d.site.setbacks.right == ft(3));
        CHECK(d.site.northDeg == 0.0);
        CHECK(d.site.latitudeDeg == 43.7);
        CHECK(d.footprint.x0 == ft(3));
        CHECK(d.footprint.y0 == ft(15));
        CHECK(d.footprint.x1 == ft(3) + ft(24));
        CHECK(d.footprint.y1 == ft(15) + ft(32));
        CHECK(d.ceilingHeight == ft(9));
        CHECK(d.entry == "d0");

        REQUIRE(d.layout.size() == 5);
        const Split* root = std::get_if<Split>(&d.layout[0]);
        REQUIRE(root != nullptr);
        CHECK(root->axis == SplitAxis::X);
        CHECK(root->ratio == 0.45);
        CHECK(root->a == 1);
        CHECK(root->b == 2);
        const Room* living = std::get_if<Room>(&d.layout[1]);
        REQUIRE(living != nullptr);
        CHECK(living->id == "living");
        CHECK(living->type == RoomType::Living);
        const Split* inner = std::get_if<Split>(&d.layout[2]);
        REQUIRE(inner != nullptr);
        CHECK(inner->axis == SplitAxis::Y);
        CHECK(inner->ratio == 0.4);
        CHECK(inner->a == 3);
        CHECK(inner->b == 4);
        CHECK(std::get<Room>(d.layout[3]).id == "entry");
        CHECK(std::get<Room>(d.layout[3]).type == RoomType::Entry);
        CHECK(std::get<Room>(d.layout[4]).id == "bed1");
        CHECK(std::get<Room>(d.layout[4]).type == RoomType::Bedroom);

        REQUIRE(d.openings.size() == 3);
        const Opening& w1 = d.openings[0];
        CHECK(w1.id == "w1");
        CHECK(w1.kind == OpeningKind::Window);
        REQUIRE(std::get_if<OnExterior>(&w1.where) != nullptr);
        CHECK(std::get<OnExterior>(w1.where).room == "living");
        CHECK(std::get<OnExterior>(w1.where).side == Side::Front);
        CHECK(w1.pos == 0.5);
        CHECK(w1.width == ft(6));
        CHECK(w1.sill == ft(2.5));
        CHECK(w1.head == ft(7));

        const Opening& d1 = d.openings[1];
        CHECK(d1.kind == OpeningKind::Door);
        REQUIRE(std::get_if<BetweenRooms>(&d1.where) != nullptr);
        CHECK(std::get<BetweenRooms>(d1.where).rooms[0] == "entry");
        CHECK(std::get<BetweenRooms>(d1.where).rooms[1] == "living");
        CHECK(d1.width == ft(3));

        const Opening& d0 = d.openings[2];
        CHECK(d0.kind == OpeningKind::Door);
        REQUIRE(std::get_if<OnExterior>(&d0.where) != nullptr);
        CHECK(std::get<OnExterior>(d0.where).room == "entry");
        CHECK(std::get<OnExterior>(d0.where).side == Side::Front);
    }

    TEST_CASE("toJson gives back the input numbers exactly, in the input units")
    {
        for (const char* name : {"appendix_a.json", "appendix_a_connected.json"}) {
            CAPTURE(name);
            const json original = loadDesign(name);
            const ParsedDesign parsed = parseDesign(original);
            REQUIRE(parsed.design.has_value());
            const json written = toJson(*parsed.design);
            CAPTURE(written.dump());
            CHECK(written == original);
            const ParsedDesign again = parseDesign(written);
            REQUIRE(again.design.has_value());
            CHECK(toJson(*again.design) == written);
        }
    }

    TEST_CASE("a meters design built in code round-trips through JSON")
    {
        Design design;
        design.units = LengthUnit::Meters;
        design.site.lot = {12.0, 30.0};
        design.site.setbacks = {5.0, 4.0, 1.5, 1.5};
        design.site.northDeg = 180.0;
        design.site.latitudeDeg = -33.9;
        design.footprint = Rect{1.5, 5.0, 10.5, 17.0};
        design.ceilingHeight = 2.7;
        design.layout = {Split{SplitAxis::Y, 0.375, 1, 2}, Room{"kitchen", RoomType::Kitchen},
                         Room{"living_room", RoomType::Living}};
        Opening door;
        door.id = "d0";
        door.kind = OpeningKind::Door;
        door.where = OnExterior{"kitchen", Side::Left};
        door.pos = 0.25;
        door.width = 0.9;
        design.openings.push_back(door);
        design.entry = "d0";

        const json written = toJson(design);
        CHECK(written.at("footprint") == json{{"x", 1.5}, {"y", 5.0}, {"w", 9.0}, {"d", 12.0}});
        CHECK(written.at("openings")[0].at("to") == "exterior");
        CHECK_FALSE(written.at("openings")[0].contains("sill"));
        const ParsedDesign parsed = parseDesign(written);
        CHECK(parsed.errors.empty());
        REQUIRE(parsed.design.has_value());
        CHECK(toJson(*parsed.design) == written);
        CHECK(parsed.design->footprint.x1 == 10.5);
        CHECK(parsed.design->site.latitudeDeg == -33.9);
    }

    TEST_CASE("INVALID_TYPE points at the value with the wrong JSON type")
    {
        const json base = loadDesign("appendix_a.json");
        checkSingleError(json::array(), "INVALID_TYPE", "");
        checkSingleError(with(base, "/site/lot/w", "30"), "INVALID_TYPE", "/site/lot/w");
        checkSingleError(with(base, "/layout/a", 5), "INVALID_TYPE", "/layout/a");
        checkSingleError(with(base, "/openings/0", "w1"), "INVALID_TYPE", "/openings/0");
        checkSingleError(with(base, "/openings", json::object()), "INVALID_TYPE", "/openings");
        checkSingleError(with(base, "/schema_version", "1"), "INVALID_TYPE", "/schema_version");
        checkSingleError(with(base, "/openings/1/between", json::array({1, "living"})),
                         "INVALID_TYPE", "/openings/1/between/0");
    }

    TEST_CASE("MISSING_FIELD points at where the required field belongs")
    {
        const json base = loadDesign("appendix_a.json");
        checkSingleError(without(base, "/units"), "MISSING_FIELD", "/units");
        checkSingleError(without(base, "/site/lot/w"), "MISSING_FIELD", "/site/lot/w");
        checkSingleError(without(base, "/layout/b/b"), "MISSING_FIELD", "/layout/b/b");
        checkSingleError(without(base, "/layout/a/type"), "MISSING_FIELD", "/layout/a/type");
        checkSingleError(without(base, "/openings/0/head"), "MISSING_FIELD", "/openings/0/head");
        checkSingleError(without(base, "/entry"), "MISSING_FIELD", "/entry");
        checkSingleError(without(base, "/schema_version"), "MISSING_FIELD", "/schema_version");
    }

    TEST_CASE("UNKNOWN_FIELD catches typos, with a hint for the kind of object")
    {
        const json base = loadDesign("appendix_a.json");
        checkSingleError(with(base, "/colour", "red"), "UNKNOWN_FIELD", "/colour");
        const Diagnostic node =
            checkSingleError(with(base, "/layout/id", "x"), "UNKNOWN_FIELD", "/layout/id");
        CHECK(node.hint == "a split node has split, ratio, a, b; a room node has id, type");
        const Diagnostic door = checkSingleError(with(base, "/openings/1/sill", 1), "UNKNOWN_FIELD",
                                                 "/openings/1/sill");
        CHECK(door.hint == "an interior door has id, kind, between, pos, width");
        checkSingleError(with(base, "/site/lot/area", 1), "UNKNOWN_FIELD", "/site/lot/area");
    }

    TEST_CASE("INVALID_VALUE rejects values of the right type that make no sense")
    {
        const json base = loadDesign("appendix_a.json");
        const Diagnostic units =
            checkSingleError(with(base, "/units", "yd"), "INVALID_VALUE", "/units");
        CHECK(units.hint == "units must be \"ft\" or \"m\"");
        checkSingleError(with(base, "/domain", "pc"), "INVALID_VALUE", "/domain");
        const Diagnostic type = checkSingleError(with(base, "/layout/a/type", "bed_room"),
                                                 "INVALID_VALUE", "/layout/a/type");
        CHECK(type.hint == "room types are: living, kitchen, dining, bedroom, bathroom, entry, "
                           "hall, office, laundry, storage");
        checkSingleError(with(base, "/layout/a/id", "Bed1"), "INVALID_VALUE", "/layout/a/id");
        checkSingleError(with(base, "/openings/0/id", "w-1"), "INVALID_VALUE", "/openings/0/id");
        checkSingleError(with(base, "/openings/1/between", json::array({"entry", "entry"})),
                         "INVALID_VALUE", "/openings/1/between");
        checkSingleError(with(base, "/openings/1/between", json::array({"a", "b", "c"})),
                         "INVALID_VALUE", "/openings/1/between");
        checkSingleError(with(base, "/openings/2/between", json::array({"entry", "living"})),
                         "INVALID_VALUE", "/openings/2");
        checkSingleError(without(base, "/openings/2/room"), "INVALID_VALUE", "/openings/2");
        checkSingleError(with(base, "/openings/2/to", "street"), "INVALID_VALUE", "/openings/2/to");
        checkSingleError(with(base, "/openings/0/kind", "skylight"), "INVALID_VALUE",
                         "/openings/0/kind");
        checkSingleError(with(base, "/openings/0/side", "back"), "INVALID_VALUE",
                         "/openings/0/side");
        checkSingleError(with(base, "/openings/0/width", 0), "INVALID_VALUE", "/openings/0/width");
        checkSingleError(with(base, "/layout/split", "z"), "INVALID_VALUE", "/layout/split");
        const Diagnostic lot =
            checkSingleError(with(base, "/site/lot/w", 0), "INVALID_VALUE", "/site/lot/w");
        CHECK(lot.message == "w must be greater than 0, got 0.0");
        CHECK(lot.hint == "w is a length in ft");
        checkSingleError(with(base, "/site/setbacks/front", -1), "INVALID_VALUE",
                         "/site/setbacks/front");
        checkSingleError(with(base, "/ceiling_height", -9), "INVALID_VALUE", "/ceiling_height");
        checkSingleError(with(base, "/site/latitude_deg", 91), "INVALID_VALUE",
                         "/site/latitude_deg");
        checkSingleError(with(base, "/site/north_deg", 360), "INVALID_VALUE", "/site/north_deg");
        checkSingleError(with(base, "/site/north_deg", -1), "INVALID_VALUE", "/site/north_deg");

        CHECK(parseDesign(with(base, "/site/latitude_deg", -90)).design.has_value());
        CHECK(parseDesign(with(base, "/site/north_deg", 359.5)).design.has_value());
        CHECK(parseDesign(with(base, "/site/setbacks/front", 0)).design.has_value());
        CHECK(parseDesign(with(base, "/footprint/x", -2)).design.has_value());
    }

    TEST_CASE("UNSUPPORTED_SCHEMA_VERSION and BAD_RATIO")
    {
        const json base = loadDesign("appendix_a.json");
        checkSingleError(with(base, "/schema_version", 2), "UNSUPPORTED_SCHEMA_VERSION",
                         "/schema_version");
        checkSingleError(with(base, "/layout/ratio", 0), "BAD_RATIO", "/layout/ratio");
        checkSingleError(with(base, "/layout/ratio", 1), "BAD_RATIO", "/layout/ratio");
        checkSingleError(with(base, "/layout/ratio", 1.2), "BAD_RATIO", "/layout/ratio");
        const Diagnostic ratio =
            checkSingleError(with(base, "/layout/b/ratio", -0.5), "BAD_RATIO", "/layout/b/ratio");
        CHECK(ratio.message == "ratio -0.5 is not between 0 and 1");
    }

    TEST_CASE("a design has at most 64 rooms, and the layout depth is bounded")
    {
        const json base = loadDesign("appendix_a.json");
        int counter = 0;
        CHECK(parseDesign(with(base, "/layout", balancedLayout(64, counter))).design.has_value());
        counter = 0;
        const Diagnostic many = checkSingleError(with(base, "/layout", balancedLayout(65, counter)),
                                                 "INVALID_VALUE", "/layout");
        CHECK(many.message == "the layout has 65 rooms");

        CHECK(parseDesign(with(base, "/layout", chainLayout(63))).design.has_value());
        const ParsedDesign deep = parseDesign(with(base, "/layout", chainLayout(64)));
        CHECK_FALSE(deep.design.has_value());
        std::string bottom = "/layout";
        for (int n = 0; n < 63; ++n) {
            bottom += "/b";
        }
        REQUIRE(deep.errors.size() == 2);
        CHECK(deep.errors[0].code == "INVALID_VALUE");
        CHECK(deep.errors[0].path == bottom + "/a");
        CHECK(deep.errors[1].path == bottom + "/b");
        CHECK(deep.errors[0].message == "the layout is nested deeper than 63 levels");
    }

    TEST_CASE("every schema mistake in a design is reported in one pass, in document order")
    {
        json document = loadDesign("appendix_a.json");
        document = with(document, "/units", "yd");
        document = with(document, "/colour", "red");
        document = with(document, "/layout/b/ratio", 1.5);
        document = without(document, "/openings/0/head");
        const ParsedDesign parsed = parseDesign(document);
        CHECK_FALSE(parsed.design.has_value());
        std::vector<std::string> found;
        for (const Diagnostic& e : parsed.errors) {
            REQUIRE(e.path.has_value());
            found.push_back(e.code + " " + *e.path);
        }
        const std::vector<std::string> expected = {
            "UNKNOWN_FIELD /colour",
            "INVALID_VALUE /units",
            "BAD_RATIO /layout/b/ratio",
            "MISSING_FIELD /openings/0/head",
        };
        CHECK(found == expected);
    }
}

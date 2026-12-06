#include "domains/architecture/DesignIO.h"
#include "domains/architecture/Realize.h"
#include "domains/architecture/Validate.h"

#include <doctest/doctest.h>

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace morphogen::architecture;
using morphogen::Diagnostic;
using nlohmann::json;

namespace {

json loadJson(const char* name)
{
    const std::filesystem::path path =
        std::filesystem::path(MORPHOGEN_TEST_DATA_DIR) / "architecture" / name;
    std::ifstream in(path);
    REQUIRE_MESSAGE(in.good(), "missing test data file " << path.string());
    return json::parse(in);
}

std::vector<Diagnostic> validateJson(const json& document)
{
    const ParsedDesign parsed = parseDesign(document);
    REQUIRE_MESSAGE(parsed.errors.empty(), "the test design must parse");
    REQUIRE(parsed.design.has_value());
    return validate(*parsed.design, realize(*parsed.design));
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

json appendOpening(json document, const json& opening)
{
    document["openings"].push_back(opening);
    return document;
}

Diagnostic single(const json& document, const std::string& code, const std::string& path)
{
    const std::vector<Diagnostic> errors = validateJson(document);
    CAPTURE(code);
    CAPTURE(path);
    std::string all;
    for (const Diagnostic& e : errors) {
        all += e.code + " " + e.path.value_or("<null>") + " | " + e.message + " | " + e.hint + '\n';
    }
    CAPTURE(all);
    REQUIRE(errors.size() == 1);
    CHECK(errors[0].code == code);
    REQUIRE(errors[0].path.has_value());
    CHECK(*errors[0].path == path);
    CHECK_FALSE(errors[0].message.empty());
    CHECK_FALSE(errors[0].hint.empty());
    return errors[0];
}

json fourRooms()
{
    json document = loadJson("appendix_a_connected.json");
    document["layout"] = json::parse(R"({
        "split": "x", "ratio": 0.5,
        "a": { "split": "y", "ratio": 0.5, "a": { "id": "a1", "type": "entry" }, "b": { "id": "a2", "type": "living" } },
        "b": { "split": "y", "ratio": 0.5, "a": { "id": "b1", "type": "bedroom" }, "b": { "id": "b2", "type": "bedroom" } }
    })");
    document["openings"] = json::parse(R"([
        { "id": "d0", "kind": "door", "room": "a1", "side": "front", "pos": 0.5, "width": 3 },
        { "id": "da", "kind": "door", "between": ["a1", "a2"], "pos": 0.5, "width": 3 },
        { "id": "db", "kind": "door", "between": ["a1", "b1"], "pos": 0.5, "width": 3 },
        { "id": "dc", "kind": "door", "between": ["b1", "b2"], "pos": 0.5, "width": 3 }
    ])");
    return document;
}

std::vector<std::string> codesAndPaths(const std::vector<Diagnostic>& errors)
{
    std::vector<std::string> out;
    for (const Diagnostic& e : errors) {
        out.push_back(e.code + " " + e.path.value_or("<null>"));
    }
    return out;
}

}

TEST_SUITE("gate_p4")
{
    TEST_CASE("valid designs give no errors, including a footprint touching its setbacks")
    {
        CHECK(validateJson(loadJson("appendix_a_connected.json")).empty());
        CHECK(validateJson(fourRooms()).empty());
    }

    TEST_CASE("the Appendix A example verbatim has exactly one problem: bed1 has no door")
    {
        const Diagnostic e = single(loadJson("appendix_a.json"), "UNREACHABLE_ROOM", "/layout/b/b");
        CHECK(e.message == "bed1 cannot be reached from the entry");
        CHECK(e.hint == "add a door between \"bed1\" and \"entry\" or \"living\"");
    }

    TEST_CASE("DUPLICATE_ID names where the id was first used")
    {
        const json base = loadJson("appendix_a_connected.json");
        const Diagnostic twice =
            single(with(base, "/openings/1/id", "w1"), "DUPLICATE_ID", "/openings/1/id");
        CHECK(twice.hint == "\"w1\" is already used at /openings/0");
        const Diagnostic shared =
            single(with(base, "/openings/0/id", "living"), "DUPLICATE_ID", "/openings/0/id");
        CHECK(shared.hint == "\"living\" is already used at /layout/a");
    }

    TEST_CASE("UNKNOWN_ROOM lists the rooms that exist, and suppresses follow-on errors")
    {
        const json base = loadJson("appendix_a_connected.json");
        const Diagnostic window =
            single(with(base, "/openings/0/room", "kitchen"), "UNKNOWN_ROOM", "/openings/0/room");
        CHECK(window.message == "unknown room \"kitchen\"");
        CHECK(window.hint == "rooms are: bed1, entry, living");
        single(with(base, "/openings/2/between/1", "bed2"), "UNKNOWN_ROOM",
               "/openings/2/between/1");
        single(with(base, "/openings/3/room", "lobby"), "UNKNOWN_ROOM", "/openings/3/room");
        single(with(with(base, "/openings/0/room", "kitchen"), "/openings/0/head", 20),
               "UNKNOWN_ROOM", "/openings/0/room");
    }

    TEST_CASE("NO_ENTRY when entry is not an exterior door, and reachability is then skipped")
    {
        const json verbatim = loadJson("appendix_a.json");
        const Diagnostic missing = single(with(verbatim, "/entry", "d9"), "NO_ENTRY", "/entry");
        CHECK(missing.message == "entry \"d9\" is not an opening");
        CHECK(missing.hint == "exterior doors: d0");
        const Diagnostic interior = single(with(verbatim, "/entry", "d1"), "NO_ENTRY", "/entry");
        CHECK(interior.message == "entry \"d1\" is not an exterior door");
        single(with(verbatim, "/entry", "w1"), "NO_ENTRY", "/entry");

        json noDoor = loadJson("appendix_a_connected.json");
        noDoor["openings"].erase(3);
        const Diagnostic none = single(noDoor, "NO_ENTRY", "/entry");
        CHECK(none.hint.rfind("add an exterior door", 0) == 0);
    }

    TEST_CASE("FOOTPRINT_OUTSIDE_SETBACKS gives the buildable range in the input units")
    {
        const json base = loadJson("appendix_a_connected.json");
        const Diagnostic left =
            single(with(base, "/footprint/x", 2), "FOOTPRINT_OUTSIDE_SETBACKS", "/footprint");
        CHECK(left.message == "the footprint crosses the left setback");
        CHECK(
            left.hint ==
            "with these setbacks the footprint must fit in x 3.0 to 27.0 ft and y 15.0 to 50.0 ft");
        const Diagnostic two = single(with(with(base, "/footprint/d", 36), "/footprint/x", 4),
                                      "FOOTPRINT_OUTSIDE_SETBACKS", "/footprint");
        CHECK(two.message == "the footprint crosses the rear and right setbacks");
        single(with(base, "/site/setbacks/rear", 50), "FOOTPRINT_OUTSIDE_SETBACKS",
               "/site/setbacks");
    }

    TEST_CASE("ROOM_TOO_SMALL names the room, its size, the minimum and the split to change")
    {
        const json base = loadJson("appendix_a_connected.json");
        const Diagnostic bed =
            single(with(base, "/layout/b/ratio", 0.85), "ROOM_TOO_SMALL", "/layout/b/b");
        CHECK(bed.message == "bed1 is 13.2 x 4.8 ft");
        CHECK(bed.hint == "minimum bedroom side is 8.0 ft; change the ratio at /layout/b");

        json metres = with(base, "/units", "m");
        metres = with(metres, "/layout/b/ratio", 0.95);
        const Diagnostic inMetres = single(metres, "ROOM_TOO_SMALL", "/layout/b/b");
        CHECK(inMetres.message == "bed1 is 13.20 x 1.60 m");
        CHECK(inMetres.hint == "minimum bedroom side is 2.44 m; change the ratio at /layout/b");
    }

    TEST_CASE("OPENING_NOT_ON_EXTERIOR lists the room's exterior sides")
    {
        const json base = loadJson("appendix_a_connected.json");
        const Diagnostic e = single(with(base, "/openings/0/side", "right"),
                                    "OPENING_NOT_ON_EXTERIOR", "/openings/0/side");
        CHECK(e.message == "w1 is on living's right side, which is an interior wall");
        CHECK(e.hint == "living's exterior sides are front, left, rear");
    }

    TEST_CASE("OPENING_OUT_OF_RANGE covers the position along the wall and the window heights")
    {
        const json base = loadJson("appendix_a_connected.json");
        const Diagnostic pos =
            single(with(base, "/openings/0/pos", 0.9), "OPENING_OUT_OF_RANGE", "/openings/0/pos");
        CHECK(pos.hint ==
              "the wall is 10.8 ft long; with width 6.0 ft, pos must be between 0.28 and 0.72");
        const Diagnostic wide =
            single(with(base, "/openings/0/width", 12), "OPENING_OUT_OF_RANGE", "/openings/0/pos");
        CHECK(wide.hint == "the wall is 10.8 ft long, shorter than the opening's width 12.0 ft");
        single(with(base, "/openings/0/sill", -1), "OPENING_OUT_OF_RANGE", "/openings/0/sill");
        const Diagnostic low =
            single(with(base, "/openings/0/head", 2), "OPENING_OUT_OF_RANGE", "/openings/0/head");
        CHECK(low.message == "w1's head 2.0 ft is not above its sill 2.5 ft");
        const Diagnostic high =
            single(with(base, "/openings/0/head", 10), "OPENING_OUT_OF_RANGE", "/openings/0/head");
        CHECK(high.hint == "head must be at most the ceiling height, 9.0 ft");
        CHECK(validateJson(with(base, "/openings/0/head", 9)).empty());
        CHECK(validateJson(with(base, "/openings/0/pos", 3.0 / 10.8)).empty());
    }

    TEST_CASE("a door on a wall too short for it is OPENING_OUT_OF_RANGE, and still connects")
    {
        const json base = loadJson("appendix_a_connected.json");
        single(with(base, "/openings/2/pos", 0.99), "OPENING_OUT_OF_RANGE", "/openings/2/pos");
    }

    TEST_CASE("OPENINGS_OVERLAP is reported on the later opening; touching is fine")
    {
        const json base = loadJson("appendix_a_connected.json");
        const json overlapping = appendOpening(
            base, json::parse(R"({"id": "w2", "kind": "window", "room": "living", "side": "front",
                                  "pos": 0.6, "width": 2, "sill": 2.5, "head": 7})"));
        const Diagnostic e = single(overlapping, "OPENINGS_OVERLAP", "/openings/4/pos");
        CHECK(e.message == "\"w2\" overlaps \"w1\" on the same wall");

        json second = json::parse(R"({"id": "w2", "kind": "window", "room": "living",
                                      "side": "front", "width": 2.4, "sill": 2.5, "head": 7})");
        second["pos"] = 1.2 / 10.8;
        const json touching = appendOpening(base, second);
        CHECK(validateJson(touching).empty());
    }

    TEST_CASE("DOOR_NO_SHARED_WALL lists the rooms the first room touches")
    {
        const json document = appendOpening(
            fourRooms(),
            json::parse(
                R"({"id": "dx", "kind": "door", "between": ["a1", "b2"], "pos": 0.5, "width": 3})"));
        const Diagnostic e = single(document, "DOOR_NO_SHARED_WALL", "/openings/4/between");
        CHECK(e.message == "\"a1\" and \"b2\" do not share a wall");
        CHECK(e.hint == "a1 touches: a2, b1");
    }

    TEST_CASE("UNREACHABLE_ROOM suggests reachable neighbours, one error per room")
    {
        json document = fourRooms();
        document["openings"].erase(3);
        document["openings"].erase(2);
        const std::vector<Diagnostic> errors = validateJson(document);
        REQUIRE(errors.size() == 2);
        CHECK(errors[0].code == "UNREACHABLE_ROOM");
        CHECK(errors[0].path == std::string("/layout/b/a"));
        CHECK(errors[0].hint == "add a door between \"b1\" and \"a1\"");
        CHECK(errors[1].path == std::string("/layout/b/b"));
        CHECK(errors[1].hint == "add a door between \"b2\" and \"a2\"");
    }

    TEST_CASE("a design with several problems reports them in the documented order")
    {
        json document = loadJson("appendix_a.json");
        document = with(document, "/openings/1/id", "w1");
        document = with(document, "/footprint/x", 2);
        document = with(document, "/openings/0/head", 10);
        const std::vector<std::string> expected = {
            "DUPLICATE_ID /openings/1/id",
            "FOOTPRINT_OUTSIDE_SETBACKS /footprint",
            "OPENING_OUT_OF_RANGE /openings/0/head",
            "UNREACHABLE_ROOM /layout/b/b",
        };
        CHECK(codesAndPaths(validateJson(document)) == expected);
    }
}

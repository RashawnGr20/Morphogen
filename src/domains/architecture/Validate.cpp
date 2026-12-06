#include "domains/architecture/Validate.h"

#include "domains/architecture/Rules.h"

#include <algorithm>
#include <cstddef>
#include <iomanip>
#include <map>
#include <queue>
#include <sstream>
#include <string>
#include <utility>
#include <variant>

namespace morphogen::architecture {

namespace {

std::string inQuotes(const std::string& text)
{
    return "\"" + text + "\"";
}

std::string fixed(double value, int decimals)
{
    std::ostringstream out;
    out << std::fixed << std::setprecision(decimals) << value;
    return out.str();
}

std::vector<std::string> sorted(std::vector<std::string> items)
{
    std::sort(items.begin(), items.end());
    return items;
}

std::string joinOr(const std::vector<std::string>& unsortedItems)
{
    const std::vector<std::string> items = sorted(unsortedItems);
    std::string text;
    for (std::size_t n = 0; n < items.size(); ++n) {
        if (n > 0) {
            text += (n + 1 == items.size()) ? " or " : ", ";
        }
        text += items[n];
    }
    return text;
}

std::string joinComma(const std::vector<std::string>& unsortedItems)
{
    const std::vector<std::string> items = sorted(unsortedItems);
    std::string text;
    for (std::size_t n = 0; n < items.size(); ++n) {
        if (n > 0) {
            text += ", ";
        }
        text += items[n];
    }
    return text;
}

std::string openingPath(std::size_t index)
{
    return "/openings/" + std::to_string(index);
}

std::string parentPath(const std::string& path)
{
    return path.substr(0, path.rfind('/'));
}

class Validator
{
  public:
    Validator(const Design& design, const RealizedPlan& plan) : design_(design), plan_(plan)
    {}

    std::vector<Diagnostic> run()
    {
        checkDuplicateIds();
        checkUnknownRooms();
        checkEntry();
        checkFootprint();
        checkRoomSizes();
        checkOpenings();
        checkOverlaps();
        checkReachability();
        return std::move(errors_);
    }

  private:
    void add(const char* code, std::string path, std::string message, std::string hint)
    {
        errors_.push_back(Diagnostic{code, std::move(path), std::move(message), std::move(hint)});
    }

    std::string length(double meters) const
    {
        const int decimals = design_.units == LengthUnit::Feet ? 1 : 2;
        return fixed(fromMeters(meters, design_.units), decimals);
    }

    std::string lengthWithUnit(double meters) const
    {
        return length(meters) + " " + spelling(design_.units);
    }

    std::string roomList() const
    {
        std::vector<std::string> ids;
        for (const RealizedRoom& room : plan_.rooms) {
            ids.push_back(room.id);
        }
        return joinComma(ids);
    }

    std::vector<int> neighbours(int room) const
    {
        std::vector<int> found;
        for (const WallSegment& wall : plan_.walls) {
            int other = -1;
            if (wall.low == room) {
                other = wall.high;
            } else if (wall.high == room) {
                other = wall.low;
            }
            if (other != -1 && std::find(found.begin(), found.end(), other) == found.end()) {
                found.push_back(other);
            }
        }
        std::sort(found.begin(), found.end());
        return found;
    }

    void checkDuplicateIds()
    {
        std::map<std::string, std::string> firstSeen;
        const auto see = [&](const std::string& id, const std::string& objectPath) {
            const auto [it, inserted] = firstSeen.emplace(id, objectPath);
            if (!inserted) {
                add("DUPLICATE_ID", objectPath + "/id", "id " + inQuotes(id) + " is used twice",
                    inQuotes(id) + " is already used at " + it->second);
            }
        };
        for (const RealizedRoom& room : plan_.rooms) {
            see(room.id, room.path);
        }
        for (std::size_t n = 0; n < design_.openings.size(); ++n) {
            see(design_.openings[n].id, openingPath(n));
        }
    }

    void checkUnknownRooms()
    {
        const std::string hint = "rooms are: " + roomList();
        for (std::size_t n = 0; n < design_.openings.size(); ++n) {
            const Opening& opening = design_.openings[n];
            if (const OnExterior* outside = std::get_if<OnExterior>(&opening.where)) {
                if (findRoom(plan_, outside->room) == -1) {
                    add("UNKNOWN_ROOM", openingPath(n) + "/room",
                        "unknown room " + inQuotes(outside->room), hint);
                }
                continue;
            }
            const BetweenRooms& between = std::get<BetweenRooms>(opening.where);
            for (std::size_t k = 0; k < 2; ++k) {
                if (findRoom(plan_, between.rooms[k]) == -1) {
                    add("UNKNOWN_ROOM", openingPath(n) + "/between/" + std::to_string(k),
                        "unknown room " + inQuotes(between.rooms[k]), hint);
                    doorWithUnknownRoom_ = true;
                }
            }
        }
    }

    void checkEntry()
    {
        std::vector<std::string> exteriorDoors;
        for (const Opening& opening : design_.openings) {
            if (opening.kind == OpeningKind::Door &&
                std::holds_alternative<OnExterior>(opening.where)) {
                exteriorDoors.push_back(opening.id);
            }
        }
        const std::string hint =
            exteriorDoors.empty()
                ? std::string("add an exterior door, e.g. {\"id\": \"d0\", \"kind\": \"door\", "
                              "\"room\": ..., \"side\": \"front\", \"pos\": 0.5, \"width\": 3}, "
                              "and set entry to its id")
                : "exterior doors: " + joinComma(exteriorDoors);

        for (const Opening& opening : design_.openings) {
            if (opening.id != design_.entry) {
                continue;
            }
            const OnExterior* outside = std::get_if<OnExterior>(&opening.where);
            if (opening.kind != OpeningKind::Door || outside == nullptr) {
                add("NO_ENTRY", "/entry",
                    "entry " + inQuotes(design_.entry) + " is not an exterior door", hint);
                return;
            }
            entryRoom_ = findRoom(plan_, outside->room);
            return;
        }
        add("NO_ENTRY", "/entry", "entry " + inQuotes(design_.entry) + " is not an opening", hint);
    }

    void checkFootprint()
    {
        const Site& site = design_.site;
        const double bx0 = site.setbacks.left;
        const double bx1 = site.lot.w - site.setbacks.right;
        const double by0 = site.setbacks.front;
        const double by1 = site.lot.d - site.setbacks.rear;
        if (!(bx1 > bx0) || !(by1 > by0)) {
            add("FOOTPRINT_OUTSIDE_SETBACKS", "/site/setbacks",
                "the setbacks leave no buildable area on the lot",
                "the lot is " + length(site.lot.w) + " x " + lengthWithUnit(site.lot.d) +
                    "; make the setbacks smaller");
            return;
        }
        const Rect& f = design_.footprint;
        std::vector<std::string> crossed;
        if (f.y0 < by0 - kGeometryTolerance) {
            crossed.push_back("front");
        }
        if (f.y1 > by1 + kGeometryTolerance) {
            crossed.push_back("rear");
        }
        if (f.x0 < bx0 - kGeometryTolerance) {
            crossed.push_back("left");
        }
        if (f.x1 > bx1 + kGeometryTolerance) {
            crossed.push_back("right");
        }
        if (crossed.empty()) {
            return;
        }
        std::string sides;
        for (std::size_t n = 0; n < crossed.size(); ++n) {
            if (n > 0) {
                sides += (n + 1 == crossed.size()) ? " and " : ", ";
            }
            sides += crossed[n];
        }
        add("FOOTPRINT_OUTSIDE_SETBACKS", "/footprint",
            "the footprint crosses the " + sides + (crossed.size() == 1 ? " setback" : " setbacks"),
            "with these setbacks the footprint must fit in x " + length(bx0) + " to " +
                length(bx1) + " " + spelling(design_.units) + " and y " + length(by0) + " to " +
                lengthWithUnit(by1));
    }

    void checkRoomSizes()
    {
        for (const RealizedRoom& room : plan_.rooms) {
            const double shortest = std::min(room.rect.width(), room.rect.depth());
            const double minimum = minimumSide(room.type);
            if (shortest >= minimum - kGeometryTolerance) {
                continue;
            }
            const std::string fix = room.path == "/layout"
                                        ? std::string("make the footprint larger")
                                        : "change the ratio at " + parentPath(room.path);
            add("ROOM_TOO_SMALL", room.path,
                room.id + " is " + length(room.rect.width()) + " x " +
                    lengthWithUnit(room.rect.depth()),
                std::string("minimum ") + spelling(room.type) + " side is " +
                    lengthWithUnit(minimum) + "; " + fix);
        }
    }

    std::string exteriorSides(int room) const
    {
        std::vector<std::string> sides;
        for (const Side side : {Side::Front, Side::Rear, Side::Left, Side::Right}) {
            for (const WallSegment& wall : plan_.walls) {
                if (wall.side == side && (wall.low == room || wall.high == room)) {
                    sides.push_back(spelling(side));
                    break;
                }
            }
        }
        return joinComma(sides);
    }

    void checkOpenings()
    {
        for (std::size_t n = 0; n < design_.openings.size(); ++n) {
            const Opening& opening = design_.openings[n];
            const PlacedOpening& placed = plan_.openings[n];
            switch (placed.issue) {
            case PlacementIssue::UnknownRoom:
                continue;
            case PlacementIssue::None:
                break;
            case PlacementIssue::NotOnExterior:
                reportNotOnExterior(n, opening);
                break;
            case PlacementIssue::NoSharedWall:
                reportNoSharedWall(n, opening);
                break;
            case PlacementIssue::OutOfRange:
                reportOutOfRange(n, opening, placed);
                break;
            }
            if (opening.kind == OpeningKind::Window) {
                checkWindowHeights(n, opening);
            }
        }
    }

    void reportNotOnExterior(std::size_t n, const Opening& opening)
    {
        const OnExterior& outside = std::get<OnExterior>(opening.where);
        const int room = findRoom(plan_, outside.room);
        const std::string sides = exteriorSides(room);
        add("OPENING_NOT_ON_EXTERIOR", openingPath(n) + "/side",
            opening.id + " is on " + outside.room + "'s " + spelling(outside.side) +
                " side, which is an interior wall",
            sides.empty() ? outside.room + " has no exterior wall"
                          : outside.room + "'s exterior sides are " + sides);
    }

    void reportNoSharedWall(std::size_t n, const Opening& opening)
    {
        const BetweenRooms& between = std::get<BetweenRooms>(opening.where);
        const int room = findRoom(plan_, between.rooms[0]);
        std::vector<std::string> touching;
        for (const int other : neighbours(room)) {
            touching.push_back(plan_.rooms[static_cast<std::size_t>(other)].id);
        }
        add("DOOR_NO_SHARED_WALL", openingPath(n) + "/between",
            inQuotes(between.rooms[0]) + " and " + inQuotes(between.rooms[1]) +
                " do not share a wall",
            between.rooms[0] + " touches: " + joinComma(touching));
    }

    void reportOutOfRange(std::size_t n, const Opening& opening, const PlacedOpening& placed)
    {
        const WallSegment& wall = plan_.walls[static_cast<std::size_t>(placed.wall)];
        const double wallLength = wall.length();
        std::string hint;
        if (opening.width > wallLength + kGeometryTolerance) {
            hint = "the wall is " + lengthWithUnit(wallLength) +
                   " long, shorter than the opening's width " + lengthWithUnit(opening.width);
        } else {
            const double margin = 0.5 * opening.width / wallLength;
            hint = "the wall is " + lengthWithUnit(wallLength) + " long; with width " +
                   lengthWithUnit(opening.width) + ", pos must be between " + fixed(margin, 2) +
                   " and " + fixed(1.0 - margin, 2);
        }
        add("OPENING_OUT_OF_RANGE", openingPath(n) + "/pos",
            opening.id + " runs past the end of its wall", hint);
    }

    void checkWindowHeights(std::size_t n, const Opening& opening)
    {
        if (opening.sill < -kGeometryTolerance) {
            add("OPENING_OUT_OF_RANGE", openingPath(n) + "/sill",
                opening.id + "'s sill is below the floor",
                "sill is the height of the bottom of the window, 0 or more");
        }
        if (opening.head <= opening.sill + kGeometryTolerance) {
            add("OPENING_OUT_OF_RANGE", openingPath(n) + "/head",
                opening.id + "'s head " + lengthWithUnit(opening.head) + " is not above its sill " +
                    lengthWithUnit(opening.sill),
                "head is the height of the top of the window and must be above the sill");
        } else if (opening.head > design_.ceilingHeight + kGeometryTolerance) {
            add("OPENING_OUT_OF_RANGE", openingPath(n) + "/head",
                opening.id + "'s head " + lengthWithUnit(opening.head) +
                    " is above the ceiling at " + lengthWithUnit(design_.ceilingHeight),
                "head must be at most the ceiling height, " +
                    lengthWithUnit(design_.ceilingHeight));
        }
    }

    void checkOverlaps()
    {
        for (std::size_t j = 0; j < plan_.openings.size(); ++j) {
            const PlacedOpening& later = plan_.openings[j];
            if (later.issue != PlacementIssue::None) {
                continue;
            }
            for (std::size_t i = 0; i < j; ++i) {
                const PlacedOpening& earlier = plan_.openings[i];
                if (earlier.issue != PlacementIssue::None || earlier.wall != later.wall) {
                    continue;
                }
                const double overlap =
                    std::min(earlier.to, later.to) - std::max(earlier.from, later.from);
                if (overlap > kGeometryTolerance) {
                    add("OPENINGS_OVERLAP", openingPath(j) + "/pos",
                        inQuotes(design_.openings[j].id) + " overlaps " +
                            inQuotes(design_.openings[i].id) + " on the same wall",
                        "move one of them along the wall, or make it narrower");
                    break;
                }
            }
        }
    }

    void checkReachability()
    {
        if (entryRoom_ == -1 || doorWithUnknownRoom_) {
            return;
        }
        const std::size_t count = plan_.rooms.size();
        std::vector<std::vector<int>> connected(count);
        for (const Opening& opening : design_.openings) {
            if (const BetweenRooms* between = std::get_if<BetweenRooms>(&opening.where)) {
                const int a = findRoom(plan_, between->rooms[0]);
                const int b = findRoom(plan_, between->rooms[1]);
                connected[static_cast<std::size_t>(a)].push_back(b);
                connected[static_cast<std::size_t>(b)].push_back(a);
            }
        }

        std::vector<char> reached(count, 0);
        std::queue<int> pending;
        reached[static_cast<std::size_t>(entryRoom_)] = 1;
        pending.push(entryRoom_);
        while (!pending.empty()) {
            const int room = pending.front();
            pending.pop();
            for (const int next : connected[static_cast<std::size_t>(room)]) {
                if (reached[static_cast<std::size_t>(next)] == 0) {
                    reached[static_cast<std::size_t>(next)] = 1;
                    pending.push(next);
                }
            }
        }

        for (std::size_t n = 0; n < count; ++n) {
            if (reached[n] != 0) {
                continue;
            }
            const RealizedRoom& room = plan_.rooms[n];
            std::vector<std::string> reachable;
            std::vector<std::string> all;
            for (const int other : neighbours(static_cast<int>(n))) {
                const std::string id = inQuotes(plan_.rooms[static_cast<std::size_t>(other)].id);
                all.push_back(id);
                if (reached[static_cast<std::size_t>(other)] != 0) {
                    reachable.push_back(id);
                }
            }
            add("UNREACHABLE_ROOM", room.path, room.id + " cannot be reached from the entry",
                "add a door between " + inQuotes(room.id) + " and " +
                    joinOr(reachable.empty() ? all : reachable));
        }
    }

    const Design& design_;
    const RealizedPlan& plan_;
    std::vector<Diagnostic> errors_;
    int entryRoom_ = -1;
    bool doorWithUnknownRoom_ = false;
};

}

std::vector<Diagnostic> validate(const Design& design, const RealizedPlan& plan)
{
    return Validator(design, plan).run();
}

}

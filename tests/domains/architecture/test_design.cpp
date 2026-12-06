#include "domains/architecture/Design.h"
#include "domains/architecture/Rules.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <string>
#include <variant>

using namespace morphogen::architecture;

TEST_SUITE("gate_p4")
{
    TEST_CASE("one foot is exactly 0.3048 m, and conversions round-trip")
    {
        CHECK(toMeters(1.0, LengthUnit::Feet) == 0.3048);
        CHECK(toMeters(0.0, LengthUnit::Feet) == 0.0);
        CHECK(toMeters(12.5, LengthUnit::Meters) == 12.5);
        CHECK(fromMeters(12.5, LengthUnit::Meters) == 12.5);
        CHECK(fromMeters(0.3048, LengthUnit::Feet) == 1.0);

        for (const double feet : {0.1, 1.0, 3.0, 9.0, 10.8, 24.0, 30.0, 13.2, 1000.0}) {
            CAPTURE(feet);
            CHECK(fromMeters(toMeters(feet, LengthUnit::Feet), LengthUnit::Feet) ==
                  doctest::Approx(feet).epsilon(1e-12));
        }
    }

    TEST_CASE("every enum value round-trips through its spelling, and unknown words do not")
    {
        for (const LengthUnit v : {LengthUnit::Feet, LengthUnit::Meters}) {
            CHECK(lengthUnitFromSpelling(spelling(v)) == v);
        }
        for (const SplitAxis v : {SplitAxis::X, SplitAxis::Y}) {
            CHECK(splitAxisFromSpelling(spelling(v)) == v);
        }
        for (const Side v : {Side::Front, Side::Rear, Side::Left, Side::Right}) {
            CHECK(sideFromSpelling(spelling(v)) == v);
        }
        for (const OpeningKind v : {OpeningKind::Window, OpeningKind::Door}) {
            CHECK(openingKindFromSpelling(spelling(v)) == v);
        }
        for (std::size_t n = 0; n < kRoomTypeCount; ++n) {
            const RoomType v = static_cast<RoomType>(n);
            CAPTURE(n);
            CHECK(std::string(spelling(v)) != "?");
            CHECK(roomTypeFromSpelling(spelling(v)) == v);
        }

        CHECK(std::string(spelling(LengthUnit::Feet)) == "ft");
        CHECK(std::string(spelling(LengthUnit::Meters)) == "m");
        CHECK(std::string(spelling(Side::Front)) == "front");
        CHECK(std::string(spelling(RoomType::Bedroom)) == "bedroom");

        CHECK_FALSE(lengthUnitFromSpelling("yd").has_value());
        CHECK_FALSE(lengthUnitFromSpelling("feet").has_value());
        CHECK_FALSE(splitAxisFromSpelling("X").has_value());
        CHECK_FALSE(sideFromSpelling("back").has_value());
        CHECK_FALSE(openingKindFromSpelling("").has_value());
        CHECK_FALSE(roomTypeFromSpelling("bed_room").has_value());
        CHECK_FALSE(roomTypeFromSpelling("Living").has_value());
    }

    TEST_CASE("Rect width, depth and area come from its min and max corners")
    {
        const Rect r{1.0, 2.0, 4.5, 6.0};
        CHECK(r.width() == 3.5);
        CHECK(r.depth() == 4.0);
        CHECK(r.area() == 14.0);
        CHECK(Rect{}.area() == 0.0);
    }

    TEST_CASE("every room type has a positive minimum side, and a bedroom needs 8 ft")
    {
        for (std::size_t n = 0; n < kRoomTypeCount; ++n) {
            CAPTURE(n);
            CHECK(minimumSide(static_cast<RoomType>(n)) > 0.0);
        }
        CHECK(fromMeters(minimumSide(RoomType::Bedroom), LengthUnit::Feet) == 8.0);
        CHECK(minimumSide(RoomType::Living) == 3.0);
        CHECK(kGeometryTolerance == 1e-9);
        CHECK(kMaxRooms == 64);
    }

    TEST_CASE("a hand-built design is a plain value: copies are independent")
    {
        Design design;
        design.units = LengthUnit::Feet;
        design.footprint = Rect{0.0, 0.0, 10.0, 8.0};
        design.layout.push_back(Split{SplitAxis::X, 0.5, 1, 2});
        design.layout.push_back(Room{"living", RoomType::Living});
        design.layout.push_back(Room{"bed1", RoomType::Bedroom});

        Opening door;
        door.id = "d1";
        door.kind = OpeningKind::Door;
        door.where = BetweenRooms{{"living", "bed1"}};
        door.width = 0.9;
        design.openings.push_back(door);

        Opening window;
        window.id = "w1";
        window.where = OnExterior{"living", Side::Front};
        design.openings.push_back(window);

        const Split* root = std::get_if<Split>(&design.layout[0]);
        REQUIRE(root != nullptr);
        CHECK(root->a == 1);
        CHECK(root->b == 2);
        CHECK(std::get_if<Room>(&design.layout[0]) == nullptr);
        const Room* bed = std::get_if<Room>(&design.layout[2]);
        REQUIRE(bed != nullptr);
        CHECK(bed->id == "bed1");
        CHECK(bed->type == RoomType::Bedroom);

        const BetweenRooms* between = std::get_if<BetweenRooms>(&design.openings[0].where);
        REQUIRE(between != nullptr);
        CHECK(between->rooms[0] == "living");
        CHECK(between->rooms[1] == "bed1");
        const OnExterior* outside = std::get_if<OnExterior>(&design.openings[1].where);
        REQUIRE(outside != nullptr);
        CHECK(outside->side == Side::Front);
        CHECK(design.openings[1].kind == OpeningKind::Window);
        CHECK(design.openings[1].pos == 0.5);

        Design variant = design;
        std::get<Split>(variant.layout[0]).ratio = 0.25;
        std::get<Room>(variant.layout[1]).id = "lounge";
        CHECK(std::get<Split>(design.layout[0]).ratio == 0.5);
        CHECK(std::get<Room>(design.layout[1]).id == "living");
        CHECK(std::get<Split>(variant.layout[0]).ratio == 0.25);
    }
}

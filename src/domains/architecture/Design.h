#pragma once
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace morphogen::architecture {

constexpr int kDesignSchemaVersion = 1;
constexpr double kMetersPerFoot = 0.3048;

enum class LengthUnit
{
    Feet,
    Meters
};

enum class SplitAxis
{
    X,
    Y
};

enum class Side
{
    Front,
    Rear,
    Left,
    Right
};

enum class OpeningKind
{
    Window,
    Door
};

enum class RoomType
{
    Living,
    Kitchen,
    Dining,
    Bedroom,
    Bathroom,
    Entry,
    Hall,
    Office,
    Laundry,
    Storage
};

constexpr std::size_t kRoomTypeCount = 10;
static_assert(static_cast<std::size_t>(RoomType::Storage) + 1 == kRoomTypeCount);

struct Rect
{
    double x0 = 0.0;
    double y0 = 0.0;
    double x1 = 0.0;
    double y1 = 0.0;

    double width() const;
    double depth() const;
    double area() const;
};

struct Lot
{
    double w = 0.0;
    double d = 0.0;
};

struct Setbacks
{
    double front = 0.0;
    double rear = 0.0;
    double left = 0.0;
    double right = 0.0;
};

struct Site
{
    Lot lot;
    Setbacks setbacks;
    double northDeg = 0.0;
    double latitudeDeg = 0.0;
};

struct Split
{
    SplitAxis axis = SplitAxis::X;
    double ratio = 0.5;
    int a = -1;
    int b = -1;
};

struct Room
{
    std::string id;
    RoomType type = RoomType::Living;
};

using LayoutNode = std::variant<Split, Room>;

struct OnExterior
{
    std::string room;
    Side side = Side::Front;
};

struct BetweenRooms
{
    std::array<std::string, 2> rooms;
};

struct Opening
{
    std::string id;
    OpeningKind kind = OpeningKind::Window;
    std::variant<OnExterior, BetweenRooms> where;
    double pos = 0.5;
    double width = 0.0;
    double sill = 0.0;
    double head = 0.0;
};

struct Design
{
    LengthUnit units = LengthUnit::Meters;
    Site site;
    Rect footprint;
    double ceilingHeight = 0.0;
    std::vector<LayoutNode> layout;
    std::vector<Opening> openings;
    std::string entry;
};

double toMeters(double value, LengthUnit unit);
double fromMeters(double meters, LengthUnit unit);

const char* spelling(LengthUnit unit);
const char* spelling(SplitAxis axis);
const char* spelling(Side side);
const char* spelling(OpeningKind kind);
const char* spelling(RoomType type);

std::optional<LengthUnit> lengthUnitFromSpelling(const std::string& text);
std::optional<SplitAxis> splitAxisFromSpelling(const std::string& text);
std::optional<Side> sideFromSpelling(const std::string& text);
std::optional<OpeningKind> openingKindFromSpelling(const std::string& text);
std::optional<RoomType> roomTypeFromSpelling(const std::string& text);

}

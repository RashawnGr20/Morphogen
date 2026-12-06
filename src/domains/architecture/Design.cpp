#include "domains/architecture/Design.h"

namespace morphogen::architecture {

namespace {

template <class Enum, std::size_t Count>
std::optional<Enum> fromSpelling(const std::string& text, const std::array<Enum, Count>& values)
{
    for (const Enum value : values) {
        if (text == spelling(value)) {
            return value;
        }
    }
    return std::nullopt;
}

}

double Rect::width() const
{
    return x1 - x0;
}

double Rect::depth() const
{
    return y1 - y0;
}

double Rect::area() const
{
    return width() * depth();
}

double toMeters(double value, LengthUnit unit)
{
    return unit == LengthUnit::Feet ? value * kMetersPerFoot : value;
}

double fromMeters(double meters, LengthUnit unit)
{
    return unit == LengthUnit::Feet ? meters / kMetersPerFoot : meters;
}

const char* spelling(LengthUnit unit)
{
    switch (unit) {
    case LengthUnit::Feet:
        return "ft";
    case LengthUnit::Meters:
        return "m";
    }
    return "?";
}

const char* spelling(SplitAxis axis)
{
    switch (axis) {
    case SplitAxis::X:
        return "x";
    case SplitAxis::Y:
        return "y";
    }
    return "?";
}

const char* spelling(Side side)
{
    switch (side) {
    case Side::Front:
        return "front";
    case Side::Rear:
        return "rear";
    case Side::Left:
        return "left";
    case Side::Right:
        return "right";
    }
    return "?";
}

const char* spelling(OpeningKind kind)
{
    switch (kind) {
    case OpeningKind::Window:
        return "window";
    case OpeningKind::Door:
        return "door";
    }
    return "?";
}

const char* spelling(RoomType type)
{
    switch (type) {
    case RoomType::Living:
        return "living";
    case RoomType::Kitchen:
        return "kitchen";
    case RoomType::Dining:
        return "dining";
    case RoomType::Bedroom:
        return "bedroom";
    case RoomType::Bathroom:
        return "bathroom";
    case RoomType::Entry:
        return "entry";
    case RoomType::Hall:
        return "hall";
    case RoomType::Office:
        return "office";
    case RoomType::Laundry:
        return "laundry";
    case RoomType::Storage:
        return "storage";
    }
    return "?";
}

std::optional<LengthUnit> lengthUnitFromSpelling(const std::string& text)
{
    return fromSpelling(text, std::array<LengthUnit, 2>{LengthUnit::Feet, LengthUnit::Meters});
}

std::optional<SplitAxis> splitAxisFromSpelling(const std::string& text)
{
    return fromSpelling(text, std::array<SplitAxis, 2>{SplitAxis::X, SplitAxis::Y});
}

std::optional<Side> sideFromSpelling(const std::string& text)
{
    return fromSpelling(text,
                        std::array<Side, 4>{Side::Front, Side::Rear, Side::Left, Side::Right});
}

std::optional<OpeningKind> openingKindFromSpelling(const std::string& text)
{
    return fromSpelling(text, std::array<OpeningKind, 2>{OpeningKind::Window, OpeningKind::Door});
}

std::optional<RoomType> roomTypeFromSpelling(const std::string& text)
{
    std::array<RoomType, kRoomTypeCount> all{};
    for (std::size_t n = 0; n < kRoomTypeCount; ++n) {
        all[n] = static_cast<RoomType>(n);
    }
    return fromSpelling(text, all);
}

}

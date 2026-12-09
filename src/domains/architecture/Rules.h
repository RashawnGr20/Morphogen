#pragma once
#include "domains/architecture/Design.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace morphogen::architecture {

constexpr double kGeometryTolerance = 1e-9;
constexpr int kMaxRooms = 64;

constexpr double kPlaceholderAreaRatePerM2 = 2000.0;
constexpr double kPlaceholderWetWallRatePerM = 1500.0;
constexpr double kPlaceholderWindowRatePerM2 = 900.0;
constexpr const char* kPlaceholderCurrency = "usd";

constexpr double kWallThickness = 0.15;
constexpr double kSlabThickness = 0.20;
constexpr double kDoorHeight = 2.10;
constexpr double kCutoutMargin = 0.01;

constexpr std::uint8_t kMaterialWall = 1;
constexpr std::uint8_t kMaterialFloor = 2;
constexpr std::uint8_t kMaterialRoof = 3;
constexpr std::uint8_t kMaterialNeighbor = 4;

struct MinimumSide
{
    RoomType type;
    double meters;
};

constexpr std::array<MinimumSide, kRoomTypeCount> kMinimumSides = {{
    {RoomType::Living, 3.0},
    {RoomType::Kitchen, 2.1},
    {RoomType::Dining, 2.4},
    {RoomType::Bedroom, 8.0 * kMetersPerFoot},
    {RoomType::Bathroom, 1.5},
    {RoomType::Entry, 1.2},
    {RoomType::Hall, 0.9},
    {RoomType::Office, 2.1},
    {RoomType::Laundry, 1.5},
    {RoomType::Storage, 0.9},
}};

constexpr bool minimumSidesInEnumOrder()
{
    for (std::size_t n = 0; n < kMinimumSides.size(); ++n) {
        if (static_cast<std::size_t>(kMinimumSides[n].type) != n ||
            !(kMinimumSides[n].meters > 0.0)) {
            return false;
        }
    }
    return true;
}

static_assert(minimumSidesInEnumOrder());

constexpr double minimumSide(RoomType type)
{
    return kMinimumSides[static_cast<std::size_t>(type)].meters;
}

}

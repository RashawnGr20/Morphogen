#pragma once
#include "core/Vec3.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace morphogen {

enum class Shape : std::uint8_t
{
    Box,
    Sphere,
    CylinderZ
};

enum class Op : std::uint8_t
{
    Union,
    Subtract,
    Intersect
};

struct Primitive
{
    Vec3 center;
    Vec3 halfSize;
    float radius = 0.0f;
    Shape shape = Shape::Box;
    Op op = Op::Union;
    std::uint8_t material = 0;
    std::uint8_t reserved = 0;
};

static_assert(sizeof(Primitive) == 32,
              "Primitive must stay 32 bytes: it is copied to the GPU as is");
static_assert(std::is_trivially_copyable_v<Primitive>, "Primitive must be trivially copyable");
static_assert(std::is_standard_layout_v<Primitive>, "Primitive must be standard layout");

inline float boxDistance(Vec3 p, Vec3 center, Vec3 halfSize)
{
    const float qx = std::fabs(p.x - center.x) - halfSize.x;
    const float qy = std::fabs(p.y - center.y) - halfSize.y;
    const float qz = std::fabs(p.z - center.z) - halfSize.z;
    const Vec3 outside(std::max(qx, 0.0f), std::max(qy, 0.0f), std::max(qz, 0.0f));
    const float inside = std::min(std::max(qx, std::max(qy, qz)), 0.0f);
    return length(outside) + inside;
}

inline float sphereDistance(Vec3 p, Vec3 center, float radius)
{
    return length(p - center) - radius;
}

inline float cylinderZDistance(Vec3 p, Vec3 center, float radius, float halfHeight)
{
    const float rx = p.x - center.x;
    const float ry = p.y - center.y;
    const float radial = std::sqrt(rx * rx + ry * ry) - radius;
    const float axial = std::fabs(p.z - center.z) - halfHeight;
    const float outsideRadial = std::max(radial, 0.0f);
    const float outsideAxial = std::max(axial, 0.0f);
    return std::min(std::max(radial, axial), 0.0f) +
           std::sqrt(outsideRadial * outsideRadial + outsideAxial * outsideAxial);
}

inline float primitiveDistance(const Primitive& prim, Vec3 p)
{
    switch (prim.shape) {
    case Shape::Box:
        return boxDistance(p, prim.center, prim.halfSize);
    case Shape::Sphere:
        return sphereDistance(p, prim.center, prim.radius);
    case Shape::CylinderZ:
        return cylinderZDistance(p, prim.center, prim.radius, prim.halfSize.z);
    }
    return std::numeric_limits<float>::infinity();
}

struct SdfSample
{
    float distance = std::numeric_limits<float>::infinity();
    std::uint8_t material = 0;
};

inline SdfSample evaluatePrimitives(const Primitive* prims, std::size_t count, Vec3 p)
{
    SdfSample sample;
    for (std::size_t n = 0; n < count; ++n) {
        const Primitive& prim = prims[n];
        const float d = primitiveDistance(prim, p);
        switch (prim.op) {
        case Op::Union:
            sample.distance = std::min(sample.distance, d);
            if (d < 0.0f) {
                sample.material = prim.material;
            }
            break;
        case Op::Subtract:
            sample.distance = std::max(sample.distance, -d);
            break;
        case Op::Intersect:
            sample.distance = std::max(sample.distance, d);
            break;
        }
        if (sample.distance >= 0.0f) {
            sample.material = 0;
        }
    }
    return sample;
}

}

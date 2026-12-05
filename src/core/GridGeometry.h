#pragma once
#include "core/Vec3.h"

#include <cmath>
#include <stdexcept>
#include <string>

namespace morphogen {

struct GridGeometry2D
{
    int nx = 1;
    int ny = 1;
    float dx = 1.0f;
    float x0 = 0.0f;
    float y0 = 0.0f;

    Vec3 cellCenter(int i, int j) const
    {
        return Vec3(x0 + (static_cast<float>(i) + 0.5f) * dx,
                    y0 + (static_cast<float>(j) + 0.5f) * dx, 0.0f);
    }
};

struct GridGeometry3D
{
    int nx = 1;
    int ny = 1;
    int nz = 1;
    float dx = 1.0f;
    Vec3 origin;

    Vec3 cellCenter(int i, int j, int k) const
    {
        return Vec3(origin.x + (static_cast<float>(i) + 0.5f) * dx,
                    origin.y + (static_cast<float>(j) + 0.5f) * dx,
                    origin.z + (static_cast<float>(k) + 0.5f) * dx);
    }
};

namespace detail {

inline void requireGeometry(bool ok, const std::string& message)
{
    if (!ok) {
        throw std::invalid_argument("grid geometry: " + message);
    }
}

inline void requireSpacing(float dx)
{
    requireGeometry(std::isfinite(dx) && dx > 0.0f,
                    "dx must be positive and finite, got " + std::to_string(dx));
}

}

inline void validate(const GridGeometry2D& g)
{
    detail::requireGeometry(g.nx >= 1 && g.ny >= 1, "size must be at least 1 x 1, got " +
                                                        std::to_string(g.nx) + " x " +
                                                        std::to_string(g.ny));
    detail::requireSpacing(g.dx);
    detail::requireGeometry(std::isfinite(g.x0) && std::isfinite(g.y0), "origin must be finite");
}

inline void validate(const GridGeometry3D& g)
{
    detail::requireGeometry(g.nx >= 1 && g.ny >= 1 && g.nz >= 1,
                            "size must be at least 1 x 1 x 1, got " + std::to_string(g.nx) + " x " +
                                std::to_string(g.ny) + " x " + std::to_string(g.nz));
    detail::requireSpacing(g.dx);
    detail::requireGeometry(std::isfinite(g.origin.x) && std::isfinite(g.origin.y) &&
                                std::isfinite(g.origin.z),
                            "origin must be finite");
}

}

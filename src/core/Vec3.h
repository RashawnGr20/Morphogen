#pragma once
#include <cmath>

namespace morphogen {

struct Vec3
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr Vec3() = default;

    constexpr Vec3(float xValue, float yValue, float zValue) : x(xValue), y(yValue), z(zValue)
    {}

    // 0-255 colour channels to 0-1 floats. No clamping: values outside 0-255 map outside 0-1.
    static constexpr Vec3 fromRGB255(int r, int g, int b)
    {
        return Vec3(static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f,
                    static_cast<float>(b) / 255.0f);
    }
};

constexpr Vec3 operator+(Vec3 a, Vec3 b)
{
    return Vec3(a.x + b.x, a.y + b.y, a.z + b.z);
}

constexpr Vec3 operator-(Vec3 a, Vec3 b)
{
    return Vec3(a.x - b.x, a.y - b.y, a.z - b.z);
}

constexpr Vec3 operator*(Vec3 v, float s)
{
    return Vec3(v.x * s, v.y * s, v.z * s);
}

constexpr Vec3 operator*(float s, Vec3 v)
{
    return v * s;
}

constexpr float dot(Vec3 a, Vec3 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline float length(Vec3 v)
{
    return std::sqrt(dot(v, v));
}

// A zero-length vector has no direction, so it normalizes to the zero vector.
inline Vec3 normalize(Vec3 v)
{
    const float len = length(v);
    if (len == 0.0f) {
        return Vec3();
    }
    return v * (1.0f / len);
}

}

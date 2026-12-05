#pragma once
#include "core/Sdf.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace morphogen {

constexpr float kExtrudeHalfHeight = 1.0e4f;

Primitive makeBox(Vec3 lo, Vec3 hi);
Primitive makeSphere(Vec3 center, float radius);
Primitive makeCylinderZ(float cx, float cy, float z0, float z1, float radius);
Primitive makeRect(float x0, float y0, float x1, float y1);
Primitive makeCircle(float cx, float cy, float radius);

class Scene
{
  public:
    void add(Primitive shape, Op op, std::uint8_t material = 0);

    SdfSample evaluate(Vec3 p) const;
    float distance(Vec3 p) const;
    std::uint8_t material(Vec3 p) const;

    const std::vector<Primitive>& primitives() const;
    std::size_t size() const;
    bool empty() const;

  private:
    std::vector<Primitive> primitives_;
};

}

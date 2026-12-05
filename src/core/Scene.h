#pragma once
#include "core/Sdf.h"

namespace morphogen {

constexpr float kExtrudeHalfHeight = 1.0e4f;

Primitive makeBox(Vec3 lo, Vec3 hi);
Primitive makeSphere(Vec3 center, float radius);
Primitive makeCylinderZ(float cx, float cy, float z0, float z1, float radius);
Primitive makeRect(float x0, float y0, float x1, float y1);
Primitive makeCircle(float cx, float cy, float radius);

}

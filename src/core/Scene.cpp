#include "core/Scene.h"

#include <cmath>
#include <stdexcept>
#include <string>

namespace morphogen {

namespace {

void requireFinite(float value, const char* builder, const char* name)
{
    if (!std::isfinite(value)) {
        throw std::invalid_argument(std::string(builder) + ": " + name + " must be finite");
    }
}

void requireFinite(Vec3 value, const char* builder, const char* name)
{
    requireFinite(value.x, builder, name);
    requireFinite(value.y, builder, name);
    requireFinite(value.z, builder, name);
}

void requireLess(float lo, float hi, const char* builder, const char* axis)
{
    if (!(lo < hi)) {
        throw std::invalid_argument(std::string(builder) + ": needs lo < hi on " + axis + ", got " +
                                    std::to_string(lo) + " and " + std::to_string(hi));
    }
}

void requirePositive(float value, const char* builder, const char* name)
{
    requireFinite(value, builder, name);
    if (!(value > 0.0f)) {
        throw std::invalid_argument(std::string(builder) + ": " + name + " must be positive, got " +
                                    std::to_string(value));
    }
}

}

Primitive makeBox(Vec3 lo, Vec3 hi)
{
    requireFinite(lo, "makeBox", "lo");
    requireFinite(hi, "makeBox", "hi");
    requireLess(lo.x, hi.x, "makeBox", "x");
    requireLess(lo.y, hi.y, "makeBox", "y");
    requireLess(lo.z, hi.z, "makeBox", "z");
    Primitive prim;
    prim.shape = Shape::Box;
    prim.center = (lo + hi) * 0.5f;
    prim.halfSize = (hi - lo) * 0.5f;
    return prim;
}

Primitive makeSphere(Vec3 center, float radius)
{
    requireFinite(center, "makeSphere", "center");
    requirePositive(radius, "makeSphere", "radius");
    Primitive prim;
    prim.shape = Shape::Sphere;
    prim.center = center;
    prim.radius = radius;
    return prim;
}

Primitive makeCylinderZ(float cx, float cy, float z0, float z1, float radius)
{
    requireFinite(cx, "makeCylinderZ", "cx");
    requireFinite(cy, "makeCylinderZ", "cy");
    requireFinite(z0, "makeCylinderZ", "z0");
    requireFinite(z1, "makeCylinderZ", "z1");
    requireLess(z0, z1, "makeCylinderZ", "z");
    requirePositive(radius, "makeCylinderZ", "radius");
    Primitive prim;
    prim.shape = Shape::CylinderZ;
    prim.center = Vec3(cx, cy, (z0 + z1) * 0.5f);
    prim.halfSize = Vec3(0.0f, 0.0f, (z1 - z0) * 0.5f);
    prim.radius = radius;
    return prim;
}

Primitive makeRect(float x0, float y0, float x1, float y1)
{
    return makeBox(Vec3(x0, y0, -kExtrudeHalfHeight), Vec3(x1, y1, kExtrudeHalfHeight));
}

Primitive makeCircle(float cx, float cy, float radius)
{
    return makeCylinderZ(cx, cy, -kExtrudeHalfHeight, kExtrudeHalfHeight, radius);
}

void Scene::add(Primitive shape, Op op, std::uint8_t material)
{
    if (op == Op::Union && material == 0) {
        throw std::invalid_argument(
            "Scene::add: a union needs a material from 1 to 255, 0 means empty");
    }
    shape.op = op;
    shape.material = op == Op::Union ? material : std::uint8_t{0};
    shape.reserved = 0;
    primitives_.push_back(shape);
}

SdfSample Scene::evaluate(Vec3 p) const
{
    return evaluatePrimitives(primitives_.data(), primitives_.size(), p);
}

float Scene::distance(Vec3 p) const
{
    return evaluate(p).distance;
}

std::uint8_t Scene::material(Vec3 p) const
{
    return evaluate(p).material;
}

const std::vector<Primitive>& Scene::primitives() const
{
    return primitives_;
}

std::size_t Scene::size() const
{
    return primitives_.size();
}

bool Scene::empty() const
{
    return primitives_.empty();
}

}

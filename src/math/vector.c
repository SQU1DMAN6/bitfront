#include "../../include/bf_math.h"

#include <math.h>

float clampf (
    float value, float low, float high
)
{
    return fminf(fmaxf(value, low), high);
}

float mixf (
    float from, float to, float t
)
{
    return from + (to - from) * t;
}

Vec3 vadd (
    Vec3 a, Vec3 b
)
{
    return V3(a.x + b.x, a.y + b.y, a.z + b.z);
}

Vec3 vsub (
    Vec3 a, Vec3 b
)
{
    return V3(a.x - b.x, a.y - b.y, a.z - b.z);
}

Vec3 vscale (
    Vec3 a, float scale
)
{
    return V3(a.x * scale, a.y * scale, a.z * scale);
}

float vdot (
    Vec3 a, Vec3 b
)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 vcross (
    Vec3 a, Vec3 b
)
{
    return V3(a.y * b.z - a.z * b.y,
              a.z * b.x - a.x * b.z,
              a.x * b.y - a.y * b.x);
}

float vlength (
    Vec3 a
)
{
    return sqrtf(vdot(a, a));
}

Vec3 vnormal (
    Vec3 a
)
{
    float length = vlength(a);
    return length > 1e-8f ? vscale(a, 1.0f / length)
                          : V3(0, 0, 0);
}

Vec3 vmix (
    Vec3 a, Vec3 b, float t
)
{
    return vadd(a, vscale(vsub(b, a), t));
}

Bounds bounds_empty (
    void
)
{
    return (Bounds){V3(INFINITY, INFINITY, INFINITY),
                    V3(-INFINITY, -INFINITY, -INFINITY)};
}

Bounds bounds_include (
    Bounds bounds, Vec3 p
)
{
    return (Bounds){V3(fminf(bounds.min.x, p.x),
                       fminf(bounds.min.y, p.y),
                       fminf(bounds.min.z, p.z)),
                    V3(fmaxf(bounds.max.x, p.x),
                       fmaxf(bounds.max.y, p.y),
                       fmaxf(bounds.max.z, p.z))};
}

int bounds_overlap (
    Bounds a, Bounds b
)
{
    return a.min.x <= b.max.x && a.max.x >= b.min.x &&
           a.min.y <= b.max.y && a.max.y >= b.min.y &&
           a.min.z <= b.max.z && a.max.z >= b.min.z;
}

#include "../../include/collision.h"

#include <math.h>

bool ray_triangle (
    Vec3 origin,
    Vec3 direction,
    Triangle t,
    float limit,
    RayHit *hit
)
{
    Vec3 ab = vsub(t.b, t.a), ac = vsub(t.c, t.a);
    Vec3 p = vcross(direction, ac);
    float determinant = vdot(ab, p);
    if (fabsf(determinant) < 1e-7f)
    {
        return false;
    }
    float inverse = 1 / determinant;
    Vec3 offset = vsub(origin, t.a);
    float u = vdot(offset, p) * inverse;
    Vec3 q = vcross(offset, ab);
    float v = vdot(direction, q) * inverse;
    float distance = vdot(ac, q) * inverse;
    const float tolerance = 1e-6f;
    if (u < -tolerance || v < -tolerance ||
        u + v > 1 + tolerance || distance < 0 ||
        distance > limit)
    {
        return false;
    }
    *hit = (RayHit){
        .distance = distance,
        .point = vadd(origin, vscale(direction, distance)),
        .normal = vnormal(vcross(ab, ac))};
    return true;
}

#include "../../include/bf_quat.h"

#include <math.h>

Quat quat_mul (
    Quat a, Quat b
)
{
    return (Quat){
        a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z,
        a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
        a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
        a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w};
}

Quat quat_unit (
    Quat q
)
{
    float size = sqrtf(q.w * q.w + q.x * q.x + q.y * q.y +
                       q.z * q.z);
    return size > 1e-8f ? (Quat){q.w / size,
                                 q.x / size,
                                 q.y / size,
                                 q.z / size}
                        : QUAT_IDENTITY;
}

Quat quat_inverse (
    Quat q
)
{
    return (Quat){q.w, -q.x, -q.y, -q.z};
}

Quat quat_axis (
    Vec3 axis, float angle
)
{
    Vec3 v = vscale(axis, sinf(angle * .5f));
    return (Quat){cosf(angle * .5f), v.x, v.y, v.z};
}

Quat quat_angles (
    float pitch, float yaw, float roll
)
{
    return quat_mul(quat_axis(V3(0, 1, 0), yaw),
                    quat_mul(quat_axis(V3(1, 0, 0), pitch),
                             quat_axis(V3(0, 0, 1), roll)));
}

Quat quat_basis (
    Vec3 right, Vec3 up, Vec3 back
)
{
    float trace = right.x + up.y + back.z;
    Quat q;
    if (trace > 0)
    {
        float s = sqrtf(1 + trace) * 2;
        q = (Quat){s * .25f,
                   (up.z - back.y) / s,
                   (back.x - right.z) / s,
                   (right.y - up.x) / s};
    }
    else if (right.x > up.y && right.x > back.z)
    {
        float s = sqrtf(1 + right.x - up.y - back.z) * 2;
        q = (Quat){(up.z - back.y) / s,
                   s * .25f,
                   (up.x + right.y) / s,
                   (back.x + right.z) / s};
    }
    else if (up.y > back.z)
    {
        float s = sqrtf(1 + up.y - right.x - back.z) * 2;
        q = (Quat){(back.x - right.z) / s,
                   (up.x + right.y) / s,
                   s * .25f,
                   (back.y + up.z) / s};
    }
    else
    {
        float s = sqrtf(1 + back.z - right.x - up.y) * 2;
        q = (Quat){(right.y - up.x) / s,
                   (back.x + right.z) / s,
                   (back.y + up.z) / s,
                   s * .25f};
    }
    return quat_unit(q);
}

Quat quat_between (
    Vec3 from, Vec3 to
)
{
    float dot = vdot(from, to);
    if (dot < -.9999f)
    {
        Vec3 axis =
            fabsf(from.x) < .7f ? V3(1, 0, 0) : V3(0, 1, 0);
        return quat_axis(vnormal(vcross(from, axis)),
                         BF_PI);
    }
    Vec3 cross = vcross(from, to);
    return quat_unit((Quat){
        1 + dot, cross.x, cross.y, cross.z});
}

Quat quat_blend (
    Quat a, Quat b, float t
)
{
    if (a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z < 0)
    {
        b = (Quat){-b.w, -b.x, -b.y, -b.z};
    }
    return quat_unit((Quat){mixf(a.w, b.w, t),
                            mixf(a.x, b.x, t),
                            mixf(a.y, b.y, t),
                            mixf(a.z, b.z, t)});
}

Vec3 quat_error (
    Quat target, Quat current
)
{
    Quat difference =
        quat_mul(target, quat_inverse(current));
    Vec3 axis =
        V3(difference.x, difference.y, difference.z);
    float magnitude = vlength(axis);
    if (magnitude < 1e-7f)
    {
        return V3(0, 0, 0);
    }
    float angle =
        2 * atan2f(magnitude, fabsf(difference.w));
    return vscale(
        axis, copysignf(angle / magnitude, difference.w)
    );
}

Vec3 quat_rotate (
    Quat q, Vec3 v
)
{
    Vec3 u = V3(q.x, q.y, q.z);
    Vec3 twice = vscale(vcross(u, v), 2);
    return vadd(vadd(v, vscale(twice, q.w)),
                vcross(u, twice));
}

Mat4 quat_matrix (
    Quat q
)
{
    Vec3 x = quat_rotate(q, V3(1, 0, 0)),
         y = quat_rotate(q, V3(0, 1, 0)),
         z = quat_rotate(q, V3(0, 0, 1));
    return (Mat4){{x.x,
                   x.y,
                   x.z,
                   0,
                   y.x,
                   y.y,
                   y.z,
                   0,
                   z.x,
                   z.y,
                   z.z,
                   0,
                   0,
                   0,
                   0,
                   1}};
}

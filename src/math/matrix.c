#include "../../include/bf_math.h"

#include <math.h>

Mat4 mat_identity (
    void
)
{
    return (Mat4){
        {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
}

Mat4 mat_mul (
    Mat4 a, Mat4 b
)
{
    Mat4 result = {0};
    for (int column = 0; column < 4; column++)
    {
        for (int row = 0; row < 4; row++)
        {
            for (int k = 0; k < 4; k++)
            {
                result.m[column * 4 + row] +=
                    a.m[k * 4 + row] * b.m[column * 4 + k];
            }
        }
    }
    return result;
}

Mat4 mat_translate (
    Vec3 offset
)
{
    Mat4 result = mat_identity();
    result.m[12] = offset.x;
    result.m[13] = offset.y;
    result.m[14] = offset.z;
    return result;
}

Mat4 mat_scale (
    Vec3 scale
)
{
    return (Mat4){{scale.x,
                   0,
                   0,
                   0,
                   0,
                   scale.y,
                   0,
                   0,
                   0,
                   0,
                   scale.z,
                   0,
                   0,
                   0,
                   0,
                   1}};
}

Mat4 mat_rotation (
    Vec3 axis, float angle
)
{
    float c = cosf(angle), s = sinf(angle), t = 1 - c;
    float x = axis.x, y = axis.y, z = axis.z;
    return (Mat4){{t * x * x + c,
                   t * x * y + s * z,
                   t * x * z - s * y,
                   0,
                   t * x * y - s * z,
                   t * y * y + c,
                   t * y * z + s * x,
                   0,
                   t * x * z + s * y,
                   t * y * z - s * x,
                   t * z * z + c,
                   0,
                   0,
                   0,
                   0,
                   1}};
}

Mat4 mat_perspective (
    float fov, float aspect, float near, float far
)
{
    float f = 1.0f / tanf(fov * .5f);
    return (Mat4){{f / aspect,
                   0,
                   0,
                   0,
                   0,
                   f,
                   0,
                   0,
                   0,
                   0,
                   (far + near) / (near - far),
                   -1,
                   0,
                   0,
                   2 * far * near / (near - far),
                   0}};
}

Mat4 mat_view (
    Vec3 eye, Vec3 forward, Vec3 up
)
{
    Vec3 right = vnormal(vcross(forward, up));
    Vec3 vertical = vcross(right, forward);
    return (Mat4){{right.x,
                   vertical.x,
                   -forward.x,
                   0,
                   right.y,
                   vertical.y,
                   -forward.y,
                   0,
                   right.z,
                   vertical.z,
                   -forward.z,
                   0,
                   -vdot(right, eye),
                   -vdot(vertical, eye),
                   vdot(forward, eye),
                   1}};
}

Vec3 mat_point (
    Mat4 transform, Vec3 p
)
{
    const float *m = transform.m;
    return V3(m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12],
              m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
              m[2] * p.x + m[6] * p.y + m[10] * p.z +
                  m[14]);
}

#ifndef BF_QUAT_H
#define BF_QUAT_H

#include "bf_math.h"

typedef struct
{
    float w, x, y, z;
} Quat;

#define QUAT_IDENTITY ((Quat){1, 0, 0, 0})

Quat quat_mul (Quat a, Quat b);
Quat quat_unit (Quat q);
Quat quat_inverse (Quat q);
Quat quat_axis (Vec3 axis, float angle);
Quat quat_angles (float pitch, float yaw, float roll);
Quat quat_basis (Vec3 right, Vec3 up, Vec3 back);
Quat quat_between (Vec3 from, Vec3 to);
Quat quat_blend (Quat a, Quat b, float t);
Vec3 quat_error (Quat target, Quat current);
Vec3 quat_rotate (Quat q, Vec3 v);
Mat4 quat_matrix (Quat q);

#endif

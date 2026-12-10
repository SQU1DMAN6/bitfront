#ifndef BF_MATH_H
#define BF_MATH_H

typedef struct
{
    float x, y, z;
} Vec3;
typedef struct
{
    float m[16];
} Mat4;
typedef struct
{
    Vec3 min, max;
} Bounds;

#define V3(x, y, z) ((Vec3){x, y, z})
#define BF_PI 3.14159265358979323846f

float clampf (float value, float low, float high);
float mixf (float from, float to, float t);
Vec3 vadd (Vec3 a, Vec3 b);
Vec3 vsub (Vec3 a, Vec3 b);
Vec3 vscale (Vec3 a, float scale);
float vdot (Vec3 a, Vec3 b);
Vec3 vcross (Vec3 a, Vec3 b);
float vlength (Vec3 a);
Vec3 vnormal (Vec3 a);
Vec3 vmix (Vec3 a, Vec3 b, float t);
Bounds bounds_empty (void);
Bounds bounds_include (Bounds bounds, Vec3 point);
int bounds_overlap (Bounds a, Bounds b);

/* Column-major matrices act on column vectors. Angles are
 * in radians. */
Mat4 mat_identity (void);
Mat4 mat_mul (Mat4 a, Mat4 b);
Mat4 mat_translate (Vec3 offset);
Mat4 mat_scale (Vec3 scale);
Mat4 mat_rotation (Vec3 unit_axis, float angle);
Mat4 mat_perspective (float vertical_fov,
                      float aspect,
                      float near,
                      float far);
Mat4 mat_view (Vec3 eye, Vec3 forward, Vec3 up);
Vec3 mat_point (Mat4 transform, Vec3 point);

#endif

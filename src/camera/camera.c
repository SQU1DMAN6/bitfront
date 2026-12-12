#include "../../include/camera.h"

#include <math.h>

Vec3 camera_forward (
    float yaw, float pitch
)
{
    return V3(sinf(yaw) * cosf(pitch),
              sinf(pitch),
              -cosf(yaw) * cosf(pitch));
}

Vec3 camera_up (
    CameraView view
)
{
    Vec3 forward = camera_forward(view.yaw, view.pitch);
    Vec3 right = vnormal(vcross(forward, V3(0, 1, 0)));
    Vec3 up = vcross(right, forward);
    return vadd(vscale(up, cosf(view.roll)),
                vscale(right, sinf(view.roll)));
}

Mat4 camera_attachment (
    CameraView view, Vec3 socket
)
{
    Vec3 forward = camera_forward(view.yaw, view.pitch);
    Vec3 up = camera_up(view);
    Vec3 right = vcross(forward, up);
    Mat4 basis = {{right.x,
                   right.y,
                   right.z,
                   0,
                   up.x,
                   up.y,
                   up.z,
                   0,
                   -forward.x,
                   -forward.y,
                   -forward.z,
                   0,
                   view.eye.x,
                   view.eye.y,
                   view.eye.z,
                   1}};
    Mat4 tilt =
        mat_mul(mat_rotation(V3(0, 1, 0),
                             view.attachment_rotation.y),
                mat_rotation(V3(1, 0, 0),
                             view.attachment_rotation.x));
    return mat_mul(
        basis,
        mat_mul(mat_translate(vadd(socket,
                                   view.attachment_offset)),
                tilt)
    );
}

CameraConfig camera_defaults (
    void
)
{
    return (CameraConfig){.fov = 67 * BF_PI / 180,
                          .sensitivity = .003f,
                          .linear_rate = 25,
                          .angular_rate = 25,
                          .max_head_lag = .040f,
                          .sway_amount = 1,
                          .sway_rate = 12};
}

void camera_init (
    Camera *camera, CameraConfig config, Vec3 eye
)
{
    *camera = (Camera){
        .head = QUAT_IDENTITY,
        .current = {.eye = eye, .fov = config.fov}};
    camera->previous = camera->current;
}

void camera_look (
    Camera *camera, CameraConfig config, float x, float y
)
{
    camera->target_yaw += x * config.sensitivity;
    camera->target_pitch =
        clampf(camera->target_pitch -
                   y * config.sensitivity,
               -1.49f,
               1.49f);
    if (fabsf(camera->target_yaw) > 2 * BF_PI)
    {
        float turns =
            truncf(camera->target_yaw / (2 * BF_PI));
        float turn = turns * 2 * BF_PI;
        camera->target_yaw -= turn;
        camera->current.yaw -= turn;
        camera->previous.yaw -= turn;
    }
}

CameraView camera_present (
    const Camera *camera, float alpha
)
{
    CameraView a = camera->previous, b = camera->current;
    return (CameraView){
        .eye = vmix(a.eye, b.eye, alpha),
        .attachment_offset = vmix(a.attachment_offset,
                                  b.attachment_offset,
                                  alpha),
        .attachment_rotation = vmix(a.attachment_rotation,
                                    b.attachment_rotation,
                                    alpha),
        .yaw = mixf(a.yaw, b.yaw, alpha),
        .pitch = mixf(a.pitch, b.pitch, alpha),
        .roll = mixf(a.roll, b.roll, alpha),
        .fov = b.fov};
}

void camera_free_look (
    Camera *camera,
    CameraConfig config,
    bool held,
    float x,
    float y,
    float dt
)
{
    camera->free_look = held;
    if (held)
    {
        float limit = camera->third_person ? BF_PI : 1.78f;
        camera->free_yaw =
            clampf(camera->free_yaw +
                       x * config.sensitivity,
                   -limit,
                   limit);
        camera->free_pitch =
            clampf(camera->free_pitch -
                       y * config.sensitivity,
                   -1.28f,
                   1.28f);
    }
    else
    {
        float decay = expf(-13 * dt);
        camera->free_yaw *= decay;
        camera->free_pitch *= decay;
    }
}

CameraView camera_display (
    const Camera *camera,
    CameraView view,
    const CollisionWorld *world
)
{
    if (!camera->third_person)
    {
        return view;
    }

    view.pitch = clampf(view.pitch - .14f, -1.46f, 1.46f);
    view.roll *= .21f;
    Vec3 pivot = vsub(view.eye, V3(0, .27f, 0));
    RayHit floor;
    if (collision_ground(world, view.eye, .67f, &floor))
    {
        pivot.y = fmaxf(pivot.y, floor.point.y + .16f);
    }
    Vec3 forward = camera_forward(view.yaw, view.pitch);
    Vec3 right = vnormal(vcross(forward, V3(0, 1, 0)));
    Vec3 boom =
        vadd(vscale(forward, -2.85f), vscale(right, .28f));
    float reach = 1;
    const float radius = .095f;
    if (collision_capsule(
            world, pivot, pivot, radius, -INFINITY
        ))
    {
        /* A lean or recovery can bring the head next to a
           wall. Re-anchor the boom over the physical
           pelvis. */
        pivot.x = camera->body_origin.x;
        pivot.z = camera->body_origin.z;
    }
    if (collision_capsule(world,
                          pivot,
                          vadd(pivot, boom),
                          radius,
                          -INFINITY))
    {
        float clear = 0;
        for (unsigned i = 0; i < 9; i++)
        {
            float mid = (clear + reach) * .5f;
            if (collision_capsule(world,
                                  pivot,
                                  vadd(pivot,
                                       vscale(boom, mid)),
                                  radius,
                                  -INFINITY))
            {
                reach = mid;
            }
            else
            {
                clear = mid;
            }
        }
        reach = fmaxf(0, clear - .015f);
        if (reach < .08f)
        {
            /* The head remains a safe camera anchor in
             * confined spaces. */
            return view;
        }
    }
    view.eye = vadd(pivot, vscale(boom, reach));
    return view;
}

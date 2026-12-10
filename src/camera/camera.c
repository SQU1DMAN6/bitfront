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
        float turn =
            copysignf(2 * BF_PI, camera->target_yaw);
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

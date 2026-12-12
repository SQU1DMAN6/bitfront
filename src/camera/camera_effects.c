#include "../../include/camera.h"

#include <math.h>

void camera_update (
    Camera *camera,
    CameraConfig config,
    const Rig *rig,
    float dt
)
{
    camera->previous = camera->current;
    CameraView *view = &camera->current;
    Vec3 origin = rig->body[PELVIS].joint;
    if (camera->tracking)
    {
        /* Follow transport immediately. Damp movement of
         * the head relative to the body rather than adding
         * steering lag. */
        Vec3 shift = vsub(origin, camera->body_origin);
        if (vlength(shift) < .50f)
        {
            view->eye =
                vadd(view->eye, V3(shift.x, 0, shift.z));
        }
    }
    camera->tracking = true;
    camera->body_origin = origin;
    Vec3 lag = vscale(vsub(view->eye, rig->eye),
                      expf(-config.linear_rate * dt));
    float length = vlength(lag);
    if (length > config.max_head_lag)
    {
        lag = vscale(lag, config.max_head_lag / length);
    }
    view->eye = vadd(rig->eye, lag);
    Vec3 rig_forward = quat_rotate(rig->head, V3(0, 0, -1));
    Vec3 rig_up = quat_rotate(rig->head, V3(0, 1, 0));
    float rig_yaw = atan2f(rig_forward.x, -rig_forward.z);
    Vec3 rig_right = V3(cosf(rig_yaw), 0, sinf(rig_yaw));
    float rig_roll =
        atan2f(vdot(rig_up, rig_right),
               vdot(rig_up,
                    vcross(rig_right, rig_forward)));
    /* A collision-constrained head pose must not lock
     * camera aim. */
    float pitch =
        clampf(camera->target_pitch + camera->free_pitch,
               -1.49f,
               1.49f);
    float yaw_goal = camera->target_yaw + camera->free_yaw;
    Quat look = quat_angles(pitch, -yaw_goal, rig_roll);
    camera->head =
        quat_blend(camera->head,
                   look,
                   1 - expf(-config.angular_rate * dt));
    Vec3 forward = quat_rotate(camera->head, V3(0, 0, -1));
    Vec3 up = quat_rotate(camera->head, V3(0, 1, 0));
    float yaw = atan2f(forward.x, -forward.z);
    view->yaw += remainderf(yaw - view->yaw, 2 * BF_PI);
    view->pitch = asinf(clampf(forward.y, -1, 1));
    Vec3 right = V3(cosf(view->yaw), 0, sinf(view->yaw));
    view->roll = atan2f(vdot(up, right),
                        vdot(up, vcross(right, forward)));
    if (rig->vault_style == VAULT_SUPPORTED)
    {
        /* Absorb the large roll of the initial weight
         * transfer while leaving the head's measured tilt
         * and gaze responsive. */
        const float limit = .28f;
        view->roll = limit * tanhf(view->roll / limit);
    }
    view->fov = config.fov;

    float blend = 1 - expf(-config.sway_rate * dt);
    Vec3 relative = vsub(rig->body[UPPER_TORSO].velocity,
                         rig->body[HEAD].velocity);
    Vec3 offset =
        V3(clampf(vdot(relative, right) * .024f,
                  -.025f,
                  .025f),
           clampf(relative.y * .02f, -.018f, .018f),
           clampf(vdot(relative, forward) * .02f,
                  -.018f,
                  .018f));
    Vec3 rotation =
        V3((view->pitch - pitch) * .15f,
           remainderf(view->yaw - yaw_goal, 2 * BF_PI) *
               .13f,
           0);
    view->attachment_offset =
        vmix(view->attachment_offset,
             vscale(offset, config.sway_amount),
             blend);
    view->attachment_rotation =
        vmix(view->attachment_rotation,
             vscale(rotation, config.sway_amount),
             blend);
}

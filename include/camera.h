#ifndef BF_CAMERA_H
#define BF_CAMERA_H

#include "rig.h"

typedef struct
{
    float fov, sensitivity, linear_rate, angular_rate;
    float max_head_lag, sway_amount, sway_rate;
} CameraConfig;

typedef struct
{
    Vec3 eye, attachment_offset, attachment_rotation;
    float yaw, pitch, roll, fov;
} CameraView;

typedef struct
{
    CameraView previous, current;
    Quat head;
    Vec3 body_origin;
    bool tracking;
    float target_yaw, target_pitch;
    float free_yaw, free_pitch;
    bool free_look, third_person;
} Camera;

/* Angles are in radians. Mouse input is relative and
 * measured in pixels. */
CameraConfig camera_defaults (void);
void camera_init (Camera *camera,
                  CameraConfig config,
                  Vec3 eye);
void camera_look (Camera *camera,
                  CameraConfig config,
                  float x,
                  float y);
void camera_free_look (Camera *camera,
                       CameraConfig config,
                       bool held,
                       float x,
                       float y,
                       float dt);
CameraView camera_display (const Camera *camera,
                           CameraView view,
                           const CollisionWorld *world);
void camera_update (Camera *camera,
                    CameraConfig config,
                    const Rig *rig,
                    float dt);
CameraView camera_present (const Camera *camera,
                           float alpha);
Vec3 camera_forward (float yaw, float pitch);
Vec3 camera_up (CameraView view);
Mat4 camera_attachment (CameraView view, Vec3 socket);

#endif

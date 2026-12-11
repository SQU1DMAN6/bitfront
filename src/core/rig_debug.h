#ifndef BF_RIG_DEBUG_H
#define BF_RIG_DEBUG_H

#include "../../include/camera.h"
#include "../../include/movement.h"

enum
{
    DEBUG_BODIES = 1 << 0,
    DEBUG_JOINTS = 1 << 1,
    DEBUG_AXES = 1 << 2,
    DEBUG_COLLIDERS = 1 << 3,
    DEBUG_CENTRE = 1 << 4,
    DEBUG_CONTACTS = 1 << 5,
    DEBUG_ALL = (1 << 6) - 1
};

bool rig_debug_layers (const char *text, unsigned *mask);
bool rig_debug_add (Scene *scene,
                    const Rig *previous,
                    const Rig *current,
                    float alpha,
                    unsigned mask,
                    const PlayerSupport *support);
CameraView rig_debug_view (CameraView first_person,
                           const Rig *rig,
                           const CollisionWorld *world);
void rig_debug_sample (const Rig *rig, const char *name);

#endif

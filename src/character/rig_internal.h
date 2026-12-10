#ifndef BF_RIG_INTERNAL_H
#define BF_RIG_INTERNAL_H

#include "../../include/rig.h"

enum
{
    LEFT_LEG,
    RIGHT_LEG
};

void rig_gait (Rig *rig,
               const CollisionWorld *world,
               RigIntent intent,
               float dt);
void rig_leg_contacts (Rig *rig,
                       const CollisionWorld *world,
                       float dt);
void rig_targets (Rig *rig, RigIntent intent);

#endif

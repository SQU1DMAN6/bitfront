#ifndef BF_MOVEMENT_INTERNAL_H
#define BF_MOVEMENT_INTERNAL_H

#include "../../include/movement.h"

bool player_support (const CollisionWorld *world,
                     Vec3 near,
                     float upper,
                     float lower,
                     float radius,
                     float *height);
bool vault_step_onto (Player *p,
                      const CollisionWorld *world,
                      MoveConfig config,
                      Vec3 direction,
                      bool automatic);
bool vault_begin (Player *player,
                  const CollisionWorld *world,
                  MoveConfig config,
                  Vec3 forward,
                  bool running);
typedef enum
{
    VAULT_ACTIVE,
    VAULT_LANDED,
    VAULT_TRIPPED
} VaultResult;
VaultResult vault_advance (Player *player,
                           const CollisionWorld *world,
                           MoveConfig config,
                           MoveInput input,
                           float dt);
void player_update_rig (Player *p,
                        const CollisionWorld *world,
                        MoveConfig config,
                        MoveInput input,
                        float dt);
bool limbs_bear_weight (const Player *p,
                        const CollisionWorld *world,
                        float drop);
bool opposed_support (const PlayerSupport *support);
void body_support (Player *p,
                   const CollisionWorld *world,
                   MoveConfig config,
                   float dt);
VaultPose vault_pose (const Player *player);

#endif

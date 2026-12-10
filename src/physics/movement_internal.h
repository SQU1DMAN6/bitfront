#ifndef BF_MOVEMENT_INTERNAL_H
#define BF_MOVEMENT_INTERNAL_H

#include "../../include/movement.h"

bool player_support (const CollisionWorld *world,
                     Vec3 near,
                     float upper,
                     float lower,
                     float radius,
                     float *height);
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
bool vault_withdraw (Player *player,
                     const CollisionWorld *world,
                     MoveConfig config,
                     float dt);
VaultPose vault_pose (const Player *player);

#endif

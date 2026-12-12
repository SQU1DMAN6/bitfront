#ifndef BF_MOVEMENT_H
#define BF_MOVEMENT_H

#include "rig.h"

typedef enum
{
    STANDING,
    WALKING,
    RUNNING,
    CROUCHING,
    PRONE,
    VAULTING,
    FALLING,
    JUMPING,
    AIRBORNE,
    LANDING,
    TUMBLED,
    RECOVERING,
    BRACED
} MoveState;
typedef enum
{
    UPRIGHT,
    CROUCHED,
    LYING
} Posture;

typedef struct
{
    float height, speed;
} Stance;

typedef struct
{
    Stance stance[3];
    float run_speed, acceleration, braking, air_control,
        turn_acceleration, gravity, jump_speed;
    float radius, step_up, ground_snap, wall_stop_angle,
        max_lean;
    float recovery_timeout;
    float vault_reach, vault_height, vault_span,
        vault_duration, vault_step_height,
        vault_hurdle_height;
} MoveConfig;

typedef struct
{
    float forward, right, yaw, pitch, lean;
    bool run, crouch, prone, vault, jump;
} MoveInput;

typedef struct
{
    Vec3 start, landing, direction, ankle_start[2],
        ankle_end[2], hand;
    float crown, lift, elapsed, duration, entry_speed,
        travel, ascent, descent, near_edge, far_edge,
        launch_distance, launch_time, phase, stalled;
    VaultStyle style;
    int lead, hand_side;
    bool raised, launched;
} VaultPlan;

typedef enum
{
    SUPPORT_AIR,
    SUPPORT_FEET,
    SUPPORT_BODY,
    SUPPORT_MULTIPLE,
    SUPPORT_CONSTRAINED
} SupportKind;

typedef struct
{
    SupportKind kind;
    SurfaceContact contacts[8];
    size_t count;
    float resisted_time, normal_load;
} PlayerSupport;

const char *support_name (SupportKind kind);
typedef struct
{
    Rig rig;
    Vec3 feet, velocity, spawn, wall_normal;
    VaultPlan traversal;
    PlayerSupport support;
    Vec3 approach_point, approach_direction;
    float approach_time;
    float prone_clearance_time;
    float landing_time, impact, recovery_time, fall_side,
        fall_yaw, failed_vault_time, jump_time,
        blocked_time;
    uint32_t invalid_state_mask;
    Posture posture;
    MoveState state;
    bool infeasible, grounded, blocked, vaulting,
        jump_active, overlap_reported, contact_reported,
        recovery_diagnosed;
} Player;

const char *vault_style_name (VaultStyle style);

/* World units are metres. Advance with a constant
 * simulation interval. */
MoveConfig movement_defaults (void);
bool player_init (Player *player,
                  const CollisionWorld *world,
                  MoveConfig config,
                  Vec3 spawn);
void player_update (Player *player,
                    const CollisionWorld *world,
                    MoveConfig config,
                    MoveInput input,
                    float dt);
const char *movement_state_name (MoveState state);

#endif

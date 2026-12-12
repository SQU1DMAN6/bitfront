#ifndef BF_RIG_H
#define BF_RIG_H

#include "bf_quat.h"
#include "collision.h"
#include <stdint.h>

typedef enum
{
    PELVIS,
    LOWER_TORSO,
    UPPER_TORSO,
    HEAD,
    LEFT_ARM,
    LEFT_FOREARM,
    RIGHT_ARM,
    RIGHT_FOREARM,
    LEFT_THIGH,
    LEFT_SHIN,
    LEFT_FOOT,
    RIGHT_THIGH,
    RIGHT_SHIN,
    RIGHT_FOOT,
    RIG_BODY_COUNT
} RigPart;

typedef enum
{
    RIG_HINGE,
    RIG_BALL
} RigJoint;

typedef struct
{
    int parent;
    RigJoint joint;
    Vec3 attachment, centre, axis, minimum, maximum;
    float mass, radius, half_length, stiffness, damping,
        max_torque;
} RigSegment;

typedef struct
{
    Vec3 joint, position, velocity, angular_velocity,
        joint_velocity;
    Vec3 inertia, torque, target_velocity;
    Quat local, orientation, target;
} RigBody;

typedef struct
{
    Vec3 target, plant, lift_from, contact_point, normal,
        friction;
    float slip, error, contact_force, separation, phase,
        swing_start;
    bool planted, touching, uneven, released;
} RigFoot;

typedef enum
{
    VAULT_NONE,
    VAULT_STEP,
    VAULT_HURDLE,
    VAULT_SUPPORTED
} VaultStyle;

typedef struct
{
    Vec3 ankle[2], hand, forward;
    float fold, lateral, amount, hand_weight, compression;
    VaultStyle style;
    int lead, hand_side;
    bool planted[2];
} VaultPose;

typedef struct
{
    RigBody body[RIG_BODY_COUNT];
    RigFoot foot[2];
    Vec3 centre_of_mass, root_force, eye, support_origin;
    Vec3 hand_target, wrist, hand_point, hand_normal;
    VaultStyle vault_style;
    bool hand_contact;
    int hand_side, lead_foot;
    float hand_load;
    float stride_rate, stride_target, stride_weight,
        stride_weight_target;
    uint32_t stride_seed;
    Quat head, look_goal;
    float mass, support_y, support_speed,
        support_compression, phase, run_blend, activity;
    float lean, turn, joint_error;
} Rig;

typedef struct
{
    Vec3 support, velocity;
    VaultPose vault;
    float yaw, pitch, lean, lean_limit, impact, fall,
        fall_side, fall_yaw;
    int posture;
    bool grounded, running;
} RigIntent;

/* The hierarchy stores joint angles in parent coordinates.
 * Linear positions and velocities are reconstructed from
 * the constrained chain. */
Quat rig_vault_fold (VaultPose pose, float angle);
const RigSegment *rig_segments (void);
const char *rig_part_name (RigPart part);
void rig_init (Rig *rig,
               const CollisionWorld *world,
               RigIntent intent);
void rig_update (Rig *rig,
                 const CollisionWorld *world,
                 RigIntent intent,
                 float dt);
/* Low-pose collision queries test a translated pose without
 * mutating the rig. The core query excludes the limbs,
 * which remain constrained by rig_limit_low_pose.
 */
bool rig_low_blocked (const Rig *rig,
                      const CollisionWorld *world,
                      Vec3 support,
                      Vec3 *normal);
bool rig_low_core_blocked (const Rig *rig,
                           const CollisionWorld *world,
                           Vec3 support,
                           Vec3 *normal);
bool rig_low_sweep (const Rig *before,
                    const Rig *rig,
                    const CollisionWorld *world);
bool rig_limit_low_pose (Rig *rig,
                         const Rig *before,
                         const CollisionWorld *world,
                         float dt);
Vec3 rig_motor (Rig *rig,
                Vec3 velocity,
                Vec3 intent,
                float gain,
                float turn_acceleration,
                bool supported,
                float dt);

#endif

#include "../../include/movement.h"
#include "rig_internal.h"

#include <math.h>

#define RIG_VECTOR(x, y, z) {x, y, z}

#define BALL(parent,                                       \
             anchor,                                       \
             centre,                                       \
             axis,                                         \
             mass,                                         \
             radius,                                       \
             length,                                       \
             lo,                                           \
             hi,                                           \
             kp,                                           \
             kd,                                           \
             torque)                                       \
    {parent,                                               \
     RIG_BALL,                                             \
     anchor,                                               \
     centre,                                               \
     axis,                                                 \
     lo,                                                   \
     hi,                                                   \
     mass,                                                 \
     radius,                                               \
     length,                                               \
     kp,                                                   \
     kd,                                                   \
     torque}
#define HINGE(parent,                                      \
              anchor,                                      \
              centre,                                      \
              axis,                                        \
              mass,                                        \
              radius,                                      \
              length,                                      \
              lo,                                          \
              hi,                                          \
              kp,                                          \
              kd,                                          \
              torque)                                      \
    {parent,                                               \
     RIG_HINGE,                                            \
     anchor,                                               \
     centre,                                               \
     axis,                                                 \
     RIG_VECTOR(lo, 0, 0),                                 \
     RIG_VECTOR(hi, 0, 0),                                 \
     mass,                                                 \
     radius,                                               \
     length,                                               \
     kp,                                                   \
     kd,                                                   \
     torque}

/* Capsule axes are in each body's local frame. Hinge axes
 * are local X. */
static const RigSegment segments[RIG_BODY_COUNT] = {
    [PELVIS] = BALL(-1,
                    RIG_VECTOR(0, 0, 0),
                    RIG_VECTOR(0, 0, 0),
                    RIG_VECTOR(1, 0, 0),
                    12,
                    .109f,
                    .080f,
                    RIG_VECTOR(-3.2f, -3.2f, -3.2f),
                    RIG_VECTOR(3.2f, 3.2f, 3.2f),
                    105,
                    18,
                    145),
    [LOWER_TORSO] = BALL(PELVIS,
                         RIG_VECTOR(0, .10f, 0),
                         RIG_VECTOR(0, .102f, 0),
                         RIG_VECTOR(0, 1, 0),
                         9,
                         .104f,
                         .036f,
                         RIG_VECTOR(-.95f, -.45f, -.53f),
                         RIG_VECTOR(.37f, .45f, .53f),
                         66,
                         9,
                         65),
    [UPPER_TORSO] = BALL(LOWER_TORSO,
                         RIG_VECTOR(0, .205f, 0),
                         RIG_VECTOR(0, .132f, 0),
                         RIG_VECTOR(0, 1, 0),
                         16,
                         .143f,
                         .062f,
                         RIG_VECTOR(-.74f, -.65f, -.48f),
                         RIG_VECTOR(.43f, .65f, .48f),
                         105,
                         14,
                         88),
    [HEAD] = BALL(UPPER_TORSO,
                  RIG_VECTOR(0, .315f, 0),
                  RIG_VECTOR(0, .101f, 0),
                  RIG_VECTOR(0, 1, 0),
                  4.4f,
                  .094f,
                  .044f,
                  RIG_VECTOR(-1.48f, -1.35f, -.89f),
                  RIG_VECTOR(2.40f, 1.35f, .89f),
                  50,
                  2.7f,
                  33),
    [LEFT_ARM] = BALL(UPPER_TORSO,
                      RIG_VECTOR(-.186f, .227f, 0),
                      RIG_VECTOR(0, -.144f, 0),
                      RIG_VECTOR(0, 1, 0),
                      2.3f,
                      .047f,
                      .095f,
                      RIG_VECTOR(-1.48f, -.63f, -1.42f),
                      RIG_VECTOR(1.84f, .63f, .95f),
                      17,
                      2.4f,
                      19),
    [LEFT_FOREARM] = HINGE(LEFT_ARM,
                           RIG_VECTOR(0, -.288f, 0),
                           RIG_VECTOR(0, -.132f, 0),
                           RIG_VECTOR(0, 1, 0),
                           1.4f,
                           .040f,
                           .093f,
                           -.03f,
                           2.35f,
                           13,
                           1.7f,
                           17),
    [RIGHT_ARM] = BALL(UPPER_TORSO,
                       RIG_VECTOR(.186f, .227f, 0),
                       RIG_VECTOR(0, -.144f, 0),
                       RIG_VECTOR(0, 1, 0),
                       2.3f,
                       .047f,
                       .095f,
                       RIG_VECTOR(-1.48f, -.63f, -.95f),
                       RIG_VECTOR(1.84f, .63f, 1.42f),
                       17,
                       2.4f,
                       19),
    [RIGHT_FOREARM] = HINGE(RIGHT_ARM,
                            RIG_VECTOR(0, -.288f, 0),
                            RIG_VECTOR(0, -.132f, 0),
                            RIG_VECTOR(0, 1, 0),
                            1.4f,
                            .040f,
                            .093f,
                            -.03f,
                            2.35f,
                            13,
                            1.7f,
                            17),
    [LEFT_THIGH] = BALL(PELVIS,
                        RIG_VECTOR(-.102f, -.035f, 0),
                        RIG_VECTOR(0, -.195f, 0),
                        RIG_VECTOR(0, 1, 0),
                        7.2f,
                        .073f,
                        .122f,
                        RIG_VECTOR(-1.73f, -.73f, -.90f),
                        RIG_VECTOR(2.25f, .73f, .73f),
                        155,
                        10.5f,
                        114),
    [LEFT_SHIN] = HINGE(LEFT_THIGH,
                        RIG_VECTOR(0, -.390f, 0),
                        RIG_VECTOR(0, -.1925f, 0),
                        RIG_VECTOR(0, 1, 0),
                        3.4f,
                        .053f,
                        .139f,
                        -2.55f,
                        .035f,
                        124,
                        4.8f,
                        85),
    [LEFT_FOOT] = BALL(LEFT_SHIN,
                       RIG_VECTOR(0, -.385f, 0),
                       RIG_VECTOR(0, -.003f, -.066f),
                       RIG_VECTOR(0, 0, 1),
                       1.05f,
                       .046f,
                       .083f,
                       RIG_VECTOR(-1.22f, -.51f, -.55f),
                       RIG_VECTOR(1.73f, .51f, .55f),
                       13,
                       1.25f,
                       18),
    [RIGHT_THIGH] = BALL(PELVIS,
                         RIG_VECTOR(.102f, -.035f, 0),
                         RIG_VECTOR(0, -.195f, 0),
                         RIG_VECTOR(0, 1, 0),
                         7.2f,
                         .073f,
                         .122f,
                         RIG_VECTOR(-1.73f, -.73f, -.73f),
                         RIG_VECTOR(2.25f, .73f, .90f),
                         125,
                         12,
                         100),
    [RIGHT_SHIN] = HINGE(RIGHT_THIGH,
                         RIG_VECTOR(0, -.390f, 0),
                         RIG_VECTOR(0, -.1925f, 0),
                         RIG_VECTOR(0, 1, 0),
                         3.4f,
                         .053f,
                         .139f,
                         -2.55f,
                         .035f,
                         124,
                         4.8f,
                         85),
    [RIGHT_FOOT] = BALL(RIGHT_SHIN,
                        RIG_VECTOR(0, -.385f, 0),
                        RIG_VECTOR(0, -.003f, -.066f),
                        RIG_VECTOR(0, 0, 1),
                        1.05f,
                        .046f,
                        .083f,
                        RIG_VECTOR(-1.22f, -.51f, -.55f),
                        RIG_VECTOR(1.73f, .51f, .55f),
                        13,
                        1.25f,
                        18)};

#undef RIG_VECTOR
#undef BALL
#undef HINGE

const RigSegment *rig_segments (
    void
)
{
    return segments;
}

const char *rig_part_name (
    RigPart part
)
{
    static const char *const names[] = {"pelvis",
                                        "lower-torso",
                                        "upper-torso",
                                        "head",
                                        "left-upper-arm",
                                        "left-forearm",
                                        "right-upper-arm",
                                        "right-forearm",
                                        "left-thigh",
                                        "left-shin",
                                        "left-foot",
                                        "right-thigh",
                                        "right-shin",
                                        "right-foot"};
    return names[part];
}

static Vec3 bounded (
    Vec3 vector, float maximum
)
{
    float magnitude = vlength(vector);
    return magnitude > maximum
               ? vscale(vector, maximum / magnitude)
               : vector;
}

static void place_body (
    Rig *rig, RigPart part
)
{
    const RigSegment *segment = &segments[part];
    RigBody *body = &rig->body[part];
    if (segment->parent >= 0)
    {
        const RigBody *parent = &rig->body[segment->parent];
        body->joint =
            vadd(parent->joint,
                 quat_rotate(parent->orientation,
                             segment->attachment));
        body->orientation =
            quat_unit(quat_mul(parent->orientation,
                               body->local));
    }
    else
    {
        body->orientation = body->local;
    }
    body->position = vadd(body->joint,
                          quat_rotate(body->orientation,
                                      segment->centre));
}

static Quat limit_joint (
    const RigSegment *segment, Quat pose, Vec3 *velocity
)
{
    if (segment->parent < 0)
    {
        return pose;
    }
    Vec3 angle = quat_error(pose, QUAT_IDENTITY);
    Vec3 constrained = V3(clampf(angle.x,
                                 segment->minimum.x,
                                 segment->maximum.x),
                          clampf(angle.y,
                                 segment->minimum.y,
                                 segment->maximum.y),
                          clampf(angle.z,
                                 segment->minimum.z,
                                 segment->maximum.z));
    if (angle.x != constrained.x &&
        velocity->x * (angle.x - constrained.x) > 0)
    {
        velocity->x = 0;
    }
    if (angle.y != constrained.y &&
        velocity->y * (angle.y - constrained.y) > 0)
    {
        velocity->y = 0;
    }
    if (angle.z != constrained.z &&
        velocity->z * (angle.z - constrained.z) > 0)
    {
        velocity->z = 0;
    }
    if (segment->joint == RIG_HINGE)
    {
        velocity->y = velocity->z = 0;
    }
    float size = vlength(constrained);
    return size > 1e-7f
               ? quat_axis(vscale(constrained, 1 / size),
                           size)
               : QUAT_IDENTITY;
}

static Vec3 capsule_reaction (
    const CollisionWorld *world,
    const RigSegment *segment,
    const RigBody *body,
    Vec3 velocity,
    bool foot
)
{
    Vec3 axis =
        quat_rotate(body->orientation, segment->axis);
    Vec3 torque = V3(0, 0, 0);
    for (int sample = -1; sample <= 1; sample++)
    {
        Vec3 point =
            vadd(body->position,
                 vscale(axis,
                        sample * segment->half_length));
        RayHit floor;
        Vec3 above = vadd(point, V3(0, .12f, 0));
        if (collision_ground(
                world, above, segment->radius + .12f, &floor
            ))
        {
            float depth =
                segment->radius - (point.y - floor.point.y);
            float spring = foot ? 3600 : 1900;
            float force = clampf(
                depth * spring - velocity.y * 26, 0, 260
            );
            torque =
                vadd(torque,
                     vcross(vsub(point, body->joint),
                            vscale(floor.normal, force)));
        }
        Vec3 lateral = V3(velocity.x, 0, velocity.z);
        if (vlength(lateral) > .025f)
        {
            Vec3 normal;
            Vec3 base =
                vadd(point,
                     V3(0, -segment->radius - .045f, 0));
            if (collision_contact(world,
                                  base,
                                  segment->radius,
                                  2 * segment->radius +
                                      .051f,
                                  lateral,
                                  &normal))
            {
                float force = clampf(
                    -vdot(lateral, normal) * 48, 0, 170
                );
                torque =
                    vadd(torque,
                         vcross(vsub(point, body->joint),
                                vscale(normal, force)));
            }
        }
    }
    return torque;
}

static void drive_body (
    Rig *rig,
    const CollisionWorld *world,
    RigPart part,
    float dt
)
{
    RigBody *body = &rig->body[part];
    const RigSegment *segment = &segments[part];
    Quat frame =
        segment->parent < 0
            ? QUAT_IDENTITY
            : rig->body[segment->parent].orientation;
    Vec3 rate = body->target_velocity;
    float stiffness = segment->stiffness;
    if (part == HEAD)
    {
        Vec3 ignored = V3(0, 0, 0);
        body->target =
            limit_joint(segment,
                        quat_mul(quat_inverse(frame),
                                 rig->look_goal),
                        &ignored);
        /* Neck stabilisation counters angular velocity of
         * the chest in the joint's frame. The constrained
         * motor still drives the head and retains residual
         * motion from impacts. */
        Vec3 chest =
            rig->body[UPPER_TORSO].angular_velocity;
        float gain = rig->vault_style == VAULT_SUPPORTED
                         ? .98f
                         : .75f;
        rate = bounded(quat_rotate(quat_inverse(frame),
                                   vscale(chest, -gain)),
                       13);
        if (rig->vault_style == VAULT_SUPPORTED)
        {
            stiffness *= 1.65f;
        }
    }
    if (rig->vault_style == VAULT_SUPPORTED &&
        part <= UPPER_TORSO)
    {
        stiffness *= 1.28f;
    }
    Vec3 error = quat_error(body->target, body->local);
    Vec3 damping = vsub(body->joint_velocity, rate);
    Vec3 torque = vsub(vscale(error, stiffness),
                       vscale(damping, segment->damping));

    if (segment->parent >= 0)
    {
        Vec3 gravity =
            vcross(vsub(body->position, body->joint),
                   V3(0, -segment->mass * 9.81f, 0));
        bool foot = part == LEFT_FOOT || part == RIGHT_FOOT;
        Vec3 reaction = capsule_reaction(
            world, segment, body, body->velocity, foot
        );
        if (part >= LEFT_THIGH)
        {
            int side = part < RIGHT_THIGH ? 0 : 1;
            const RigFoot *sole = &rig->foot[side];
            Vec3 load =
                vscale(sole->normal,
                       fminf(sole->contact_force, 160) *
                           .18f);
            load = vadd(load, vscale(sole->friction, .32f));
            reaction = vadd(reaction,
                            vcross(vsub(sole->contact_point,
                                        body->joint),
                                   load));
        }
        if (rig->hand_contact && rig->hand_side >= 0)
        {
            RigPart arm =
                rig->hand_side == 0 ? LEFT_ARM : RIGHT_ARM;
            if (part == arm || part == arm + 1)
            {
                Vec3 load = vscale(rig->hand_normal,
                                   rig->hand_load * .16f);
                reaction = vadd(reaction,
                                vcross(vsub(rig->wrist,
                                            body->joint),
                                       load));
            }
        }
        if (part == HEAD)
        {
            /* The neck anticipates the static head weight.
             * Contact impulses still pass through the head
             * and shoulder joints. */
            gravity = vscale(gravity, .13f);
        }
        torque = vadd(torque,
                      quat_rotate(quat_inverse(frame),
                                  vadd(gravity, reaction)));
    }
    if (segment->joint == RIG_HINGE)
    {
        torque.y = torque.z = 0;
    }
    body->torque = bounded(torque, segment->max_torque);
    Vec3 acceleration =
        V3(body->torque.x / body->inertia.x,
           body->torque.y / body->inertia.y,
           body->torque.z / body->inertia.z);
    body->joint_velocity =
        bounded(vadd(body->joint_velocity,
                     vscale(acceleration, dt)),
                15);
    float speed = vlength(body->joint_velocity);
    if (speed > 1e-7f)
    {
        Quat increment =
            quat_axis(vscale(body->joint_velocity,
                             1 / speed),
                      speed * dt);
        body->local =
            quat_unit(quat_mul(increment, body->local));
    }
    body->local = limit_joint(segment,
                              body->local,
                              &body->joint_velocity);
}

static float pelvis_height (
    RigIntent intent
)
{
    if (intent.posture == LYING)
    {
        return .206f;
    }
    if (intent.posture == CROUCHED)
    {
        return .495f;
    }
    return .840f - (intent.vault.style == VAULT_SUPPORTED
                        ? intent.vault.compression
                        : .037f * intent.vault.amount);
}

static void measurements (
    Rig *rig
)
{
    rig->centre_of_mass = V3(0, 0, 0);
    rig->joint_error = 0;
    for (int i = 0; i < RIG_BODY_COUNT; i++)
    {
        const RigSegment *segment = &segments[i];
        const RigBody *body = &rig->body[i];
        rig->centre_of_mass =
            vadd(rig->centre_of_mass,
                 vscale(body->position,
                        segment->mass / rig->mass));
        if (segment->parent >= 0)
        {
            const RigBody *parent =
                &rig->body[segment->parent];
            Vec3 socket =
                vadd(parent->joint,
                     quat_rotate(parent->orientation,
                                 segment->attachment));
            rig->joint_error =
                fmaxf(rig->joint_error,
                      vlength(vsub(socket, body->joint)));
        }
    }
    const RigBody *head = &rig->body[HEAD];
    rig->head = head->orientation;
    rig->eye = vadd(head->joint,
                    quat_rotate(head->orientation,
                                V3(0, .180f, -.045f)));
}

void rig_init (
    Rig *rig, const CollisionWorld *world, RigIntent intent
)
{
    *rig = (Rig){.stride_seed = UINT32_C(0x475b43a1),
                 .stride_rate = 1,
                 .stride_target = 1,
                 .stride_weight = 1,
                 .stride_weight_target = 1,
                 .hand_side = -1,
                 .support_origin = intent.support};
    rig->support_y =
        intent.support.y + pelvis_height(intent);
    for (int i = 0; i < RIG_BODY_COUNT; i++)
    {
        const RigSegment *segment = &segments[i];
        RigBody *body = &rig->body[i];
        rig->mass += segment->mass;
        float radial = .5f * segment->mass *
                       segment->radius * segment->radius;
        float length =
            2 * (segment->radius + segment->half_length);
        float transverse =
            segment->mass *
            (length * length +
             3 * segment->radius * segment->radius) /
            12;
        body->inertia =
            V3(fmaxf(.035f,
                     mixf(transverse,
                          radial,
                          fabsf(segment->axis.x))),
               fmaxf(.035f,
                     mixf(transverse,
                          radial,
                          fabsf(segment->axis.y))),
               fmaxf(.035f,
                     mixf(transverse,
                          radial,
                          fabsf(segment->axis.z))));
        body->local = body->target = QUAT_IDENTITY;
    }
    rig->body[PELVIS].joint = V3(intent.support.x,
                                 rig->support_y,
                                 intent.support.z);
    for (int i = 0; i < RIG_BODY_COUNT; i++)
    {
        place_body(rig, (RigPart)i);
    }
    rig_gait(rig, world, intent, 0);
    rig_targets(rig, intent);
    for (int i = 0; i < RIG_BODY_COUNT; i++)
    {
        RigBody *body = &rig->body[i];
        body->local = limit_joint(&segments[i],
                                  body->target,
                                  &body->joint_velocity);
        place_body(rig, (RigPart)i);
    }
    rig_leg_contacts(rig, world, 0);
    measurements(rig);
}

void rig_update (
    Rig *rig,
    const CollisionWorld *world,
    RigIntent intent,
    float dt
)
{
    rig->support_origin = intent.support;
    rig->vault_style = intent.vault.style;
    rig_gait(rig, world, intent, dt);
    float contact = fmaxf(rig->foot[0].contact_force,
                          rig->foot[1].contact_force);
    float wave = rig->phase * 4 * BF_PI;
    float walk =
        (.0039f * cosf(wave) + .0018f * sinf(wave)) *
        rig->activity;
    float run = (.0108f * cosf(wave + .46f) -
                 .0036f * cosf(wave * 2)) *
                rig->activity;
    float lift =
        intent.grounded && intent.posture == UPRIGHT
            ? mixf(walk, run, rig->run_blend) *
                  rig->stride_weight
            : 0;
    float lowered =
        intent.grounded && intent.posture == UPRIGHT
            ? mixf(.040f, .054f, rig->run_blend) *
                  rig->activity
            : (intent.vault.style == VAULT_HURDLE ? .044f
                                                  : 0);
    float target_y = intent.support.y +
                     pelvis_height(intent) + lift - lowered;
    float reference_speed =
        intent.grounded ? 0 : intent.velocity.y;
    if (intent.vault.compression > 0)
    {
        reference_speed -= (intent.vault.compression -
                            rig->support_compression) /
                           dt;
    }
    rig->support_compression = intent.vault.compression;
    float acceleration =
        (target_y - rig->support_y) * 235 +
        (reference_speed - rig->support_speed) * 28;
    acceleration +=
        intent.grounded ? clampf(contact * .012f, 0, 3) : 0;
    if (intent.vault.style == VAULT_SUPPORTED)
    {
        acceleration += rig->hand_load * .018f;
    }
    if (intent.impact > 0)
    {
        rig->support_speed -=
            clampf(intent.impact * .17f, 0, .95f);
    }
    rig->support_speed +=
        clampf(acceleration, -55, 55) * dt;
    rig->support_y += rig->support_speed * dt;
    if (intent.vault.style == VAULT_NONE &&
        intent.fall <= 0)
    {
        rig->support_y = clampf(rig->support_y,
                                target_y - .12f,
                                target_y + .16f);
    }

    Vec3 previous[RIG_BODY_COUNT];
    Quat orientation[RIG_BODY_COUNT],
        targets[RIG_BODY_COUNT];
    for (int i = 0; i < RIG_BODY_COUNT; i++)
    {
        previous[i] = rig->body[i].position;
        orientation[i] = rig->body[i].orientation;
        targets[i] = rig->body[i].target;
    }
    rig->body[PELVIS].joint = V3(intent.support.x,
                                 rig->support_y,
                                 intent.support.z);
    rig_targets(rig, intent);
    for (int i = 0; i < RIG_BODY_COUNT; i++)
    {
        RigBody *body = &rig->body[i];
        Vec3 discarded = V3(0, 0, 0);
        body->target = limit_joint(&segments[i],
                                   body->target,
                                   &discarded);
        Vec3 rate = bounded(vscale(quat_error(body->target,
                                              targets[i]),
                                   1 / dt),
                            11);
        float response = 0;
        if (i >= LEFT_THIGH)
        {
            int side = i < RIGHT_THIGH ? 0 : 1;
            response =
                rig->foot[side].planted ? .88f : .61f;
        }
        else if (intent.vault.style == VAULT_SUPPORTED)
        {
            /* Follow the fold and weight shift with the
             * current motor target velocity. Constraint
             * limits still govern each joint. */
            response = i <= UPPER_TORSO
                           ? .96f
                           : (i == HEAD ? 0 : .65f);
        }
        body->target_velocity = vmix(body->target_velocity,
                                     vscale(rate, response),
                                     1 - expf(-29 * dt));
    }
    /* Substeps keep the narrow foot and neck inertias
     * stable with contact torque and the stiffer motor
     * settings. */
    for (int step = 0; step < 4; step++)
    {
        for (int i = 0; i < RIG_BODY_COUNT; i++)
        {
            drive_body(rig, world, (RigPart)i, dt * .25f);
            place_body(rig, (RigPart)i);
        }
    }
    for (int i = 0; i < RIG_BODY_COUNT; i++)
    {
        RigBody *body = &rig->body[i];
        body->velocity =
            vscale(vsub(body->position, previous[i]),
                   1 / dt);
        body->angular_velocity =
            vscale(quat_error(body->orientation,
                              orientation[i]),
                   1 / dt);
    }
    rig->lead_foot = intent.vault.lead;
    rig->hand_side = intent.vault.style == VAULT_SUPPORTED
                         ? intent.vault.hand_side
                         : -1;
    rig->hand_target = intent.vault.hand;
    rig->hand_load = 0;
    rig->hand_contact = false;
    rig->wrist = V3(0, 0, 0);
    if (rig->hand_side >= 0)
    {
        RigPart support = rig->hand_side == 0
                              ? LEFT_FOREARM
                              : RIGHT_FOREARM;
        const RigBody *arm = &rig->body[support];
        Vec3 wrist_offset =
            vscale(segments[support].centre, 2);
        rig->wrist = vadd(arm->joint,
                          quat_rotate(arm->orientation,
                                      wrist_offset));
        Vec3 lateral = vsub(rig->wrist, rig->hand_target);
        RayHit hit;
        if (intent.vault.hand_weight > .65f &&
            hypotf(lateral.x, lateral.z) < .23f &&
            collision_ground(world,
                             vadd(rig->wrist,
                                  V3(0, .140f, 0)),
                             .255f,
                             &hit) &&
            fabsf(hit.point.y - rig->hand_target.y) < .15f)
        {
            float gap = rig->wrist.y - hit.point.y;
            rig->hand_point = hit.point;
            rig->hand_normal = hit.normal;
            rig->hand_contact = true;
            rig->hand_load = clampf((.115f - gap) * 1950 -
                                        arm->velocity.y * 9,
                                    0,
                                    280) *
                             intent.vault.hand_weight;
        }
    }
    rig_leg_contacts(rig, world, dt);
    measurements(rig);
}

static void capsule_ends (
    const RigBody *body,
    const RigSegment *segment,
    Vec3 *a,
    Vec3 *b
)
{
    Vec3 axis = vscale(quat_rotate(body->orientation,
                                   segment->axis),
                       segment->half_length);
    *a = vsub(body->position, axis);
    *b = vadd(body->position, axis);
}

static bool rig_low_blocked_parts (
    const Rig *rig,
    const CollisionWorld *world,
    Vec3 support,
    int first,
    int end,
    Vec3 *normal
)
{
    Vec3 travel = vsub(support, rig->support_origin);
    for (int i = first; i < end; i++)
    {
        Vec3 a, b;
        capsule_ends(&rig->body[i], &segments[i], &a, &b);
        if (collision_capsule_contact(world,
                                      vadd(a, travel),
                                      vadd(b, travel),
                                      segments[i].radius -
                                          .006f,
                                      support.y + .08f,
                                      normal))
        {
            return true;
        }
    }
    return false;
}

bool rig_low_blocked (
    const Rig *rig,
    const CollisionWorld *world,
    Vec3 support,
    Vec3 *normal
)
{
    return rig_low_blocked_parts(
        rig, world, support, PELVIS, RIG_BODY_COUNT, normal
    );
}

bool rig_low_core_blocked (
    const Rig *rig,
    const CollisionWorld *world,
    Vec3 support,
    Vec3 *normal
)
{
    return rig_low_blocked_parts(
        rig, world, support, PELVIS, HEAD + 1, normal
    );
}

bool rig_low_sweep (
    const Rig *before,
    const Rig *rig,
    const CollisionWorld *world
)
{
    float floor = fmaxf(before->support_origin.y,
                        rig->support_origin.y) +
                  .08f;
    for (int i = 0; i < RIG_BODY_COUNT; i++)
    {
        Vec3 a, b, c, d;
        capsule_ends(
            &before->body[i], &segments[i], &a, &b
        );
        capsule_ends(&rig->body[i], &segments[i], &c, &d);
        float radius = segments[i].radius - .006f;
        if (collision_capsule(world, c, d, radius, floor) ||
            collision_capsule(world,
                              vmix(a, c, .5f),
                              vmix(b, d, .5f),
                              radius,
                              floor))
        {
            return true;
        }
    }
    return false;
}

static void place_chain (
    Rig *rig, int first
)
{
    for (int i = first; i < RIG_BODY_COUNT; i++)
    {
        place_body(rig, (RigPart)i);
    }
}

bool rig_limit_low_pose (
    Rig *rig,
    const Rig *before,
    const CollisionWorld *world,
    float dt
)
{
    if (!rig_low_sweep(before, rig, world))
    {
        return false;
    }

    /* The locomotion sweep already cleared root transport.
     * Start from that supported configuration and admit
     * motor movement joint by joint. A blocked chain does
     * not stop translation, gravity, or the other limbs. */
    RigBody proposed[RIG_BODY_COUNT];
    for (int i = 0; i < RIG_BODY_COUNT; i++)
    {
        proposed[i] = rig->body[i];
        rig->body[i].local = before->body[i].local;
    }
    place_chain(rig, 0);
    if (rig_low_blocked(
            rig, world, rig->support_origin, NULL
        ))
    {
        rig->support_y = before->support_y +
                         rig->support_origin.y -
                         before->support_origin.y;
        rig->support_speed = 0;
        rig->body[PELVIS].joint.y = rig->support_y;
        place_chain(rig, 0);
    }
    for (int i = 0; i < RIG_BODY_COUNT; i++)
    {
        RigBody *body = &rig->body[i];
        Quat start = body->local;
        for (int attempt = 0; attempt < 2; attempt++)
        {
            float amount = attempt == 0 ? .5f : 1;
            body->local = quat_blend(start,
                                     proposed[i].local,
                                     amount);
            place_chain(rig, i);
            if (rig_low_blocked(
                    rig, world, rig->support_origin, NULL
                ))
            {
                body->local =
                    attempt == 0
                        ? start
                        : quat_blend(start,
                                     proposed[i].local,
                                     .5f);
                body->joint_velocity = V3(0, 0, 0);
                place_chain(rig, i);
                break;
            }
        }
    }
    for (int i = 0; i < RIG_BODY_COUNT; i++)
    {
        RigBody *body = &rig->body[i];
        body->velocity =
            vscale(vsub(body->position,
                        before->body[i].position),
                   1 / dt);
        body->angular_velocity =
            vscale(quat_error(body->orientation,
                              before->body[i].orientation),
                   1 / dt);
    }
    rig_leg_contacts(rig, world, dt);
    measurements(rig);
    return true;
}

Vec3 rig_motor (
    Rig *rig,
    Vec3 velocity,
    Vec3 intent,
    float gain,
    float turn_acceleration,
    bool supported,
    float dt
)
{
    Vec3 change = vscale(vsub(intent, velocity),
                         1 - expf(-gain * dt));
    float current = vlength(velocity);
    if (current > .8f && vlength(intent) > .2f)
    {
        Vec3 direction = vscale(velocity, 1 / current);
        float along = vdot(change, direction);
        Vec3 lateral =
            vsub(change, vscale(direction, along));
        float turn_limit = turn_acceleration * dt;
        if (vdot(intent, direction) <
            .78f * vlength(intent))
        {
            along = fmaxf(along, -turn_limit);
        }
        change = vadd(vscale(direction, along),
                      bounded(lateral, turn_limit));
    }
    int contacts = (int)rig->foot[0].touching +
                   (int)rig->foot[1].touching;
    float traction =
        supported ? (contacts ? 1 : .96f) : .65f;
    rig->root_force =
        vscale(change, rig->mass * traction / dt);
    return vadd(velocity,
                vscale(rig->root_force, dt / rig->mass));
}

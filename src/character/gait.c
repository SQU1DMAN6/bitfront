#include "../../include/movement.h"
#include "rig_internal.h"

#include <math.h>

typedef struct
{
    float cadence, stance, reach, lift;
} Gait;

static Gait gait_profile (
    const Rig *rig, RigIntent intent
)
{
    if (intent.posture == LYING)
    {
        return (Gait){.61f, .79f, .11f, .029f};
    }
    if (intent.posture == CROUCHED)
    {
        return (Gait){.84f, .70f, .24f, .085f};
    }
    /* The run has a flight phase, longer placement and a
     * different swing profile. Blend the controls at the
     * gait transition. */
    float b = rig->run_blend;
    return (Gait){mixf(1.02f, 1.34f, b),
                  mixf(.60f, .44f, b),
                  mixf(.43f, .64f, b),
                  mixf(.103f, .207f, b)};
}

static float smooth (
    float t
)
{
    t = clampf(t, 0, 1);
    return t * t * (3 - 2 * t);
}

static Vec3 ground_target (
    const CollisionWorld *world,
    Vec3 point,
    Vec3 support,
    Vec3 *normal
)
{
    RayHit hit;
    Vec3 probe = V3(point.x, support.y + .50f, point.z);
    if (collision_ground(world, probe, 1.10f, &hit))
    {
        *normal = hit.normal;
        return vadd(hit.point, vscale(hit.normal, .054f));
    }
    *normal = V3(0, 1, 0);
    return V3(point.x, support.y + .054f, point.z);
}

void rig_gait (
    Rig *rig,
    const CollisionWorld *world,
    RigIntent intent,
    float dt
)
{
    Vec3 v = V3(intent.velocity.x, 0, intent.velocity.z);
    float speed = vlength(v);
    float rate = 1 - expf(-7.5f * dt);
    rig->run_blend =
        mixf(rig->run_blend, intent.running ? 1 : 0, rate);
    float activity =
        intent.grounded ? clampf(speed / 1.15f, 0, 1) : 0;
    rig->activity = mixf(rig->activity, activity, rate);
    Gait gait = gait_profile(rig, intent);
    if (intent.grounded && speed > .065f)
    {
        float plant_correction =
            rig->foot[0].uneven || rig->foot[1].uneven
                ? .965f
                : 1;
        float advance = gait.cadence * dt *
                        clampf(speed / .96f, .48f, 1) *
                        rig->stride_rate * plant_correction;
        float next = rig->phase + advance;
        if (next >= 1)
        {
            /* Vary each stride slightly. Smooth the change
             * over the following stance so the physical
             * head does not twitch. */
            rig->stride_seed =
                rig->stride_seed * UINT32_C(1664525) +
                UINT32_C(1013904223);
            float value = (float)(rig->stride_seed >> 8) /
                          16777216.0f;
            rig->stride_target = mixf(.89f, 1.11f, value);
            rig->stride_weight_target =
                mixf(.76f, 1.12f, 1 - value);
        }
        rig->phase = fmodf(next, 1);
    }
    float settle = 1 - expf(-4.4f * dt);
    rig->stride_rate =
        mixf(rig->stride_rate, rig->stride_target, settle);
    rig->stride_weight = mixf(rig->stride_weight,
                              rig->stride_weight_target,
                              settle);

    Vec3 front = V3(sinf(intent.yaw), 0, -cosf(intent.yaw));
    if (intent.vault.style != VAULT_NONE)
    {
        front = intent.vault.forward;
    }
    Vec3 right = V3(-front.z, 0, front.x);
    Vec3 travel =
        speed > .08f ? vscale(v, 1 / speed) : front;
    rig->turn = mixf(rig->turn,
                     vdot(v, right) * .040f,
                     1 - expf(-9 * dt));
    rig->lean =
        mixf(rig->lean, intent.lean, 1 - expf(-8 * dt));

    for (int side = 0; side < 2; side++)
    {
        RigFoot *foot = &rig->foot[side];
        float sign = side == LEFT_LEG ? -1 : 1;
        Vec3 neutral = vadd(
            intent.support,
            vscale(right,
                   sign * (intent.posture == LYING ? .191f
                                                   : .117f))
        );
        if (intent.posture == LYING)
        {
            neutral = vsub(neutral, vscale(front, .57f));
        }
        float phase = fmodf(rig->phase + .50f * side, 1);
        if (phase < foot->phase)
        {
            foot->released = false;
        }
        foot->phase = phase;
        Vec3 floor_normal;
        Vec3 rest = ground_target(
            world, neutral, intent.support, &floor_normal
        );
        if (intent.vault.style != VAULT_NONE)
        {
            foot->target = intent.vault.ankle[side];
            foot->normal = floor_normal;
            foot->planted = intent.vault.planted[side];
            if (foot->planted)
            {
                foot->plant = foot->target;
            }
            foot->lift_from = foot->target;
            foot->released = false;
            continue;
        }
        if (dt == 0 || (intent.grounded && speed < .065f))
        {
            foot->target = dt == 0
                               ? rest
                               : vmix(foot->target,
                                      rest,
                                      1 - expf(-9 * dt));
            foot->plant = foot->target;
            foot->lift_from = foot->target;
            foot->normal = floor_normal;
            foot->planted = true;
            foot->released = false;
            continue;
        }
        if (!intent.grounded)
        {
            Vec3 toe = neutral;
            toe.y = intent.support.y + .10f;
            foot->target = toe;
            foot->lift_from = toe;
            foot->normal = V3(0, 1, 0);
            foot->planted = false;
            foot->released = false;
            foot->swing_start = gait.stance;
            continue;
        }

        bool stance =
            phase < gait.stance && !foot->released;
        float reach =
            gait.reach *
            clampf(speed / (intent.running ? 3.6f : 1.9f),
                   .24f,
                   1);
        if (stance && !foot->planted)
        {
            Vec3 stride = V3(foot->target.x - neutral.x,
                             0,
                             foot->target.z - neutral.z);
            Vec3 plant =
                vdot(stride, travel) > .06f
                    ? foot->target
                    : vadd(neutral,
                           vscale(travel, reach * .53f));
            foot->plant = ground_target(
                world, plant, intent.support, &floor_normal
            );
        }
        Vec3 offset = V3(foot->plant.x - neutral.x,
                         0,
                         foot->plant.z - neutral.z);
        float trailing_limit =
            intent.posture == LYING
                ? .17f
                : .25f + .065f * rig->run_blend;
        if (stance &&
            vdot(offset, travel) < -trailing_limit)
        {
            foot->released = true;
            stance = false;
        }
        if (stance)
        {
            if (vlength(offset) > .51f)
            {
                /* Replant only on extreme lateral changes
                 * or after a fall. */
                foot->plant = ground_target(world,
                                            neutral,
                                            intent.support,
                                            &floor_normal);
            }
            foot->target = foot->plant;
            ground_target(world,
                          foot->target,
                          intent.support,
                          &floor_normal);
        }
        else
        {
            if (foot->planted)
            {
                foot->lift_from = foot->target;
                foot->swing_start =
                    fminf(phase, gait.stance);
            }
            float sweep =
                clampf((phase - foot->swing_start) /
                           (1 - foot->swing_start),
                       0,
                       1);
            Vec3 ahead =
                vadd(neutral, vscale(travel, reach * .77f));
            Vec3 next = ground_target(
                world, ahead, intent.support, &floor_normal
            );
            foot->target =
                vmix(foot->lift_from, next, smooth(sweep));
            float lift = sinf(BF_PI * sweep) * gait.lift;
            if (intent.running)
            {
                lift *=
                    .76f + .47f * sinf(.5f * BF_PI * sweep);
            }
            foot->target.y = fmaxf(foot->target.y + lift,
                                   rest.y + lift * .62f);
        }
        foot->normal = floor_normal;
        foot->planted = stance;
    }
}

static void target_leg (
    Rig *rig, RigIntent intent, int side, Vec3 forward
)
{
    RigPart thigh =
        side == LEFT_LEG ? LEFT_THIGH : RIGHT_THIGH;
    RigPart shin = (RigPart)(thigh + 1),
            foot = (RigPart)(thigh + 2);
    const RigSegment *segment = rig_segments();
    const RigBody *pelvis = &rig->body[PELVIS];
    Vec3 hip = vadd(pelvis->joint,
                    quat_rotate(pelvis->orientation,
                                segment[thigh].attachment));
    Vec3 wanted = vsub(rig->foot[side].target, hip);
    float length = vlength(wanted);
    const float upper = .390f, lower = .385f;
    Vec3 line = length > .01f ? vscale(wanted, 1 / length)
                              : V3(0, -1, 0);
    float reach =
        clampf(length, .225f, upper + lower - .007f);
    Vec3 bend_hint = forward;
    Vec3 side_axis = V3(-forward.z, 0, forward.x);
    if (intent.posture == LYING)
    {
        float outward = side == LEFT_LEG ? -1 : 1;
        bend_hint = vadd(vscale(forward, .65f),
                         vscale(side_axis, outward * .93f));
    }
    else if (intent.vault.style != VAULT_NONE)
    {
        float outward =
            intent.vault.hand_side >= 0
                ? (intent.vault.hand_side == 0 ? 1 : -1)
                : (side == LEFT_LEG ? -1 : 1);
        bend_hint = vadd(forward,
                         vscale(side_axis,
                                outward * .67f *
                                    intent.vault.amount));
    }
    Vec3 bend = vsub(bend_hint,
                     vscale(line, vdot(bend_hint, line)));
    if (vlength(bend) < .05f)
    {
        bend = vsub(V3(0, -1, 0), vscale(line, -line.y));
    }
    bend = vnormal(bend);
    float along =
        (reach * reach + upper * upper - lower * lower) /
        (2 * reach);
    Vec3 knee = vadd(
        vscale(line, along),
        vscale(bend,
               sqrtf(fmaxf(0,
                           upper * upper - along * along)))
    );
    Vec3 first = vnormal(knee);
    Vec3 second = vnormal(vsub(vscale(line, reach), knee));
    Vec3 hinge = vnormal(vcross(second, first));
    Vec3 up = vscale(first, -1);
    Quat upper_world =
        quat_basis(hinge, up, vcross(hinge, up));
    rig->body[thigh].target =
        quat_mul(quat_inverse(pelvis->orientation),
                 upper_world);
    float flex = -acosf(clampf(vdot(first, second), -1, 1));
    Quat lower_local =
        quat_axis(V3(1, 0, 0), clampf(flex, -2.55f, .035f));
    rig->body[shin].target = lower_local;
    Vec3 normal = rig->foot[side].normal;
    Vec3 right = vnormal(vcross(forward, normal));
    if (intent.posture == LYING)
    {
        normal =
            vnormal(vadd(normal, vscale(forward, .53f)));
        right = vnormal(vcross(forward, normal));
    }
    Quat foot_world =
        quat_basis(right, normal, vcross(right, normal));
    Quat lower_world = quat_mul(upper_world, lower_local);
    rig->body[foot].target =
        quat_mul(quat_inverse(lower_world), foot_world);
    rig->foot[side].error = fabsf(length - reach);
}

static void target_support_arm (
    Rig *rig, VaultPose vault
)
{
    RigPart upper =
        vault.hand_side == 0 ? LEFT_ARM : RIGHT_ARM;
    RigPart lower = (RigPart)(upper + 1);
    const RigBody *torso = &rig->body[UPPER_TORSO];
    const RigSegment *spec = rig_segments();
    Vec3 shoulder =
        vadd(torso->joint,
             quat_rotate(torso->orientation,
                         spec[upper].attachment));
    Vec3 displacement = vsub(vault.hand, shoulder);
    float length = vlength(displacement);
    float humerus = -spec[lower].attachment.y;
    float forearm = -2 * spec[lower].centre.y;
    if (length < .035f)
    {
        return;
    }
    Vec3 line = vscale(displacement, 1 / length);
    Vec3 right = V3(-vault.forward.z, 0, vault.forward.x);
    Vec3 bend = vadd(
        vscale(right, vault.hand_side == 0 ? -.66f : .66f),
        vadd(V3(0, .28f, 0), vscale(vault.forward, -.68f))
    );
    bend =
        vnormal(vsub(bend, vscale(line, vdot(bend, line))));
    float reach =
        clampf(length, .16f, humerus + forearm - .005f);
    float along = (reach * reach + humerus * humerus -
                   forearm * forearm) /
                  (2 * reach);
    Vec3 elbow =
        vadd(vscale(line, along),
             vscale(bend,
                    sqrtf(fmaxf(
                        0, humerus * humerus - along * along
                    ))));
    Vec3 first = vnormal(elbow);
    Vec3 second = vnormal(vsub(vscale(line, reach), elbow));
    Vec3 axis = vnormal(vcross(first, second));
    Vec3 up = vscale(first, -1);
    Quat shoulder_target =
        quat_mul(quat_inverse(torso->orientation),
                 quat_basis(axis, up, vcross(axis, up)));
    Quat elbow_target = quat_axis(
        V3(1, 0, 0),
        acosf(clampf(vdot(first, second), -1, 1))
    );
    rig->body[upper].target =
        quat_blend(rig->body[upper].target,
                   shoulder_target,
                   vault.hand_weight);
    rig->body[lower].target =
        quat_blend(rig->body[lower].target,
                   elbow_target,
                   vault.hand_weight);
}

Quat rig_vault_fold (
    VaultPose pose, float angle
)
{
    float side = pose.hand_side == 0 ? 1 : -1;
    Vec3 hinge = V3(-cosf(pose.lateral),
                    0,
                    side * sinf(pose.lateral));
    return quat_axis(hinge, angle * pose.fold);
}

void rig_targets (
    Rig *rig, RigIntent intent
)
{
    float arc = rig->phase * 2 * BF_PI;
    float stride = sinf(arc) * rig->activity;
    float transfer = cosf(arc) * rig->activity;
    float running = rig->run_blend;
    float lower = 0, upper = 0, pelvis = 0;
    if (intent.posture == CROUCHED)
    {
        pelvis = -.18f;
        lower = -.47f;
        upper = -.40f;
    }
    else if (intent.posture == LYING)
    {
        pelvis = -1.13f;
        lower = -.39f;
        upper = .005f;
    }
    else
    {
        pelvis = -.060f * running * rig->activity -
                 .085f * intent.vault.amount;
        lower = -.10f * running * rig->activity -
                .055f * intent.vault.amount;
        upper = -.060f * running * rig->activity -
                .052f * intent.vault.amount;
    }
    float body_yaw = intent.vault.style == VAULT_NONE
                         ? intent.yaw
                         : atan2f(intent.vault.forward.x,
                                  -intent.vault.forward.z);
    rig->body[PELVIS].target =
        quat_angles(pelvis,
                    -body_yaw,
                    transfer * mixf(.019f, .037f, running) -
                        rig->turn * .37f);
    rig->body[LOWER_TORSO].target = quat_angles(
        lower, -stride * .048f, -transfer * .025f
    );
    float lean_scale =
        intent.posture == LYING
            ? .40f
            : (intent.posture == CROUCHED ? .77f : 1);
    float lean =
        -rig->lean * intent.lean_limit * lean_scale;
    rig->body[UPPER_TORSO].target =
        quat_angles(upper,
                    stride * mixf(.085f, .15f, running),
                    lean + transfer * .019f +
                        rig->turn * .54f);
    if (intent.vault.style == VAULT_SUPPORTED)
    {
        VaultPose pose = intent.vault;
        Quat facing = quat_axis(V3(0, 1, 0), -body_yaw);
        Quat hips =
            quat_mul(facing, rig_vault_fold(pose, .27f));
        float weight = smooth(clampf(pose.fold * 3, 0, 1));
        rig->body[PELVIS].target = quat_blend(
            rig->body[PELVIS].target, hips, weight
        );
        Quat spine = rig_vault_fold(pose, .67f);
        Quat chest = rig_vault_fold(pose, .34f);
        rig->body[LOWER_TORSO].target = quat_blend(
            rig->body[LOWER_TORSO].target, spine, weight
        );
        rig->body[UPPER_TORSO].target = quat_blend(
            rig->body[UPPER_TORSO].target, chest, weight
        );
    }
    if (intent.fall > 0)
    {
        Quat side = quat_angles(-.48f,
                                -intent.fall_yaw,
                                intent.fall_side * 1.20f);
        rig->body[PELVIS].target = quat_blend(
            rig->body[PELVIS].target, side, intent.fall
        );
        rig->body[LOWER_TORSO].target = quat_blend(
            rig->body[LOWER_TORSO].target,
            quat_angles(-.30f, 0, intent.fall_side * .33f),
            intent.fall
        );
        rig->body[UPPER_TORSO].target = quat_blend(
            rig->body[UPPER_TORSO].target,
            quat_angles(-.39f, 0, intent.fall_side * .24f),
            intent.fall
        );
    }
    rig->look_goal = quat_angles(
        intent.pitch + stride * mixf(.004f, .008f, running),
        -intent.yaw,
        lean * .40f + transfer * mixf(.004f, .009f, running)
    );
    rig->body[HEAD].target = quat_mul(
        quat_inverse(rig->body[UPPER_TORSO].orientation),
        rig->look_goal
    );

    float arm = mixf(.34f, .77f, running) * stride;
    float elbow = mixf(.27f, 1.16f, running) *
                  (.55f + .45f * rig->activity);
    if (intent.posture == LYING)
    {
        elbow = 1.17f;
        arm *= .35f;
    }
    float brace = intent.posture == LYING
                      ? .92f
                      : intent.vault.amount * .48f;
    rig->body[LEFT_ARM].target = quat_angles(
        -arm + brace, 0, -.11f - intent.vault.amount * .19f
    );
    rig->body[RIGHT_ARM].target = quat_angles(
        arm + brace, 0, .11f + intent.vault.amount * .19f
    );
    rig->body[LEFT_FOREARM].target =
        quat_axis(V3(1, 0, 0),
                  elbow + intent.vault.amount * .28f);
    rig->body[RIGHT_FOREARM].target =
        rig->body[LEFT_FOREARM].target;
    Vec3 forward =
        V3(sinf(intent.yaw), 0, -cosf(intent.yaw));
    if (intent.vault.style != VAULT_NONE)
    {
        forward = intent.vault.forward;
    }
    if (intent.vault.style == VAULT_SUPPORTED &&
        intent.vault.hand_weight > 0)
    {
        target_support_arm(rig, intent.vault);
    }
    for (int side = 0; side < 2; side++)
    {
        target_leg(rig, intent, side, forward);
    }
}

void rig_leg_contacts (
    Rig *rig, const CollisionWorld *world, float dt
)
{
    for (int i = 0; i < 2; i++)
    {
        RigFoot *foot = &rig->foot[i];
        const RigBody *body =
            &rig->body[i == 0 ? LEFT_FOOT : RIGHT_FOOT];
        const float radius = .046f;
        float separation = .20f;
        RayHit nearest = {0};
        for (int sample = -1; sample <= 1; sample++)
        {
            Vec3 point =
                vadd(body->position,
                     quat_rotate(body->orientation,
                                 V3(0, 0, sample * .075f)));
            Vec3 above = vadd(point, V3(0, .20f, 0));
            RayHit hit;
            if (collision_ground(world, above, .38f, &hit))
            {
                float gap = point.y - radius - hit.point.y;
                if (gap < separation)
                {
                    separation = gap;
                    nearest = hit;
                }
            }
        }
        bool touching = separation <= .048f;
        foot->touching = touching;
        foot->separation = separation;
        foot->contact_point = nearest.point;
        Vec3 lever = vsub(nearest.point, body->position);
        Vec3 velocity =
            vadd(body->velocity,
                 vcross(body->angular_velocity, lever));
        Vec3 tangent =
            vsub(velocity,
                 vscale(nearest.normal,
                        vdot(velocity, nearest.normal)));
        float slip = touching ? vlength(tangent) : 0;
        foot->slip =
            dt > 0
                ? mixf(foot->slip, slip, 1 - expf(-18 * dt))
                : 0;
        float friction = foot->planted && touching
                             ? fminf(125, 55 * slip)
                             : 0;
        foot->friction =
            vscale(vnormal(tangent), -friction);
        foot->uneven = touching && nearest.normal.y < .95f;
        foot->contact_force =
            touching ? clampf(-separation * 3500 -
                                  body->velocity.y * 35,
                              0,
                              320)
                     : 0;
    }
}

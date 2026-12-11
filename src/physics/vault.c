#include "../../include/log.h"
#include "movement_internal.h"

#include <math.h>

const char *vault_style_name (
    VaultStyle style
)
{
    static const char *const names[] = {
        "none", "step-over", "hurdle", "hand-supported"};
    return names[style];
}

static float ease (
    float t
)
{
    t = clampf(t, 0, 1);
    return t * t * (3 - 2 * t);
}

static float blend_window (
    float t, float start, float up, float down, float end
)
{
    return ease((t - start) / (up - start)) *
           ease((end - t) / (end - down));
}

static float progress (
    const VaultPlan *plan, float t
)
{
    if (plan->entry_speed <= .12f)
    {
        float pause = plan->style == VAULT_SUPPORTED
                          ? (plan->raised ? .13f : .22f)
                          : .03f;
        return ease((t - pause) / (1 - pause));
    }
    float tangent =
        plan->entry_speed * plan->duration / plan->travel;
    return ease(t) + t * (1 - t) * (1 - 2 * t) * tangent;
}

static float at_distance (
    const VaultPlan *plan, float distance
)
{
    float low = 0, high = 1;
    for (int i = 0; i < 12; i++)
    {
        float middle = (low + high) * .5f;
        if (plan->travel * progress(plan, middle) <
            distance)
        {
            low = middle;
        }
        else
        {
            high = middle;
        }
    }
    return (low + high) * .5f;
}

static Vec3 clearance_envelope (
    const VaultPlan *plan, float t
)
{
    float u = progress(plan, t);
    Vec3 root = vmix(plan->start, plan->landing, u);
    if (plan->style == VAULT_SUPPORTED)
    {
        float top = plan->start.y + plan->lift;
        root.y =
            t < plan->ascent
                ? mixf(plan->start.y,
                       top,
                       ease(t / plan->ascent))
                : mixf(plan->landing.y,
                       top,
                       ease((1 - t) / (1 - plan->descent)));
    }
    else
    {
        root.y +=
            plan->lift * blend_window(t, 0, .30f, .60f, 1);
    }
    return root;
}

static VaultPose pose_at (
    const VaultPlan *plan, float t
)
{
    float amount = blend_window(t, 0, .34f, .66f, 1);
    VaultPose pose = {.style = plan->style,
                      .forward = plan->direction,
                      .lead = plan->lead,
                      .hand = plan->hand,
                      .hand_side = plan->hand_side,
                      .amount = amount};
    if (plan->style == VAULT_SUPPORTED)
    {
        /* Bank towards the support side as the legs sweep
         * past the palm. Roll back towards the landing. */
        if (plan->raised)
        {
            pose.fold = blend_window(
                t, .045f, .34f, plan->descent, .985f
            );
            pose.lateral = .52f;
        }
        else
        {
            float rise = ease(t / plan->ascent);
            float recovery =
                ease((1 - t) / (1 - plan->descent));
            pose.fold = sqrtf(rise * recovery);
            pose.lateral =
                1.34f - .89f * ease((t - .09f) / .37f);
        }
        pose.hand_weight =
            blend_window(t, .065f, .235f, .57f, .80f);
    }
    Vec3 right =
        V3(-plan->direction.z, 0, plan->direction.x);
    for (int leg = 0; leg < 2; leg++)
    {
        bool lead = leg == plan->lead;
        float start = lead ? 0 : .40f;
        float end = lead ? .64f : .98f;
        if (plan->style == VAULT_HURDLE)
        {
            start = lead ? 0 : .22f;
            end = lead ? .72f : .94f;
        }
        else if (plan->style == VAULT_SUPPORTED)
        {
            start = lead ? .08f : .26f;
            end = lead ? .81f : .985f;
        }
        float swing =
            clampf((t - start) / (end - start), 0, 1);
        float advance = ease((swing - .16f) / .68f);
        Vec3 ankle = vmix(plan->ankle_start[leg],
                          plan->ankle_end[leg],
                          advance);
        float clearance =
            fmaxf(plan->crown + .12f,
                  fmaxf(plan->ankle_start[leg].y,
                        plan->ankle_end[leg].y) +
                      .035f);
        float floor = swing < .5f ? plan->ankle_start[leg].y
                                  : plan->ankle_end[leg].y;
        ankle.y = floor +
                  (clearance - floor) *
                      blend_window(swing, 0, .24f, .76f, 1);
        if (plan->style != VAULT_STEP)
        {
            float side =
                (plan->hand_side == 0 ||
                 (plan->hand_side < 0 && plan->lead == 1))
                    ? 1
                    : -1;
            ankle =
                vadd(ankle,
                     vscale(right,
                            side * (lead ? .24f : .16f) *
                                sinf(BF_PI * swing)));
        }
        pose.ankle[leg] = ankle;
        pose.planted[leg] = swing < .025f || swing > .975f;
    }
    return pose;
}

VaultPose vault_pose (
    const Player *p
)
{
    if (!p->vaulting)
    {
        return (VaultPose){0};
    }
    const VaultPlan *plan = &p->traversal;
    VaultPose pose = pose_at(plan, plan->phase);
    if (plan->raised)
    {
        /* Draw the knees up as the pelvis rises. Maintain
         * the load-bearing crouch until the feet land. */
        float altitude = p->feet.y - plan->start.y;
        pose.compression =
            clampf((altitude - .055f) * .71f, 0, .63f);
        pose.fold = fmaxf(
            pose.fold,
            clampf((altitude - .28f) / .91f, 0, .78f)
        );
    }
    if (plan->style == VAULT_SUPPORTED &&
        plan->phase > .48f)
    {
        float altitude = p->feet.y - plan->landing.y;
        pose.fold =
            fmaxf(pose.fold,
                  clampf((altitude - .18f) / .43f, 0, 1));
    }
    return pose;
}

static Vec3 floor_ankle (
    const CollisionWorld *world, Vec3 point, float floor
)
{
    RayHit hit;
    Vec3 origin = V3(point.x, floor + .19f, point.z);
    point.y = collision_ground(world, origin, .84f, &hit)
                  ? hit.point.y + .052f
                  : floor + .052f;
    return point;
}

static bool find_hand (
    VaultPlan *plan, const CollisionWorld *world, float edge
)
{
    const float offsets[] = {.32f,
                             -.32f,
                             .23f,
                             -.23f,
                             .15f,
                             -.15f,
                             .075f,
                             -.075f,
                             0};
    Vec3 right =
        V3(-plan->direction.z, 0, plan->direction.x);
    for (int depth = 0; depth < 4; depth++)
    {
        Vec3 across =
            vadd(plan->start,
                 vscale(plan->direction,
                        edge + .35f - .07f * depth));
        for (size_t side = 0;
             side < sizeof(offsets) / sizeof(offsets[0]);
             side++)
        {
            Vec3 probe =
                vadd(across,
                     vscale(right,
                            offsets[side] *
                                (plan->raised ? .78f : 1)));
            probe.y = plan->crown + .30f;
            RayHit hit;
            if (collision_ground(world, probe, .45f, &hit))
            {
                plan->hand =
                    vadd(hit.point,
                         vscale(hit.normal, .023f));
                plan->hand_side = offsets[side] < 0 ? 0 : 1;
                return true;
            }
        }
    }
    return false;
}

static bool capsule_clear (
    const CollisionWorld *world,
    Vec3 bottom,
    Vec3 top,
    float radius
)
{
    for (int i = 0; i < 4; i++)
    {
        Vec3 centre = vmix(bottom, top, (float)i / 3);
        if (collision_span(
                world, centre, radius, -radius, radius
            ))
        {
            return false;
        }
    }
    return true;
}

static bool path_clear (
    const VaultPlan *plan,
    const CollisionWorld *world,
    MoveConfig config,
    Posture posture
)
{
    const RigSegment *segments = rig_segments();
    enum
    {
        PATH_SAMPLES = 96,
        MIN_BRACE_SAMPLES = 6
    };
    unsigned brace_samples = 0;
    for (int step = 1; step < PATH_SAMPLES; step++)
    {
        float t = (float)step / PATH_SAMPLES;
        VaultPose pose = pose_at(plan, t);
        Vec3 root = clearance_envelope(plan, t);
        const float height =
            posture == CROUCHED ? .495f : .840f;
        bool supported = pose.style == VAULT_SUPPORTED;
        float fold = pose.fold;
        Vec3 pelvis = vadd(
            root,
            V3(0,
               height -
                   (supported ? 0 : .037f * pose.amount) -
                   (pose.style == VAULT_HURDLE ? .044f : 0),
               0)
        );
        float pelvis_tilt =
            supported ? .31f * fold : .12f * pose.amount;
        float spine_tilt =
            supported ? 1.16f * fold : .18f * pose.amount;
        float chest_tilt =
            supported ? 1.68f * fold : .24f * pose.amount;
        if (posture == CROUCHED)
        {
            pelvis_tilt = fmaxf(pelvis_tilt, .18f);
            spine_tilt = fmaxf(spine_tilt, .65f);
            chest_tilt = fmaxf(chest_tilt, 1.03f);
        }
        float yaw =
            atan2f(plan->direction.x, -plan->direction.z);
        Quat facing = quat_axis(V3(0, 1, 0), -yaw);
        Quat hip =
            quat_mul(facing,
                     quat_axis(V3(1, 0, 0), -pelvis_tilt));
        Quat spine =
            quat_mul(facing,
                     quat_axis(V3(1, 0, 0), -spine_tilt));
        Quat chest =
            quat_mul(facing,
                     quat_axis(V3(1, 0, 0), -chest_tilt));
        if (supported && !plan->raised)
        {
            hip = quat_mul(facing,
                           rig_vault_fold(pose, .27f));
            spine =
                quat_mul(hip, rig_vault_fold(pose, .67f));
            chest =
                quat_mul(spine, rig_vault_fold(pose, .34f));
        }
        Vec3 lower = vadd(
            pelvis,
            quat_rotate(hip,
                        segments[LOWER_TORSO].attachment)
        );
        Vec3 upper = vadd(
            lower,
            quat_rotate(spine,
                        segments[UPPER_TORSO].attachment)
        );
        Vec3 neck =
            vadd(upper,
                 quat_rotate(chest,
                             segments[HEAD].attachment));
        if (!capsule_clear(world,
                           pelvis,
                           lower,
                           segments[PELVIS].radius +
                               .028f) ||
            !capsule_clear(world,
                           lower,
                           upper,
                           segments[LOWER_TORSO].radius) ||
            !capsule_clear(world,
                           upper,
                           vmix(upper, neck, .75f),
                           segments[UPPER_TORSO].radius) ||
            !capsule_clear(world,
                           vadd(neck, V3(0, .075f, 0)),
                           vadd(neck, V3(0, .166f, 0)),
                           .088f))
        {
            return false;
        }
        if (supported && pose.hand_weight > .75f)
        {
            Vec3 right = V3(-plan->direction.z,
                            0,
                            plan->direction.x);
            float side =
                plan->hand_side == 0 ? -.186f : .186f;
            Vec3 shoulder = vadd(vmix(upper, neck, .72f),
                                 vscale(right, side));
            if (vlength(vsub(shoulder, pose.hand)) <= .59f)
            {
                brace_samples++;
            }
        }
        for (int i = 0; i < 2; i++)
        {
            if (!pose.planted[i] &&
                pose.ankle[i].y > root.y + .13f &&
                collision_span(world,
                               pose.ankle[i],
                               config.radius * .19f,
                               -.040f,
                               .052f))
            {
                return false;
            }
        }
    }
    return plan->style != VAULT_SUPPORTED ||
           brace_samples >= MIN_BRACE_SAMPLES;
}

static VaultResult vault_step (Player *p,
                               const CollisionWorld *world,
                               MoveConfig config,
                               MoveInput input,
                               float dt,
                               bool trial);

static bool reachable (
    const Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    const VaultPlan *plan
)
{
    Player trial = *p;
    trial.vaulting = true;
    trial.traversal = *plan;
    trial.grounded = plan->launch_distance > .001f;
    MoveInput intent = {
        .yaw =
            atan2f(plan->direction.x, -plan->direction.z),
        .forward = plan->entry_speed > 1 ? 1 : 0};
    const float dt = 1.f / 120;
    /* Simulate the actual torque limits and collision
     * sweeps. The copy owns its motors and contacts; no
     * trial state escapes into play. */
    player_update_rig(&trial, world, config, intent, dt);
    for (int tick = 0; tick < 220; tick++)
    {
        VaultResult result = vault_step(
            &trial, world, config, intent, dt, true
        );
        if (result != VAULT_ACTIVE)
        {
            Vec3 shift = vsub(trial.feet, plan->start);
            bool on_top =
                trial.feet.y >= plan->crown - .12f;
            bool crossed =
                vdot(shift, plan->direction) >=
                plan->far_edge - config.radius * .25f;
            return result == VAULT_LANDED &&
                   (on_top || crossed) &&
                   !collision_body(
                       world,
                       trial.feet,
                       config.radius,
                       config.stance[p->posture].height
                   );
        }
        player_update_rig(
            &trial, world, config, intent, dt
        );
    }
    return false;
}

static bool candidate (
    Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    Vec3 target,
    float crown,
    float near,
    float far,
    bool raised,
    bool running
)
{
    if (p->infeasible || p->approach_time > 0)
    {
        return false;
    }
    float upper = raised ? config.vault_height + .015f
                         : config.step_up;
    if (!player_support(world,
                        target,
                        upper,
                        .66f,
                        config.radius,
                        &target.y) ||
        (raised && fabsf(target.y - crown) > .10f) ||
        collision_body(world,
                       target,
                       config.radius,
                       config.stance[p->posture].height))
    {
        return false;
    }

    Vec3 flat =
        V3(target.x - p->feet.x, 0, target.z - p->feet.z);
    float distance = vlength(flat);
    if (distance < .15f)
    {
        return false;
    }
    VaultPlan plan = {.start = p->feet,
                      .landing = target,
                      .travel = distance,
                      .direction =
                          vscale(flat, 1 / distance),
                      .crown = crown,
                      .hand_side = -1,
                      .raised = raised,
                      .near_edge = near,
                      .far_edge = far};
    if (raised)
    {
        RayHit rim;
        Vec3 above =
            vadd(target,
                 vadd(V3(0, .04f, 0),
                      vscale(plan.direction,
                             -.65f * config.radius)));
        if (!collision_ground(world, above, .14f, &rim))
        {
            return false;
        }
    }
    plan.entry_speed =
        fmaxf(0, vdot(p->velocity, plan.direction));
    float rise = crown - p->feet.y;
    bool hurdle = running && p->posture == UPRIGHT &&
                  plan.entry_speed > 2.65f;
    float limit = hurdle ? config.vault_hurdle_height
                         : config.vault_step_height;
    if (raised)
    {
        plan.style =
            rise > .48f ? VAULT_SUPPORTED : VAULT_STEP;
    }
    else
    {
        plan.style = rise > limit ? VAULT_SUPPORTED
                                  : (hurdle ? VAULT_HURDLE
                                            : VAULT_STEP);
    }
    plan.launched = plan.style != VAULT_SUPPORTED;
    plan.launch_distance =
        plan.style == VAULT_SUPPORTED
            ? fmaxf(0, near - (raised ? .85f : .55f))
            : 0;
    plan.lift =
        plan.style == VAULT_SUPPORTED
            ? fmaxf(rise >= .75f ? .34f : .14f,
                    rise - (p->posture == CROUCHED ? .30f
                                                   : .64f))
        : plan.style == VAULT_HURDLE ? .068f
                                     : .022f;
    if (plan.style == VAULT_STEP && p->posture == CROUCHED)
    {
        plan.lift = fmaxf(plan.lift, rise - .31f);
    }
    if (plan.style == VAULT_SUPPORTED &&
        !find_hand(&plan, world, near))
    {
        return false;
    }

    plan.duration = config.vault_duration +
                    .19f * fmaxf(0, rise - .60f) +
                    .26f * fmaxf(0, distance - 1.25f);
    if (plan.entry_speed > .12f)
    {
        plan.duration =
            fminf(plan.duration,
                  1.17f * distance / plan.entry_speed);
    }
    plan.ascent =
        clampf(at_distance(&plan,
                           fmaxf(.015f, near - .035f)),
               .19f,
               .34f);
    if (plan.style == VAULT_SUPPORTED && !raised &&
        plan.entry_speed <= .12f)
    {
        plan.ascent = clampf(plan.ascent, .31f, .38f);
    }
    plan.descent =
        raised ? .74f
               : clampf(at_distance(&plan, far + .025f),
                        .66f,
                        .83f);
    plan.lead = p->rig.phase < .50f ? 1 : 0;
    if (plan.style == VAULT_SUPPORTED)
    {
        plan.lead = 1 - plan.hand_side;
    }
    Vec3 right = V3(-plan.direction.z, 0, plan.direction.x);
    for (int i = 0; i < 2; i++)
    {
        RigPart part = i == 0 ? LEFT_FOOT : RIGHT_FOOT;
        Vec3 ankle = p->rig.body[part].joint;
        float along =
            vdot(vsub(ankle, plan.start), plan.direction);
        Vec3 base = vadd(
            plan.start,
            vadd(vscale(plan.direction,
                        clampf(along, -.32f, near + .03f)),
                 vscale(right, i == 0 ? -.115f : .115f))
        );
        plan.ankle_start[i] =
            floor_ankle(world, base, plan.start.y);
        float step = i == plan.lead
                         ? (hurdle ? -.22f : .025f)
                         : -.13f;
        base = vadd(target,
                    vadd(vscale(plan.direction, step),
                         vscale(right,
                                i == 0 ? -.115f : .115f)));
        plan.ankle_end[i] =
            floor_ankle(world, base, target.y);
    }
    if (!path_clear(&plan, world, config, p->posture))
    {
        return false;
    }
    /* Reach must be available at take-off. Slow approaches
     * used to become a low-speed flight from the detection
     * radius. */
    if (plan.style == VAULT_SUPPORTED &&
        plan.launch_distance >
            .14f + .075f * plan.entry_speed)
    {
        if (p->approach_time <= 0)
        {
            bf_log("vault",
                   "Approach needed gap=%.3f speed=%.3f "
                   "owner=locomotion",
                   near,
                   plan.entry_speed);
        }
        p->approach_point = p->feet;
        p->approach_direction = plan.direction;
        p->approach_time = .8f;
        return false;
    }
    if (plan.style == VAULT_SUPPORTED &&
        !reachable(p, world, config, &plan))
    {
        /* A failed trial for this approach also rules out
         * the many centimetre-spaced variants of the same
         * landing below. */
        p->infeasible = true;
        return false;
    }
    p->approach_time = 0;
    p->traversal = plan;
    p->vaulting = true;
    p->grounded = plan.style == VAULT_SUPPORTED &&
                  plan.launch_distance > .001f;
    bf_log("vault",
           "Accepted rise=%.3f metres distance=%.3f "
           "landing=%s entry=%.3f style=%s "
           "direction=(%.3f, %.3f) "
           "target=(%.3f, %.3f, %.3f) launch=%.3f "
           "lead=%s lift=%.3f hand=%s",
           rise,
           distance,
           raised ? "raised" : "far side",
           plan.entry_speed,
           vault_style_name(plan.style),
           plan.direction.x,
           plan.direction.z,
           plan.landing.x,
           plan.landing.y,
           plan.landing.z,
           plan.launch_distance,
           plan.lead == 0 ? "left" : "right",
           plan.lift,
           plan.hand_side < 0
               ? "none"
               : (plan.hand_side == 0 ? "left" : "right"));
    return true;
}

/* A broad tread is a destination in its own right. Sample
 * the near tread before tall props or the rear edge of the
 * platform. */
bool vault_step_onto (
    Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    Vec3 direction,
    bool automatic
)
{
    float reach = config.radius + (automatic ? .08f : .43f);
    RayHit face;
    if (!collision_ray(
            world,
            vadd(p->feet, V3(0, config.step_up + .05f, 0)),
            direction,
            reach,
            &face
        ) ||
        -vdot(face.normal, direction) < .50f)
    {
        return false;
    }
    Vec3 inward =
        vnormal(V3(-face.normal.x, 0, -face.normal.z));
    Vec3 base = V3(face.point.x, p->feet.y, face.point.z);
    Vec3 target =
        vadd(base, vscale(inward, config.radius + .16f));
    Vec3 right = V3(-inward.z, 0, inward.x);
    float top = 0;
    for (int i = 0; i < 4; i++)
    {
        Vec3 probe =
            i == 3 ? vadd(target, vscale(inward, .64f))
                   : vadd(target,
                          vscale(right,
                                 (i - 1) * config.radius));
        RayHit tread;
        probe.y = p->feet.y + .50f;
        if (!collision_ground(
                world, probe, .50f - config.step_up, &tread
            ) ||
            tread.object != face.object ||
            tread.normal.y < .88f ||
            (i && fabsf(tread.point.y - top) > .065f))
        {
            return false;
        }
        top = tread.point.y;
    }
    if (top - p->feet.y > (automatic ? .36f : .48f))
    {
        return false;
    }
    p->infeasible = false;
    Vec3 travel = vsub(target, p->feet);
    target.y = p->feet.y;
    return candidate(p,
                     world,
                     config,
                     target,
                     top,
                     fmaxf(0,
                           face.distance - config.radius),
                     vlength(travel) + .64f,
                     true,
                     false);
}

static bool vault_face (
    const Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    Vec3 front,
    Vec3 *normal
)
{
    Vec3 right = V3(-front.z, 0, front.x);
    bool face = false;
    float closest = config.vault_reach + config.radius;
    for (int side = -1; side <= 1; side++)
    {
        for (float y = .24f; y < config.vault_height;
             y += .15f)
        {
            Vec3 origin = vadd(
                p->feet,
                vadd(V3(0, y, 0),
                     vscale(right, side * config.radius))
            );
            RayHit hit;
            if (collision_ray(
                    world, origin, front, closest, &hit
                ) &&
                fabsf(hit.normal.y) < .64f)
            {
                face = true;
                closest = hit.distance;
                *normal = vnormal(
                    V3(hit.normal.x, 0, hit.normal.z)
                );
            }
        }
    }
    return face;
}

static bool vault_try_direction (
    Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    Vec3 front,
    bool running,
    bool *found_obstacle,
    bool *too_high
)
{
    *found_obstacle = false;
    *too_high = false;
    Vec3 normal;
    if (!vault_face(p, world, config, front, &normal))
    {
        return false;
    }
    const float spacing = .075f;
    float bottom = config.step_up + .07f;
    float limit = config.vault_height + .005f;
    float ceiling = limit + config.stance[CROUCHED].height;
    float distance = 0, crown = bottom, near = 0;
    bool obstacle = false;
    for (;
         distance <= config.vault_reach + config.vault_span;
         distance += spacing)
    {
        Vec3 column =
            vadd(p->feet, vscale(front, distance));
        bool blocked = collision_span(
            world, column, config.radius, bottom, ceiling
        );
        if (!obstacle)
        {
            if (distance > config.vault_reach)
            {
                break;
            }
            if (!blocked)
            {
                continue;
            }
            obstacle = true;
            near = distance;
        }
        if (!blocked)
        {
            if (distance - near > 1.50f)
            {
                for (float d = config.radius; d < distance;
                     d += spacing)
                {
                    Vec3 target =
                        vadd(p->feet, vscale(front, d));
                    if (candidate(p,
                                  world,
                                  config,
                                  target,
                                  p->feet.y + crown,
                                  near,
                                  distance,
                                  true,
                                  running))
                    {
                        return true;
                    }
                }
                /* A broad platform has no single-stride
                 * far-side crossing. A blocked tread ends
                 * this direction. */
                *found_obstacle = true;
                return false;
            }
            float runout = clampf(
                vlength(p->velocity) * .115f, 0, .54f
            );
            for (int i = 1; i <= 5; i++)
            {
                Vec3 target =
                    vadd(column,
                         vscale(front,
                                runout + i * spacing));
                if (candidate(p,
                              world,
                              config,
                              target,
                              p->feet.y + crown,
                              near,
                              distance,
                              false,
                              running))
                {
                    return true;
                }
            }
            break;
        }
        if (collision_span(
                world, column, config.radius, limit, ceiling
            ))
        {
            *too_high = true;
            return false;
        }
        float high = limit;
        for (int i = 0; i < 8; i++)
        {
            float mid = (crown + high) * .5f;
            if (collision_span(
                    world, column, config.radius, mid, limit
                ))
            {
                crown = mid;
            }
            else
            {
                high = mid;
            }
        }
    }
    if (obstacle)
    {
        for (float d = config.radius; d < distance;
             d += spacing)
        {
            Vec3 target = vadd(p->feet, vscale(front, d));
            if (candidate(p,
                          world,
                          config,
                          target,
                          p->feet.y + crown,
                          near,
                          distance,
                          true,
                          running))
            {
                return true;
            }
        }
    }
    *found_obstacle = obstacle;
    return false;
}

bool vault_begin (
    Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    Vec3 front,
    bool running
)
{
    p->infeasible = false;
    p->approach_time = 0;
    if (vault_step_onto(p, world, config, front, false))
    {
        return true;
    }
    const float increment = BF_PI / 8;
    Vec3 forward = vnormal(V3(front.x, 0, front.z));
    bool obstacle_seen = false, too_high = false;
    Vec3 normal;
    if (!p->blocked &&
        vault_face(p, world, config, forward, &normal))
    {
        float alignment = -vdot(forward, normal);
        if (alignment > .54f && alignment < .95f &&
            vault_try_direction(p,
                                world,
                                config,
                                vscale(normal, -1),
                                running,
                                &obstacle_seen,
                                &too_high))
        {
            bf_log("vault",
                   "Aligned traversal to obstacle face");
            return true;
        }
    }
    for (int ring = 0; ring <= 2; ring++)
    {
        int attempts = ring == 0 ? 1 : 2;
        for (int side = 0; side < attempts; side++)
        {
            float offset = ring == 0
                               ? 0
                               : increment * ring *
                                     (side == 0 ? 1 : -1);
            float yaw =
                atan2f(forward.x, -forward.z) + offset;
            Vec3 direction = V3(sinf(yaw), 0, -cosf(yaw));
            bool obstacle = false, high = false;
            if (vault_try_direction(p,
                                    world,
                                    config,
                                    direction,
                                    running,
                                    &obstacle,
                                    &high))
            {
                if (fabsf(offset) > .001f)
                {
                    bf_log("vault",
                           "Selected alternate approach "
                           "angle=%.1f degrees",
                           offset * 180 / BF_PI);
                }
                return true;
            }
            obstacle_seen |= obstacle;
            too_high |= high;
        }
    }
    if (p->infeasible)
    {
        p->approach_time = 0;
        bf_log("vault",
               "Rejected: rig cannot establish clear "
               "support along this approach");
        return false;
    }
    if (p->approach_time > 0)
    {
        return false;
    }
    if (too_high)
    {
        bf_log("vault",
               "Obstacle exceeds %.2f metre limit",
               config.vault_height);
    }
    else
    {
        bf_log("vault",
               "%s",
               obstacle_seen
                   ? "No clear traversal and landing"
                   : "No obstacle within reach");
    }
    return false;
}

/* Resolve the torso against static mesh contacts at its
 * current articulated pose. The low body proxy may be below
 * the crown. */
static bool vault_wall_contact (
    const Player *p,
    const CollisionWorld *world,
    Vec3 delta,
    Vec3 *normal
)
{
    const RigSegment *segments = rig_segments();
    for (int part = PELVIS; part <= HEAD; part++)
    {
        const RigBody *body = &p->rig.body[part];
        const RigSegment *shape = &segments[part];
        Vec3 axis =
            quat_rotate(body->orientation, shape->axis);
        for (int end = -1; end <= 1; end++)
        {
            Vec3 centre = vadd(
                vadd(body->position, delta),
                vscale(axis, end * shape->half_length * .8f)
            );
            float r = shape->radius * .88f;
            Vec3 base = vadd(centre, V3(0, -r - .045f, 0));
            if (collision_contact(world,
                                  base,
                                  r,
                                  2 * r + .051f,
                                  delta,
                                  normal))
            {
                return true;
            }
        }
    }
    return false;
}

static float vault_sweep (
    const Player *p, const CollisionWorld *world, Vec3 delta
)
{
    if (vdot(delta, delta) < 1e-10f)
    {
        return 1;
    }
    const RigSegment *segments = rig_segments();
    float fraction = 1;
    for (int part = PELVIS; part <= HEAD; part++)
    {
        const RigBody *body = &p->rig.body[part];
        const RigSegment *shape = &segments[part];
        Vec3 axis =
            quat_rotate(body->orientation, shape->axis);
        Vec3 extent =
            vscale(axis, shape->half_length * .8f);
        float r = shape->radius * .88f;
        for (int end = -1; end <= 1; end++)
        {
            Vec3 point =
                vadd(body->position, vscale(extent, end));
            float stop = fraction;
            Vec3 halfway =
                vadd(point, vscale(delta, stop * .5f));
            if (collision_span(world, halfway, r, -r, r))
            {
                stop *= .5f;
            }
            else if (!collision_span(
                         world,
                         vadd(point, vscale(delta, stop)),
                         r,
                         -r,
                         r
                     ))
            {
                continue;
            }
            /* The motors can leave a body sample touching
             * geometry. Let that contact resolve without
             * blocking movement away from the surface. */
            if (collision_span(world, point, r, -r, r))
            {
                continue;
            }
            float clear = 0;
            for (int i = 0; i < 6; i++)
            {
                float mid = (clear + stop) * .5f;
                if (collision_span(world,
                                   vadd(point,
                                        vscale(delta, mid)),
                                   r,
                                   -r,
                                   r))
                {
                    stop = mid;
                }
                else
                {
                    clear = mid;
                }
            }
            fraction = clear;
        }
    }
    return fraction;
}

static VaultResult vault_step (
    Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    MoveInput input,
    float dt,
    bool trial
)
{
    VaultPlan *plan = &p->traversal;
    plan->elapsed += dt;
    Vec3 direction = plan->direction;
    float along =
        vdot(vsub(p->feet, plan->start), direction);
    float remaining = plan->travel - along;
    float speed = vdot(p->velocity, direction);
    bool supported = plan->style == VAULT_SUPPORTED;
    bool hurdle = plan->style == VAULT_HURDLE;
    bool launching = false;
    if (supported && !plan->launched &&
        along >= plan->launch_distance)
    {
        plan->launched = true;
        plan->launch_time = plan->launch_distance > .001f
                                ? plan->elapsed - dt
                                : 0;
        p->grounded = false;
        launching = true;
    }
    bool crossing =
        along < plan->far_edge - .035f && !plan->raised;
    bool palm = supported && p->rig.hand_contact;

    float target =
        fmaxf(plan->entry_speed, supported ? 2.42f : 2.12f);
    float clearance = plan->start.y + plan->lift;
    if (plan->raised)
    {
        clearance =
            fmaxf(clearance, plan->landing.y - .34f);
    }
    if (supported && plan->launched &&
        along < plan->near_edge + .12f &&
        p->feet.y < clearance - .155f)
    {
        target = fminf(target, palm ? 1.8f : .13f);
    }
    bool step_up =
        plan->raised && plan->style == VAULT_STEP;
    if (step_up && p->feet.y < plan->landing.y - .012f)
    {
        target = 0;
    }
    bool continue_forward =
        input.forward > .1f && plan->entry_speed > .12f;
    if (!continue_forward && remaining < .30f)
    {
        target = fminf(target,
                       sqrtf(fmaxf(0, 2 * 14 * remaining)));
    }
    float drive = clampf((target - speed) * 15, -15, 16);
    if (hurdle)
    {
        bool feet = p->rig.foot[0].touching ||
                    p->rig.foot[1].touching;
        drive = clampf(drive, -9, 4) * (feet ? 1 : .18f) -
                .32f * speed;
    }
    if (palm)
    {
        drive += fminf(3, p->rig.hand_load / p->rig.mass);
    }
    Vec3 lateral = vsub(V3(p->velocity.x, 0, p->velocity.z),
                        vscale(direction, speed));
    Vec3 acceleration =
        vadd(vscale(direction, drive), vscale(lateral, -5));
    if ((plan->elapsed <= dt || launching) &&
        (hurdle || (supported && plan->launched)))
    {
        /* The plant supplies an impulse. Gravity and
         * measured palm load determine the vertical motion
         * after take-off. */
        float rise = plan->lift + .078f;
        if (hurdle)
        {
            rise = .073f;
        }
        if (plan->raised)
        {
            rise = fmaxf(
                rise, plan->landing.y - plan->start.y + .15f
            );
        }
        p->velocity.y += sqrtf(2 * config.gravity * rise);
    }
    float up = -config.gravity;
    if (supported && plan->launched && palm &&
        (crossing || along < plan->travel - .18f))
    {
        up +=
            fminf(4,
                  p->rig.hand_load * p->rig.hand_normal.y /
                      p->rig.mass * .80f);
    }
    else if (!hurdle && !supported)
    {
        float surface =
            mixf(plan->start.y,
                 plan->landing.y,
                 clampf(along / plan->travel, 0, 1));
        if (step_up)
        {
            surface = plan->landing.y + .034f;
        }
        bool planted = p->rig.foot[0].touching ||
                       p->rig.foot[1].touching;
        up += config.gravity +
              clampf((surface +
                      (remaining > .15f ? .018f : -.014f) -
                      p->feet.y) *
                             138 -
                         p->velocity.y * 20,
                     planted ? -12 : -9,
                     planted ? 14 : 9);
    }
    acceleration.y = up;
    p->rig.root_force = vscale(acceleration, p->rig.mass);
    p->velocity =
        vadd(p->velocity, vscale(acceleration, dt));
    Vec3 delta = vscale(p->velocity, dt);
    Vec3 normal;
    bool blocked =
        vault_wall_contact(p, world, delta, &normal);
    if (blocked)
    {
        float impulse = fminf(0, vdot(p->velocity, normal));
        p->velocity =
            vsub(p->velocity, vscale(normal, impulse));
        delta = vscale(p->velocity, dt);
    }
    if (delta.y > 0)
    {
        RayHit ceiling;
        Vec3 head = vadd(p->rig.body[HEAD].position,
                         V3(delta.x, .092f, delta.z));
        if (collision_ray(
                world, head, V3(0, 1, 0), delta.y, &ceiling
            ))
        {
            delta.y = fmaxf(0, ceiling.distance - .002f);
            p->velocity.y = 0;
            blocked = true;
        }
    }
    float fraction = vault_sweep(p, world, delta);
    if (fraction < 1)
    {
        Vec3 slide = V3(delta.x, 0, delta.z);
        slide = vscale(slide, vault_sweep(p, world, slide));
        Vec3 advance = vscale(delta, fraction);
        if (delta.y < 0 &&
            vdot(slide, direction) >
                vdot(advance, direction) + .0001f)
        {
            /* A torso supported on the rim can slide across
             * it even when the combined downward and
             * forward sweep stops. */
            advance = slide;
        }
        delta = advance;
        p->velocity = vscale(delta, 1 / dt);
        blocked = vdot(advance, direction) < .002f;
    }
    p->blocked = blocked;
    plan->stalled =
        fmaxf(0,
              plan->stalled + (blocked ? dt : -.5f * dt));
    Vec3 next = vadd(p->feet, delta);
    /* Contact resolves only the normal component. A landing
     * never replaces the horizontal velocity with the entry
     * velocity. */
    bool near_landing = along >= plan->travel - .20f;
    bool clear_support = false;
    bool floor_found = false;
    if (p->velocity.y <= 0)
    {
        /* Sweep the foot reference down to this tick's
         * position. The planned landing height may be
         * lower than the ground under a short approach. */
        float floor;
        float upper = p->feet.y - next.y + .038f;
        float gap = near_landing ? .030f : .012f;
        /* The same disc used to plan a raised landing must
         * receive it. Far-side vaults keep tucked feet
         * clear of the crown. */
        RayHit hit;
        if ((plan->raised || near_landing) &&
            player_support(world,
                           next,
                           upper,
                           gap,
                           config.radius,
                           &floor))
        {
            next.y = floor;
            floor_found = true;
        }
        else if (collision_ground(world,
                                  vadd(next,
                                       V3(0, upper, 0)),
                                  upper + gap,
                                  &hit))
        {
            next.y = hit.point.y;
            floor_found = true;
        }
        clear_support = floor_found &&
                        !collision_body(
                            world,
                            next,
                            config.radius,
                            config.stance[p->posture].height
                        );
    }
    float impact = floor_found ? -p->velocity.y : 0;
    if (floor_found)
    {
        p->velocity.y = 0;
    }
    p->feet = next;
    float progress_now =
        vdot(vsub(next, plan->start), direction);
    float time = plan->launched
                     ? (plan->elapsed - plan->launch_time) /
                           plan->duration
                     : 0;
    float distance_phase =
        plan->launched
            ? clampf((progress_now -
                      plan->launch_distance) /
                         fmaxf(.01f,
                               plan->travel -
                                   plan->launch_distance),
                     0,
                     1)
            : 0;
    float physical_phase =
        supported ? .54f * time + .46f * distance_phase
                  : .72f * time + .28f * distance_phase;
    if (supported && progress_now < plan->near_edge &&
        next.y < clearance - .16f)
    {
        physical_phase = fminf(physical_phase, .34f);
    }
    plan->phase =
        fmaxf(plan->phase, clampf(physical_phase, 0, 1));
    bool on_top = (!step_up || remaining < .075f) &&
                  clear_support &&
                  next.y >= plan->crown - .12f &&
                  progress_now > plan->near_edge &&
                  plan->phase > .56f;
    bool at_exit =
        clear_support &&
        progress_now >= plan->travel - .050f &&
        (!plan->raised ||
         next.y >= plan->landing.y - .12f ||
         progress_now > plan->travel + config.radius);
    if (on_top || (at_exit && plan->phase > .68f))
    {
        p->vaulting = false;
        p->grounded = true;
        p->impact = impact;
        p->landing_time = .13f;
        if (!trial)
        {
            bf_log(
                "vault",
                "Landing transport speed=%.3f impact=%.3f "
                "duration=%.3f",
                hypotf(p->velocity.x, p->velocity.z),
                impact,
                plan->elapsed
            );
            bf_log("vault",
                   "Landing=%s progress=%.3f "
                   "remaining=%.3f owner=locomotion",
                   on_top ? "obstacle-top" : "far-side",
                   progress_now / plan->travel,
                   plan->travel - progress_now);
        }
        p->traversal = (VaultPlan){0};
        return VAULT_LANDED;
    }
    if (plan->stalled > .25f ||
        (!plan->launched && plan->elapsed > 1.0f) ||
        (plan->launched &&
         plan->elapsed - plan->launch_time >
             plan->duration + .52f) ||
        next.y < plan->start.y - .95f)
    {
        const RigBody *hip = &p->rig.body[PELVIS];
        float upright =
            quat_rotate(hip->orientation, V3(0, 1, 0)).y;
        bool balanced =
            upright > .65f &&
            vlength(hip->angular_velocity) < 4 &&
            fabsf(p->velocity.y) < .4f;
        if (!trial)
        {
            bf_log("vault",
                   "Traversal lost support progress=%.3f "
                   "remaining=%.3f pelvis_y=%.3f "
                   "chest_y=%.3f feet=%d palm=%d "
                   "upright=%.2f speed_y=%.2f angular=%.2f",
                   progress_now / plan->travel,
                   plan->travel - progress_now,
                   hip->position.y,
                   p->rig.body[UPPER_TORSO].position.y,
                   clear_support,
                   palm,
                   upright,
                   p->velocity.y,
                   vlength(hip->angular_velocity));
        }
        p->vaulting = false;
        p->grounded = clear_support;
        p->traversal = (VaultPlan){0};
        p->rig.root_force = V3(0, 0, 0);
        p->impact = impact;
        if (clear_support && balanced)
        {
            p->landing_time = .13f;
            if (!trial)
            {
                bf_log(
                    "vault",
                    "Cancelled traversal: local supported "
                    "landing owner=locomotion"
                );
            }
            return VAULT_LANDED;
        }
        if (!trial)
        {
            bf_log("vault",
                   "Cancelled traversal: local "
                   "stabilisation owner=recovery");
        }
        return VAULT_TRIPPED;
    }
    return VAULT_ACTIVE;
}

VaultResult vault_advance (
    Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    MoveInput input,
    float dt
)
{
    return vault_step(p, world, config, input, dt, false);
}

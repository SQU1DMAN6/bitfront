#include "../../include/movement.h"
#include "../../include/log.h"
#include "movement_internal.h"

#include <math.h>

MoveConfig movement_defaults (
    void
)
{
    return (MoveConfig){.stance = {{1.78f, 2.05f},
                                   {1.16f, 1.34f},
                                   {.53f, .68f}},
                        .run_speed = 4.0f,
                        .acceleration = 13,
                        .braking = 17,
                        .air_control = 3,
                        .turn_acceleration = 8.5f,
                        .gravity = 11,
                        .jump_speed = 3.2f,
                        .radius = .25f,
                        .step_up = .17f,
                        .ground_snap = .13f,
                        .wall_stop_angle = 15 * BF_PI / 180,
                        .max_lean = 1.0f,
                        .recovery_timeout = 1.2f,
                        .vault_reach = 1.05f,
                        .vault_height = 1.50f,
                        .vault_span = 2.60f,
                        .vault_duration = .70f,
                        .vault_step_height = .69f,
                        .vault_hurdle_height = .69f};
}

const char *movement_state_name (
    MoveState state
)
{
    static const char *const names[] = {"standing",
                                        "walking",
                                        "running",
                                        "crouching",
                                        "prone",
                                        "vaulting",
                                        "falling",
                                        "jumping",
                                        "airborne",
                                        "landing",
                                        "tumbled",
                                        "recovering",
                                        "braced"};
    return names[state];
}

bool player_support (
    const CollisionWorld *world,
    Vec3 near,
    float upper,
    float lower,
    float radius,
    float *height
)
{
    /* The contact disc prevents the body catching on a
     * slope under its rim. */
    static const Vec3 offsets[] = {{0, 0, 0},
                                   {1, 0, 0},
                                   {-1, 0, 0},
                                   {0, 0, 1},
                                   {0, 0, -1},
                                   {.7071f, 0, .7071f},
                                   {-.7071f, 0, .7071f},
                                   {.7071f, 0, -.7071f},
                                   {-.7071f, 0, -.7071f}};
    bool found = false;
    for (size_t i = 0;
         i < sizeof(offsets) / sizeof(offsets[0]);
         i++)
    {
        Vec3 origin =
            vadd(vadd(near,
                      vscale(offsets[i], radius * .92f)),
                 V3(0, upper, 0));
        RayHit hit;
        if (collision_ground(
                world, origin, upper + lower, &hit
            ) &&
            (!found || hit.point.y > *height))
        {
            *height = hit.point.y;
            found = true;
        }
    }
    return found;
}

bool player_init (
    Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    Vec3 spawn
)
{
    if (!player_support(world,
                        spawn,
                        .45f,
                        .45f,
                        config.radius,
                        &spawn.y) ||
        collision_body(world,
                       spawn,
                       config.radius,
                       config.stance[UPRIGHT].height))
    {
        return false;
    }
    *p = (Player){.feet = spawn,
                  .spawn = spawn,
                  .grounded = true,
                  .support.kind = SUPPORT_FEET};
    rig_init(&p->rig,
             world,
             (RigIntent){.support = spawn,
                         .grounded = true});
    return true;
}

static void change_state (
    Player *p, MoveState state
)
{
    if (p->state != state)
    {
        bf_log("movement",
               "%s -> %s feet=(%.3f, %.3f, %.3f)",
               movement_state_name(p->state),
               movement_state_name(state),
               p->feet.x,
               p->feet.y,
               p->feet.z);
        p->state = state;
    }
}

static bool posture_room (
    const Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    MoveInput input
)
{
    if (collision_body(world,
                       p->feet,
                       config.radius,
                       config.stance[LYING].height))
    {
        return false;
    }
    // Check the motor-driven transition as well as the
    // final footprint when admitting a prone request.
    Player trial = *p;
    trial.posture = LYING;
    trial.velocity = V3(0, 0, 0);
    trial.impact = 0;
    for (int tick = 0; tick < 72; tick++)
    {
        Player previous = trial;
        player_update_rig(
            &trial, world, config, input, 1.f / 120
        );
        if (rig_low_sweep(&previous.rig, &trial.rig, world))
        {
            return false;
        }
    }
    return true;
}

static void posture (
    Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    MoveInput input
)
{
    Posture requested = p->posture;
    if (input.prone)
    {
        requested = p->posture == LYING ? UPRIGHT : LYING;
    }
    else if (input.crouch)
    {
        requested =
            p->posture == CROUCHED ? UPRIGHT : CROUCHED;
    }
    if (requested == p->posture)
    {
        return;
    }
    if ((!p->grounded && p->support.kind < SUPPORT_BODY) ||
        (p->grounded && input.jump &&
         p->posture == UPRIGHT))
    {
        bf_log("movement",
               "Stance input ignored without contact");
        return;
    }
    if (requested == LYING &&
        !posture_room(p, world, config, input))
    {
        bf_log(
            "collision",
            "Prone transition blocked by limb clearance"
        );
        return;
    }
    if (collision_body(world,
                       p->feet,
                       config.radius,
                       config.stance[requested].height))
    {
        bf_log("collision",
               "Posture blocked by body clearance");
        return;
    }
    if (p->posture == LYING)
    {
        p->prone_clearance_time = .60f;
    }
    p->posture = requested;
    bf_log("camera",
           "Posture clearance target=%.2f metres",
           config.stance[requested].height);
}

static bool uses_low_hitbox (
    const Player *p
)
{
    return p->posture == LYING ||
           p->prone_clearance_time > 0;
}

static bool body_blocked (
    const Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    Vec3 feet
)
{
    return collision_body(
               world,
               feet,
               config.radius,
               config.stance[p->posture].height
           ) ||
           (uses_low_hitbox(p) &&
            rig_low_core_blocked(
                &p->rig, world, feet, NULL
            ));
}

static Vec3 horizontal_candidate (
    const Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    Vec3 delta
)
{
    Vec3 next = vadd(p->feet, delta);
    if (!p->grounded &&
        p->support.kind == SUPPORT_CONSTRAINED)
    {
        /* Follow the supporting bank along the slot, rising
         * only by the local plane gradient over this tick's
         * displacement. */
        float lift = 0;
        for (size_t i = 0; i < p->support.count; i++)
        {
            Vec3 n = p->support.contacts[i].normal;
            if (n.y > .26f)
            {
                lift = fmaxf(lift, -vdot(n, delta) / n.y);
            }
        }
        next.y += fminf(lift, 1.65f * vlength(delta));
    }
    float floor;
    float rise = p->grounded ? config.step_up : .055f;
    if ((p->grounded || (p->support.kind >= SUPPORT_BODY &&
                         !p->jump_active)) &&
        player_support(world,
                       next,
                       rise,
                       config.ground_snap,
                       config.radius,
                       &floor))
    {
        Vec3 supported = V3(next.x, floor, next.z);
        if (!body_blocked(p, world, config, supported))
        {
            next = supported;
        }
    }
    return next;
}

static Vec3 wall_slide (
    Vec3 vector,
    const Vec3 *normals,
    size_t count,
    float stop_sine
)
{
    Vec3 tangent = vector;
    bool clipped = false;
    for (size_t pass = 0; pass < count * 2; pass++)
    {
        bool changed = false;
        for (size_t i = 0; i < count; i++)
        {
            float inward = vdot(tangent, normals[i]);
            if (inward < -1e-6f)
            {
                tangent = vsub(tangent,
                               vscale(normals[i], inward));
                changed = true;
                clipped = true;
            }
        }
        if (!changed)
        {
            break;
        }
    }
    if (clipped &&
        vlength(tangent) <= stop_sine * vlength(vector))
    {
        return V3(0, 0, 0);
    }
    return tangent;
}

static bool recover_overlap (
    Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    float dt
)
{
    float height = config.stance[p->posture].height;
    if (!collision_body(
            world, p->feet, config.radius, height
        ))
    {
        p->overlap_reported = false;
        return false;
    }
    const float increment = .01f;
    const float maximum = config.radius * 2;
    SurfaceContact contacts[16];
    size_t count = collision_manifold(
        world, p->feet, config.radius, height, contacts, 16
    );
    Vec3 best = p->feet;
    float best_distance = INFINITY;
    for (int direction = 0; direction < 16; direction++)
    {
        float angle = 2 * BF_PI * direction / 16;
        Vec3 axis = V3(cosf(angle), 0, sinf(angle));
        bool outward = true;
        for (size_t i = 0; i < count; i++)
        {
            Vec3 n = contacts[i].normal;
            if (n.y >= -.1f && vdot(axis, n) < -.06f)
            {
                outward = false;
                break;
            }
        }
        if (!outward)
        {
            continue;
        }
        for (float distance = increment;
             distance <= fminf(maximum, best_distance);
             distance += increment)
        {
            Vec3 candidate =
                vadd(p->feet, vscale(axis, distance));
            if (!collision_body(
                    world, candidate, config.radius, height
                ))
            {
                if (distance < best_distance)
                {
                    best = candidate;
                    best_distance = distance;
                }
                break;
            }
        }
    }
    if (!isfinite(best_distance))
    {
        if (!p->overlap_reported)
        {
            bf_log("recovery",
                   "Persistent player overlap has no safe "
                   "local escape");
            p->overlap_reported = true;
        }
        return false;
    }
    Vec3 escape = vnormal(vsub(best, p->feet));
    float step = fminf(best_distance, 1.6f * dt);
    Vec3 next = vadd(p->feet, vscale(escape, step));
    SurfaceContact trial[16];
    size_t after = collision_manifold(
        world, next, config.radius, height, trial, 16
    );
    for (size_t j = 0; j < after; j++)
    {
        bool known = false;
        for (size_t i = 0; i < count; i++)
        {
            known |= contacts[i].object == trial[j].object;
        }
        if (!known)
        {
            return false;
        }
    }
    p->feet = next;
    Vec3 horizontal_velocity =
        V3(p->velocity.x, 0, p->velocity.z);
    float inward = vdot(horizontal_velocity, escape);
    if (inward < 0)
    {
        horizontal_velocity = vsub(horizontal_velocity,
                                   vscale(escape, inward));
        p->velocity.x = horizontal_velocity.x;
        p->velocity.z = horizontal_velocity.z;
    }
    if (!p->overlap_reported)
    {
        bf_log("recovery",
               "Separating local contacts distance=%.3f "
               "rate=1.60 m/s",
               best_distance);
    }
    p->overlap_reported = true;
    return true;
}

static void horizontal (
    Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    Vec3 delta,
    float dt
)
{
    recover_overlap(p, world, config, dt);
    bool blocked = false;
    size_t blocked_contacts = 0;
    Vec3 blocked_normal = V3(0, 0, 0);
    float height = config.stance[p->posture].height;
    float stop_sine = sinf(config.wall_stop_angle);
    Vec3 velocity = V3(p->velocity.x, 0, p->velocity.z);
    for (int plane = 0;
         plane < 4 && vdot(delta, delta) > 1e-10f;
         plane++)
    {
        Vec3 next =
            horizontal_candidate(p, world, config, delta);
        if (!body_blocked(p, world, config, next))
        {
            p->feet = next;
            break;
        }
        blocked = true;
        float lo = 0, hi = 1;
        Vec3 clear = p->feet;
        Vec3 contact = next;
        for (int i = 0; i < 7; i++)
        {
            float mid = (lo + hi) * .5f;
            Vec3 trial = horizontal_candidate(
                p, world, config, vscale(delta, mid)
            );
            if (body_blocked(p, world, config, trial))
            {
                hi = mid;
                contact = trial;
            }
            else
            {
                lo = mid;
                clear = trial;
            }
        }
        p->feet = clear;
        Vec3 normals[8];
        size_t count =
            collision_contacts(world,
                               contact,
                               config.radius,
                               height,
                               delta,
                               normals,
                               sizeof(normals) /
                                   sizeof(normals[0]));
        Vec3 limb;
        if (uses_low_hitbox(p) &&
            rig_low_core_blocked(
                &p->rig, world, contact, &limb
            ))
        {
            Vec3 lateral = vnormal(V3(limb.x, 0, limb.z));
            if (vdot(lateral, delta) < -1e-6f && count < 8)
            {
                normals[count++] = lateral;
            }
        }
        blocked_contacts = count;
        if (count > 0)
        {
            blocked_normal = normals[0];
        }
        if (count == 0)
        {
            velocity = V3(0, 0, 0);
            break;
        }
        Vec3 separated = clear;
        float skin = uses_low_hitbox(p) ? .0002f : .0015f;
        for (size_t i = 0; i < count; i++)
        {
            separated =
                vadd(separated,
                     vscale(normals[i], skin / count));
        }
        if (!body_blocked(p, world, config, separated))
        {
            p->feet = separated;
        }
        delta = wall_slide(
            vscale(delta, 1 - lo), normals, count, stop_sine
        );
        velocity =
            wall_slide(velocity, normals, count, stop_sine);
    }
    if (blocked && !p->blocked)
    {
        bf_log("collision",
               "Body contact feet=(%.3f, %.3f, %.3f) "
               "tangent_speed=%.3f contacts=%zu "
               "normal=(%.3f, %.3f, %.3f)",
               p->feet.x,
               p->feet.y,
               p->feet.z,
               vlength(velocity),
               blocked_contacts,
               blocked_normal.x,
               blocked_normal.y,
               blocked_normal.z);
    }
    p->velocity.x = velocity.x;
    p->velocity.z = velocity.z;
    p->wall_normal = blocked_normal;
    p->blocked = blocked;
}

static void vertical (
    Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    float dt
)
{
    bool resisted = false;
    float down =
        p->grounded ? config.ground_snap
                    : fmaxf(0, -p->velocity.y * dt) + .015f;
    float floor;
    float height = config.stance[p->posture].height;
    if (p->velocity.y <= .05f &&
        player_support(world,
                       p->feet,
                       .038f,
                       down,
                       config.radius,
                       &floor) &&
        !body_blocked(p,
                      world,
                      config,
                      V3(p->feet.x, floor, p->feet.z)))
    {
        if (!p->grounded && p->velocity.y < -1.1f)
        {
            p->impact = -p->velocity.y;
            p->landing_time = .13f;
            if (p->jump_active)
            {
                bf_log("jump",
                       "Landing vertical_speed=%.3f",
                       p->velocity.y);
            }
            p->jump_active = false;
            p->jump_time = 0;
        }
        p->jump_active = false;
        p->jump_time = 0;
        p->feet.y = floor;
        p->velocity.y = 0;
        p->grounded = true;
    }
    else
    {
        p->grounded = false;
        p->velocity.y -= config.gravity * dt;
        Vec3 next =
            vadd(p->feet, V3(0, p->velocity.y * dt, 0));
        if (body_blocked(p, world, config, next))
        {
            /* A steep face can obstruct the fall without
             * qualifying as walkable support. */
            Vec3 clear = p->feet;
            for (int i = 0; i < 8; i++)
            {
                Vec3 middle = vmix(clear, next, .5f);
                if (body_blocked(p, world, config, middle))
                {
                    next = middle;
                }
                else
                {
                    clear = middle;
                }
            }
            bool slid = false;
            if (p->velocity.y < 0 &&
                !opposed_support(&p->support))
            {
                SurfaceContact contacts[8];
                size_t count =
                    collision_manifold(world,
                                       next,
                                       config.radius,
                                       height,
                                       contacts,
                                       8);
                Vec3 limb;
                if (count < 8 && uses_low_hitbox(p) &&
                    rig_low_core_blocked(
                        &p->rig, world, next, &limb
                    ))
                {
                    contacts[count++].normal = limb;
                }
                // Project the remaining fall onto a steep
                // face and test the result against all
                // neighbouring faces before accepting it.
                for (size_t i = 0; i < count; i++)
                {
                    Vec3 normal = contacts[i].normal;
                    if (normal.y > .045f && normal.y < .64f)
                    {
                        Vec3 fall =
                            V3(0,
                               p->velocity.y * dt -
                                   (clear.y - p->feet.y),
                               0);
                        Vec3 slide = vsub(
                            fall,
                            vscale(normal,
                                   vdot(fall, normal))
                        );
                        Vec3 trial = vadd(clear, slide);
                        if (trial.y < clear.y &&
                            !body_blocked(
                                p, world, config, trial
                            ))
                        {
                            next = trial;
                            slid = true;
                            break;
                        }
                    }
                }
            }
            if (!slid)
            {
                next = clear;
                resisted = p->velocity.y < 0;
                p->velocity.y = 0;
            }
        }
        else if (p->velocity.y < 0 &&
                 limbs_bear_weight(p,
                                   world,
                                   p->feet.y - next.y))
        {
            next.y = p->feet.y;
            p->velocity.y = 0;
            resisted = true;
        }
        p->feet = next;
        if (p->jump_active)
        {
            p->jump_time += dt;
        }
    }
    if (resisted)
    {
        body_support(p, world, config, dt);
        p->jump_active = false;
    }
    else
    {
        p->support = (PlayerSupport){
            .kind =
                p->grounded ? SUPPORT_FEET : SUPPORT_AIR};
    }
    if (p->feet.y < -12)
    {
        bf_log("world",
               "Restoring player to spawn after leaving "
               "terrain");
        player_init(p, world, config, p->spawn);
    }
}

static void stabilise_after_impact (
    Player *p
)
{
    p->posture = CROUCHED;
    p->recovery_time = 0;
    p->recovery_diagnosed = false;
    p->jump_active = false;
    bf_log(
        "movement",
        "Bracing after impact without rotating the ragdoll"
    );
    change_state(p, RECOVERING);
}

static void recover (
    Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    float dt
)
{
    Vec3 drift = V3(p->velocity.x, 0, p->velocity.z);
    Vec3 next = rig_motor(&p->rig,
                          drift,
                          V3(0, 0, 0),
                          p->grounded ? 8 : 1.4f,
                          8,
                          p->grounded,
                          dt);
    p->velocity.x = next.x;
    p->velocity.z = next.z;
    horizontal(p, world, config, vscale(next, dt), dt);
    vertical(p, world, config, dt);
    p->recovery_time += dt;
    const RigBody *hip = &p->rig.body[PELVIS];
    bool stable =
        quat_rotate(hip->orientation, V3(0, 1, 0)).y >
            .64f &&
        vlength(hip->angular_velocity) < 3 &&
        fabsf(p->rig.centre_of_mass.x - p->feet.x) <
            config.radius &&
        fabsf(p->rig.centre_of_mass.z - p->feet.z) <
            config.radius &&
        p->rig.joint_error < .02f &&
        vlength(p->velocity) < 1.2f;
    bool timeout =
        p->recovery_time >= config.recovery_timeout;
    if (timeout && !p->recovery_diagnosed)
    {
        bf_log("recovery",
               "Deadline %.2fs support=%s stable=%d "
               "contacts=%zu",
               p->recovery_time,
               support_name(p->support.kind),
               stable,
               p->support.count);
        p->recovery_diagnosed = true;
    }
    if (p->grounded &&
        ((stable && p->recovery_time > .39f) || timeout))
    {
        for (int stance = stable ? UPRIGHT : CROUCHED;
             stance <= LYING;
             stance++)
        {
            if (!collision_body(
                    world,
                    p->feet,
                    config.radius,
                    config.stance[stance].height
                ))
            {
                p->posture = (Posture)stance;
                bf_log("recovery",
                       "Supported release %.3fs stance=%d "
                       "owner=locomotion",
                       p->recovery_time,
                       stance);
                change_state(p,
                             stance == UPRIGHT
                                 ? STANDING
                                 : (stance == CROUCHED
                                        ? CROUCHING
                                        : PRONE));
                return;
            }
        }
    }
    if (timeout)
    {
        /* Hand gravity back to falling, or contact-limited
         * input to the braced controller. Neither
         * transition sets a transform. */
        bf_log("recovery",
               "Local handover support=%s owner=%s",
               support_name(p->support.kind),
               p->support.kind == SUPPORT_AIR ? "gravity"
                                              : "brace");
        change_state(p,
                     p->support.kind == SUPPORT_AIR
                         ? FALLING
                         : BRACED);
    }
}

static void move_pelvis (
    Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    MoveInput input,
    float dt
)
{
    p->impact = 0;
    p->landing_time = fmaxf(0, p->landing_time - dt);
    p->failed_vault_time =
        fmaxf(0, p->failed_vault_time - dt);
    if (p->state == TUMBLED || p->state == RECOVERING)
    {
        if (input.jump || input.vault)
        {
            bf_log("movement",
                   "Jump and vault inputs ignored during "
                   "recovery");
        }
        recover(p, world, config, dt);
        return;
    }
    if (p->vaulting)
    {
        if (input.jump)
        {
            bf_log(
                "movement",
                "Jump input ignored during active vault"
            );
        }
        VaultResult result =
            vault_advance(p, world, config, input, dt);
        if (result == VAULT_LANDED)
        {
            change_state(p, LANDING);
        }
        else if (result == VAULT_TRIPPED)
        {
            stabilise_after_impact(p);
        }
        return;
    }
    posture(p, world, config, input);
    Vec3 front = V3(sinf(input.yaw), 0, -cosf(input.yaw));
    bool reassess = false;
    if (p->approach_time > 0)
    {
        p->approach_time -= dt;
        float advance =
            vdot(vsub(p->feet, p->approach_point),
                 p->approach_direction);
        if (p->approach_time <= 0 || input.forward < -.1f ||
            input.jump || input.crouch || input.prone ||
            vdot(front, p->approach_direction) < .62f ||
            !p->grounded)
        {
            p->approach_time = 0;
            bf_log("vault",
                   "Approach cancelled owner=locomotion");
        }
        else
        {
            reassess =
                input.forward > .1f && advance > .085f;
        }
    }
    if (input.vault || reassess)
    {
        Vec3 travel = V3(p->velocity.x, 0, p->velocity.z);
        Vec3 approach =
            vlength(travel) > 1.0f &&
                    vdot(vnormal(travel), front) > .78f
                ? vnormal(travel)
                : front;
        if (p->blocked &&
            vdot(approach, p->wall_normal) < -.55f)
        {
            approach = vscale(p->wall_normal, -1);
        }
        if (p->grounded && p->posture != LYING &&
            vault_begin(
                p, world, config, approach, input.run
            ))
        {
            p->blocked = false;
            change_state(p, VAULTING);
            return;
        }
        RayHit obstruction;
        bool risky_attempt =
            !input.jump && p->grounded && input.run &&
            vlength(travel) > 2.65f &&
            collision_ray(world,
                          vadd(p->feet, V3(0, .58f, 0)),
                          approach,
                          .78f,
                          &obstruction);
        if (risky_attempt && p->approach_time <= 0)
        {
            p->failed_vault_time = .19f;
        }
        if (input.jump)
        {
            bf_log(
                "movement",
                "Vault unavailable; Space will try a jump"
            );
        }
        else
        {
            bf_log(
                "movement",
                "Vault unavailable at current position and "
                "posture"
            );
        }
    }
    if (!input.jump && !input.vault && p->blocked &&
        p->grounded && p->posture == UPRIGHT &&
        input.forward > .5f &&
        vdot(front, p->wall_normal) < -.65f &&
        vault_step_onto(p, world, config, front, true))
    {
        p->blocked = false;
        change_state(p, VAULTING);
        return;
    }
    if (input.jump)
    {
        if (p->grounded &&
            p->support.kind == SUPPORT_FEET &&
            p->landing_time <= 0 && p->posture == UPRIGHT &&
            fabsf(p->velocity.y) < .20f)
        {
            Vec3 launch_wish =
                vadd(vscale(front, input.forward),
                     vscale(V3(-front.z, 0, front.x),
                            input.right));
            float pace = input.run
                             ? config.run_speed
                             : config.stance[UPRIGHT].speed;
            Vec3 start =
                V3(p->velocity.x, 0, p->velocity.z);
            Vec3 takeoff = rig_motor(
                &p->rig,
                start,
                vscale(launch_wish,
                       pace /
                           fmaxf(1, vlength(launch_wish))),
                config.acceleration,
                config.turn_acceleration,
                true,
                dt
            );
            p->velocity =
                V3(takeoff.x, config.jump_speed, takeoff.z);
            p->grounded = false;
            p->jump_active = true;
            p->jump_time = 0;
            p->impact = 0;
            bf_log("jump",
                   "Take-off speed=%.3f height=%.3f",
                   config.jump_speed,
                   config.jump_speed * config.jump_speed /
                       (2 * config.gravity));
            change_state(p, JUMPING);
        }
        else
        {
            bf_log("jump",
                   "Ignored: grounded=%d posture=%d "
                   "vertical_speed=%.3f support=%s",
                   p->grounded,
                   p->posture,
                   p->velocity.y,
                   support_name(p->support.kind));
        }
    }
    bool running = input.run && p->posture == UPRIGHT;
    float speed = running ? config.run_speed
                          : config.stance[p->posture].speed;
    Vec3 wish =
        vadd(vscale(front, input.forward),
             vscale(V3(-front.z, 0, front.x), input.right));
    float magnitude = vlength(wish);
    Vec3 target = vscale(wish, speed / fmaxf(1, magnitude));
    if (p->support.kind >= SUPPORT_BODY)
    {
        Vec3 planes[8];
        size_t count = 0;
        for (size_t i = 0; i < p->support.count; i++)
        {
            Vec3 n = p->support.contacts[i].normal;
            if (fabsf(n.y) < .25f)
            {
                planes[count++] = vnormal(V3(n.x, 0, n.z));
            }
        }
        target = wall_slide(target, planes, count, 0);
    }
    float rate =
        p->grounded
            ? (magnitude > 0 ? config.acceleration
                             : config.braking)
            : (magnitude > 0 ? config.air_control : .35f);
    Vec3 velocity = V3(p->velocity.x, 0, p->velocity.z);
    float turn =
        config.turn_acceleration * (running ? 1 : 2);
    if (p->jump_active)
    {
        p->rig.root_force =
            V3(0, -p->rig.mass * config.gravity, 0);
    }
    else
    {
        velocity = rig_motor(&p->rig,
                             velocity,
                             target,
                             rate,
                             turn,
                             p->grounded,
                             dt);
    }
    /* A rapid change in facing can relabel inherited
       forward momentum as backwards speed. */
    if (magnitude > .001f && p->grounded && !p->jump_active)
    {
        float backward = -vdot(velocity, front);
        float limit = config.stance[p->posture].speed;
        if (backward > limit)
        {
            velocity =
                vadd(velocity,
                     vscale(front, backward - limit));
        }
    }
    p->velocity.x = velocity.x;
    p->velocity.z = velocity.z;
    horizontal(
        p,
        world,
        config,
        V3(p->velocity.x * dt, 0, p->velocity.z * dt),
        dt
    );
    Vec3 response = V3(p->velocity.x, 0, p->velocity.z);
    if (p->failed_vault_time > 0 && p->blocked &&
        vlength(vsub(response, velocity)) > 1.35f)
    {
        p->failed_vault_time = 0;
        stabilise_after_impact(p);
        return;
    }
    vertical(p, world, config, dt);
    MoveState state = STANDING;
    if (!p->grounded)
    {
        state =
            p->support.kind != SUPPORT_AIR ? BRACED
            : p->jump_active
                ? (p->jump_time < .12f ? JUMPING : AIRBORNE)
                : FALLING;
    }
    else if (p->landing_time > 0)
    {
        state = LANDING;
    }
    else if (p->posture == LYING)
    {
        state = PRONE;
    }
    else if (p->posture == CROUCHED)
    {
        state = CROUCHING;
    }
    else if (hypotf(p->velocity.x, p->velocity.z) > .10f)
    {
        state = running && vdot(p->velocity, front) > .01f
                    ? RUNNING
                    : WALKING;
    }
    change_state(p, state);
}

static void validate_state (
    Player *p
)
{
    const uint32_t vault_mismatch = 1u << 0;
    const uint32_t airborne_grounded = 1u << 1;
    const uint32_t grounded_airborne = 1u << 2;
    const uint32_t jump_controller_conflict = 1u << 3;
    uint32_t invalid = 0;
    bool airborne_state = p->state == JUMPING ||
                          p->state == AIRBORNE ||
                          p->state == FALLING;
    bool grounded_locomotion =
        p->state == STANDING || p->state == WALKING ||
        p->state == RUNNING || p->state == CROUCHING ||
        p->state == PRONE;
    if (p->vaulting != (p->state == VAULTING))
    {
        invalid |= vault_mismatch;
    }
    if (p->grounded && airborne_state)
    {
        invalid |= airborne_grounded;
    }
    if (!p->grounded && grounded_locomotion)
    {
        invalid |= grounded_airborne;
    }
    if (p->jump_active &&
        (p->vaulting || p->state == RECOVERING ||
         p->state == TUMBLED))
    {
        invalid |= jump_controller_conflict;
    }
    const struct
    {
        uint32_t bit;
        const char *description;
    } errors[] = {
        {vault_mismatch,
         "vault controller and state disagree"},
        {airborne_grounded,
         "airborne state has ground support"},
        {grounded_airborne,
         "grounded locomotion has no ground support"},
        {jump_controller_conflict,
         "jump controller conflicts with traversal "
         "or recovery"}};
    for (size_t i = 0;
         i < sizeof(errors) / sizeof(errors[0]);
         i++)
    {
        if ((invalid & errors[i].bit) &&
            !(p->invalid_state_mask & errors[i].bit))
        {
            bf_log("state-invalid",
                   "%s feet=(%.3f, %.3f, %.3f)",
                   errors[i].description,
                   p->feet.x,
                   p->feet.y,
                   p->feet.z);
        }
    }
    p->invalid_state_mask = invalid;
}

void player_update_rig (
    Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    MoveInput input,
    float dt
)
{
    float speed = hypotf(p->velocity.x, p->velocity.z);
    rig_update(
        &p->rig,
        world,
        (
            RigIntent
        ){.support = p->feet,
          .velocity = p->velocity,
          .yaw = input.yaw,
          .pitch = input.pitch,
          .lean = input.lean,
          .lean_limit = config.max_lean,
          .impact = p->impact,
          .vault = vault_pose(p),
          .fall = p->state == TUMBLED
                      ? clampf(p->recovery_time * 5 + .32f,
                               0,
                               1)
                      : 0,
          .fall_side = p->fall_side,
          .fall_yaw = p->fall_yaw,
          .posture = p->posture,
          .grounded = p->grounded,
          .running = input.run && p->posture == UPRIGHT &&
                     speed > .65f},
        dt
    );
}
void player_update (
    Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    MoveInput input,
    float dt
)
{
    /* The forward coefficient is the projection onto the
       character's facing vector. */
    input.run = input.run && input.forward > .001f;
    SupportKind prior = p->support.kind;
    Vec3 previous_feet = p->feet;
    move_pelvis(p, world, config, input, dt);
    if (uses_low_hitbox(p) && !p->vaulting)
    {
        Rig before = p->rig;
        player_update_rig(p, world, config, input, dt);
        bool joint_contact =
            rig_limit_low_pose(&p->rig, &before, world, dt);
        if (!joint_contact)
        {
            p->prone_clearance_time =
                fmaxf(0, p->prone_clearance_time - dt);
        }
    }
    else
    {
        player_update_rig(p, world, config, input, dt);
        p->prone_clearance_time = 0;
    }
    if (p->grounded)
    {
        p->support = (PlayerSupport){
            .kind = SUPPORT_FEET,
            .normal_load = p->rig.mass * config.gravity};
    }
    else if (p->vaulting)
    {
        p->support = (PlayerSupport){.kind = SUPPORT_AIR};
        if (p->rig.hand_contact && p->rig.hand_load > 1)
        {
            p->support.kind = SUPPORT_BODY;
            p->support.normal_load = p->rig.hand_load;
        }
    }
    if (prior != p->support.kind)
    {
        bf_log("support",
               "%s -> %s contacts=%zu resisted=%.3f "
               "feet=(%.3f,%.3f,%.3f)",
               support_name(prior),
               support_name(p->support.kind),
               p->support.count,
               p->support.resisted_time,
               p->feet.x,
               p->feet.y,
               p->feet.z);
    }
    float requested = hypotf(input.forward, input.right);
    float displacement =
        vlength(vsub(p->feet, previous_feet));
    if (p->blocked && p->grounded && requested > .25f &&
        displacement < .002f)
    {
        p->blocked_time += dt;
        if (p->blocked_time > .35f && !p->contact_reported)
        {
            bf_log("collision",
                   "Persistent contact: no tangential "
                   "escape for %.2f seconds",
                   p->blocked_time);
            p->contact_reported = true;
        }
    }
    else
    {
        p->blocked_time = 0;
        p->contact_reported = false;
    }
    validate_state(p);
}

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
                        .run_speed = 5.0f,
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
                        .max_lean = .385f,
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
                                        "recovering"};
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
    *p = (Player){
        .feet = spawn, .spawn = spawn, .grounded = true};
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
    if (collision_body(world,
                       p->feet,
                       config.radius,
                       config.stance[requested].height))
    {
        bf_log("collision",
               "Posture blocked by body clearance");
        return;
    }
    p->posture = requested;
    bf_log("camera",
           "Posture clearance target=%.2f metres",
           config.stance[requested].height);
}

static Vec3 horizontal_candidate (
    const Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    Vec3 delta
)
{
    Vec3 next = vadd(p->feet, delta);
    float floor;
    if (p->grounded && player_support(world,
                                      next,
                                      config.step_up,
                                      config.ground_snap,
                                      config.radius,
                                      &floor))
    {
        Vec3 supported = V3(next.x, floor, next.z);
        if (!collision_body(
                world,
                supported,
                config.radius,
                config.stance[p->posture].height
            ))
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
    MoveConfig config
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
    const float maximum = fminf(.15f, config.radius * .60f);
    Vec3 best = p->feet;
    float best_distance = INFINITY;
    for (int direction = 0; direction < 16; direction++)
    {
        float angle = 2 * BF_PI * direction / 16;
        Vec3 axis = V3(cosf(angle), 0, sinf(angle));
        for (float distance = increment;
             distance <= maximum;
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
    p->feet = best;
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
    bf_log("recovery",
           "Resolved player overlap by %.3f metres",
           best_distance);
    p->overlap_reported = false;
    return true;
}

static void horizontal (
    Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    Vec3 delta
)
{
    recover_overlap(p, world, config);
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
        if (!collision_body(
                world, next, config.radius, height
            ))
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
            if (collision_body(
                    world, trial, config.radius, height
                ))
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
        for (size_t i = 0; i < count; i++)
        {
            separated =
                vadd(separated,
                     vscale(normals[i], .0015f / count));
        }
        if (!collision_body(
                world, separated, config.radius, height
            ))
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
    float down =
        p->grounded ? config.ground_snap
                    : fmaxf(0, -p->velocity.y * dt) + .015f;
    float floor;
    if (p->velocity.y <= .05f &&
        player_support(world,
                       p->feet,
                       .038f,
                       down,
                       config.radius,
                       &floor))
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
        float height = config.stance[p->posture].height;
        if (collision_body(
                world, next, config.radius, height
            ))
        {
            /* A steep face can obstruct the fall without
             * qualifying as walkable support. */
            Vec3 clear = p->feet;
            for (int i = 0; i < 8; i++)
            {
                Vec3 middle = vmix(clear, next, .5f);
                if (collision_body(
                        world, middle, config.radius, height
                    ))
                {
                    next = middle;
                }
                else
                {
                    clear = middle;
                }
            }
            next = clear;
            p->velocity.y = 0;
        }
        p->feet = next;
        if (p->jump_active)
        {
            p->jump_time += dt;
        }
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
    horizontal(p, world, config, vscale(next, dt));
    vertical(p, world, config, dt);
    if (!p->grounded)
    {
        return;
    }
    p->recovery_time += dt;
    if (p->state == TUMBLED && p->recovery_time > .50f &&
        vlength(next) < .30f &&
        !collision_body(world,
                        p->feet,
                        config.radius,
                        config.stance[CROUCHED].height))
    {
        p->posture = CROUCHED;
        p->recovery_time = 0;
        change_state(p, RECOVERING);
    }
    if (p->state == RECOVERING && p->recovery_time > .39f)
    {
        if (!collision_body(world,
                            p->feet,
                            config.radius,
                            config.stance[UPRIGHT].height))
        {
            p->posture = UPRIGHT;
            change_state(p, STANDING);
        }
        else
        {
            change_state(p, CROUCHING);
        }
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
        if (p->vault_withdrawal &&
            vault_withdraw(p, world, config, dt))
        {
            return;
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
    if (input.vault)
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
        if (risky_attempt)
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
    if (input.jump)
    {
        if (p->grounded && p->landing_time <= 0 &&
            p->posture == UPRIGHT &&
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
                   "vertical_speed=%.3f",
                   p->grounded,
                   p->posture,
                   p->velocity.y);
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
    p->velocity.x = velocity.x;
    p->velocity.z = velocity.z;
    horizontal(
        p,
        world,
        config,
        V3(p->velocity.x * dt, 0, p->velocity.z * dt)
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
            p->jump_active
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
        state = running ? RUNNING : WALKING;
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

void player_update (
    Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    MoveInput input,
    float dt
)
{
    Vec3 previous_feet = p->feet;
    move_pelvis(p, world, config, input, dt);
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
    validate_state(p);
}

#include "../include/battlefield.h"
#include "../include/camera.h"
#include "../include/character.h"
#include "../include/movement.h"
#include "../src/world/terrain.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void check (
    bool passed, const char *description
)
{
    if (!passed)
    {
        fprintf(stderr, "FAIL %s\n", description);
        exit(EXIT_FAILURE);
    }
    printf("PASS %s\n", description);
}

static bool close_to (
    float value, float expected
)
{
    return fabsf(value - expected) < .001f;
}

static void maths (
    void
)
{
    Mat4 transform = mat_mul(
        mat_translate(V3(4, 2, 1)),
        mat_mul(mat_rotation(V3(0, 1, 0), BF_PI / 2),
                mat_scale(V3(2, 1, 1)))
    );
    Vec3 point = mat_point(transform, V3(1, 0, 0));
    check(close_to(point.x, 4) && close_to(point.y, 2) &&
              close_to(point.z, -1),
          "Column-major model translation, rotation and "
          "scaling");
    Mat4 view =
        mat_view(V3(1, 2, 3), V3(0, 0, -1), V3(0, 1, 0));
    point = mat_point(view, V3(1, 2, 2));
    check(close_to(point.x, 0) && close_to(point.y, 0) &&
              close_to(point.z, -1),
          "View transform places a forward point on the "
          "optical axis");
    Mat4 project = mat_perspective(BF_PI / 2, 2, .1f, 10);
    check(close_to(project.m[0], .5f) &&
              close_to(project.m[5], 1) &&
              close_to(project.m[10] * -.1f + project.m[14],
                       -.1f) &&
              close_to(project.m[10] * -10 + project.m[14],
                       10),
          "Perspective aspect and near/far clip mapping");
}

static void geometry (
    void
)
{
    const Vertex v[] = {{.position = {-1, 0, 1}},
                        {.position = {1, 0, 1}},
                        {.position = {1, 0, -1}}};
    const uint32_t valid[] = {0, 1, 2},
                   invalid[] = {0, 1, 3};
    Mesh mesh = {0};
    check(!mesh_copy(&mesh, v, 3, invalid, 3) &&
              mesh_copy(&mesh, v, 3, valid, 3),
          "Arbitrary indexed mesh import validates vertex "
          "indices");
    check(mesh.vertices != v && mesh.indices != valid &&
              mesh.index_count == 3,
          "Imported arrays have owned storage");
    mesh_destroy(&mesh);
    check(
        mesh_prism(&mesh) && mesh.index_count == 24 &&
            mesh.vertices[0].normal.y < -.99f,
        "Triangular prism supplies consistently wound sides"
    );
    mesh_destroy(&mesh);
    check(
        mesh_cube(&mesh, V3(2, 3, 4)) &&
            close_to(mesh.vertices[0].position.z, 2) &&
            close_to(mesh.vertices[0].position.y, -1.5f),
        "Rectangular prism scales each axis independently"
    );
    mesh_destroy(&mesh);
    Triangle t = {
        v[0].position, v[1].position, v[2].position};
    RayHit hit;
    check(ray_triangle(
              V3(.5f, 2, 0), V3(0, -1, 0), t, 3, &hit
          ) && close_to(hit.distance, 2) &&
              close_to(hit.normal.y, 1),
          "Ray hit reports world position, normal and "
          "distance");
    check(!ray_triangle(
              V3(.5f, 2, 0), V3(0, -1, 0), t, 1, &hit
          ) &&
              !ray_triangle(
                  V3(.5f, 2, 0), V3(0, 0, -1), t, 3, &hit
              ) &&
              !ray_triangle(
                  V3(-2, 2, 0), V3(0, -1, 0), t, 3, &hit
              ),
          "Ray rejects out-of-range, parallel and outside "
          "intersections");
}

static Object solid (
    MeshKind mesh, Vec3 position, Vec3 scale
)
{
    return (Object){.model =
                        mat_mul(mat_translate(position),
                                mat_scale(scale)),
                    .mesh = mesh,
                    .solid = true};
}

static void tangent_space (
    void
)
{
    const Vertex vertices[] = {
        {.position = {0, 0, 0}, .normal = {0, 0, 1}},
        {.position = {1, 0, 0},
         .normal = {0, 0, 1},
         .u = 1},
        {.position = {0, 1, 0},
         .normal = {0, 0, 1},
         .v = 1},
        {.position = {2, 0, 0},
         .normal = {0, 0, 1},
         .u = 1},
        {.position = {3, 0, 0}, .normal = {0, 0, 1}},
        {.position = {2, 1, 0},
         .normal = {0, 0, 1},
         .u = 1,
         .v = 1},
        {.position = {4, 0, 0}, .normal = {0, 0, 1}},
        {.position = {5, 0, 0}, .normal = {0, 0, 1}},
        {.position = {4, 1, 0}, .normal = {0, 0, 1}}};
    const uint32_t indices[] = {0, 1, 2, 3, 4, 5, 6, 7, 8};
    Mesh mesh = {0};
    Vertex generated[9];
    check(mesh_copy(&mesh, vertices, 9, indices, 9) &&
              mesh_tangents(&mesh, generated),
          "Generate tangents for indexed, mirrored and "
          "degenerate UVs");
    check(generated[0].handedness == 1 &&
              generated[3].handedness == -1 &&
              close_to(generated[0].tangent.x, 1) &&
              close_to(generated[3].tangent.x, -1) &&
              close_to(vlength(generated[6].tangent), 1) &&
              close_to(vdot(generated[6].tangent,
                            generated[6].normal),
                       0),
          "Tangent generation preserves handedness and "
          "supplies an orthogonal fallback");
    mesh_destroy(&mesh);
}

static void physics (
    void
)
{
    Scene scene = {0};
    check(mesh_plane(&scene.meshes[MESH_PLANE]) &&
              mesh_cube(&scene.meshes[MESH_CUBE],
                        V3(1, 1, 1)) &&
              scene_add(&scene,
                        solid(MESH_PLANE,
                              V3(0, 0, 0),
                              V3(20, 1, 20))) &&
              scene_add(&scene,
                        solid(MESH_CUBE,
                              V3(0, 1.35f, -3),
                              V3(2, .20f, 1))) &&
              scene_add(&scene,
                        solid(MESH_CUBE,
                              V3(-4, .36f, 0),
                              V3(2, .72f, 2))),
          "Construct solid transformed test geometry");
    CollisionWorld *world = collision_create(&scene);
    check(world != NULL, "Build the world triangle index");
    RayHit hit;
    check(collision_ray(
              world, V3(0, 2, -3), V3(0, -1, 0), 4, &hit
          ) && hit.object == 1 &&
              close_to(hit.point.y, 1.45f),
          "Spatial query finds nearest transformed mesh");
    check(
        collision_body(world, V3(0, 0, -3), .25f, 1.78f) &&
            !collision_body(
                world, V3(0, 0, -3), .25f, 1.16f
            ),
        "Cylinder checks standing and crouched clearance"
    );
    check(collision_body(
              world, V3(1.17f, 0, -3), .25f, 1.78f
          ) && !collision_body(world,
                               V3(1.30f, 0, -3),
                               .25f,
                               1.78f),
          "Cylinder detects contact beyond the centre ray");

    MoveConfig defaults = movement_defaults();
    Player p;
    check(player_init(&p, world, defaults, V3(0, 0, -1.5f)),
          "Initialise a clear grounded spawn");
    const float tick = 1.0f / 120;
    player_update(&p,
                  world,
                  defaults,
                  (MoveInput){.crouch = true},
                  tick);
    for (int i = 0; i < 141; i++)
    {
        player_update(&p,
                      world,
                      defaults,
                      (MoveInput){.forward = 1},
                      tick);
    }
    player_update(&p,
                  world,
                  defaults,
                  (MoveInput){.crouch = true},
                  tick);
    check(
        p.posture == CROUCHED && p.feet.z < -2.8f,
        "Standing is refused beneath a low solid ceiling"
    );

    check(player_init(&p, world, defaults, V3(-4, .72f, 0)),
          "Initialise on a raised platform");
    bool falling = false, landing = false;
    for (int i = 0; i < 145; i++)
    {
        player_update(&p,
                      world,
                      defaults,
                      (MoveInput){.forward = 1,
                                  .run = true},
                      tick);
        falling |= p.state == FALLING;
        landing |= p.state == LANDING;
    }
    check(falling && landing && close_to(p.feet.y, 0) &&
              p.grounded,
          "A platform edge produces a fall and a grounded "
          "landing");
    collision_destroy(world);
    scene_destroy(&scene);
}

static void jump_physics (
    void
)
{
    Scene scene = {0};
    check(
        mesh_plane(&scene.meshes[MESH_PLANE]) &&
            mesh_cube(&scene.meshes[MESH_CUBE],
                      V3(1, 1, 1)) &&
            scene_add(&scene,
                      solid(MESH_PLANE,
                            V3(0, 0, 0),
                            V3(20, 1, 20))) &&
            scene_add(&scene,
                      solid(MESH_CUBE,
                            V3(0, .175f, -1.15f),
                            V3(2, .35f, 1))),
        "Construct flat ground and a modest jump platform"
    );
    CollisionWorld *world = collision_create(&scene);
    MoveConfig config = movement_defaults();
    const float tick = 1.f / 120;
    Player player;
    check(world && player_init(
                       &player, world, config, V3(0, 0, 2)
                   ),
          "Spawn for a stationary jump");
    player_update(&player,
                  world,
                  config,
                  (MoveInput){.jump = true},
                  tick);
    check(
        player.state == JUMPING && !player.grounded &&
            player.velocity.y > 2.9f,
        "A grounded jump applies a bounded upward impulse"
    );
    float apex = player.feet.y;
    float before_repeat = 0, after_repeat = 0;
    bool landed = false;
    for (int frame = 0; frame < 100; frame++)
    {
        MoveInput input = {0};
        if (frame == 4)
        {
            before_repeat = player.velocity.y;
            input.jump = true;
        }
        player_update(&player, world, config, input, tick);
        if (frame == 4)
        {
            after_repeat = player.velocity.y;
        }
        apex = fmaxf(apex, player.feet.y);
        if (player.grounded)
        {
            landed = true;
            break;
        }
    }
    check(apex > .39f && apex < .52f && landed &&
              player.state == LANDING,
          "A stationary jump reaches a modest height and "
          "lands");
    check(after_repeat < before_repeat &&
              after_repeat < config.jump_speed * .90f &&
              !player.jump_active,
          "An airborne jump press cannot retrigger the "
          "impulse");

    check(
        player_init(&player, world, config, V3(0, 0, .10f)),
        "Spawn to jump while walking toward a platform"
    );
    for (int frame = 0; frame < 20; frame++)
    {
        player_update(&player,
                      world,
                      config,
                      (MoveInput){.forward = 1},
                      tick);
    }
    player_update(&player,
                  world,
                  config,
                  (MoveInput){.forward = 1, .jump = true},
                  tick);
    bool reached_platform = false;
    for (int frame = 0; frame < 100; frame++)
    {
        player_update(&player,
                      world,
                      config,
                      (MoveInput){.forward = 1},
                      tick);
        if (player.grounded && player.feet.y > .34f)
        {
            reached_platform = true;
            break;
        }
    }
    check(
        reached_platform && player.state == LANDING &&
            player.feet.z < -.35f,
        "A walking jump lands on modestly raised terrain"
    );
    collision_destroy(world);
    scene_destroy(&scene);
}

static void oblique_collision (
    void
)
{
    Scene scene = {0};
    float yaw = .61f;
    Vec3 face = V3(0, 1, -3);
    Vec3 normal = V3(sinf(yaw), 0, cosf(yaw));
    Vec3 tangent = V3(cosf(yaw), 0, -sinf(yaw));
    Object wall = solid(MESH_CUBE, face, V3(12, 2, .2f));
    wall.model =
        mat_mul(mat_translate(face),
                mat_mul(mat_rotation(V3(0, 1, 0), yaw),
                        mat_scale(V3(12, 2, .2f))));
    check(mesh_plane(&scene.meshes[MESH_PLANE]) &&
              mesh_cube(&scene.meshes[MESH_CUBE],
                        V3(1, 1, 1)) &&
              scene_add(&scene,
                        solid(MESH_PLANE,
                              V3(0, 0, 0),
                              V3(24, 1, 24))) &&
              scene_add(&scene, wall),
          "Construct a rotated wall on a level floor");
    CollisionWorld *world = collision_create(&scene);
    MoveConfig config = movement_defaults();
    Player player;
    Vec3 spawn = vadd(V3(0, 0, -3), vscale(normal, 2.2f));
    check(world &&
              player_init(&player, world, config, spawn),
          "Spawn for diagonal wall test");
    const float tick = 1.0f / 120;
    bool clear = true, slid = false;
    for (int i = 0; i < 210; i++)
    {
        player_update(&player,
                      world,
                      config,
                      (MoveInput){.forward = 1,
                                  .run = true},
                      tick);
        clear &= vdot(vsub(player.feet, face), normal) >=
                 config.radius + .099f;
        if (player.blocked &&
            vdot(player.velocity, tangent) > 2)
        {
            slid |=
                fabsf(vdot(player.velocity, normal)) < .05f;
        }
    }
    check(clear && slid &&
              vdot(vsub(player.feet, face), tangent) > 3,
          "Oblique impact retains tangential speed beside "
          "a rotated wall");
    check(player_init(&player, world, config, spawn),
          "Reset for near-normal wall test");
    for (int i = 0; i < 165; i++)
    {
        player_update(&player,
                      world,
                      config,
                      (MoveInput){.forward = 1,
                                  .run = true,
                                  .yaw = -yaw + .12f},
                      tick);
    }
    check(player.blocked &&
              vlength(player.velocity) < .002f &&
              vdot(vsub(player.feet, face), normal) >=
                  config.radius + .099f,
          "Near-normal impact stops inside the 15-degree "
          "threshold");
    collision_destroy(world);
    scene_destroy(&scene);
}

static void slope_is_not_a_vault (
    void
)
{
    Scene scene = {0};
    Object slope =
        solid(MESH_PLANE, V3(0, 0, 0), V3(12, 1, 12));
    slope.model = mat_mul(mat_rotation(V3(1, 0, 0), -.22f),
                          slope.model);
    check(
        mesh_plane(&scene.meshes[MESH_PLANE]) &&
            scene_add(&scene, slope),
        "Construct a continuous slope with no obstacle face"
    );
    CollisionWorld *world = collision_create(&scene);
    MoveConfig config = movement_defaults();
    Player player;
    check(world && player_init(
                       &player, world, config, V3(0, 0, 0)
                   ),
          "Spawn on the gentle slope");
    Vec3 start = player.feet;
    bool stationary = true;
    for (int tick = 0; tick < 72; tick++)
    {
        player_update(&player,
                      world,
                      config,
                      (MoveInput){.vault = tick % 15 == 0},
                      1.f / 120);
        stationary &=
            !player.vaulting && player.grounded &&
            vlength(vsub(player.feet, start)) < .001f;
    }
    check(stationary,
          "Repeated vault input cannot propel the player "
          "up a gentle slope");
    collision_destroy(world);
    scene_destroy(&scene);
}

static void vault_geometry (
    void
)
{
    Scene scene = {0};
    check(mesh_plane(&scene.meshes[MESH_PLANE]) &&
              mesh_cube(&scene.meshes[MESH_CUBE],
                        V3(1, 1, 1)) &&
              scene_add(&scene,
                        solid(MESH_PLANE,
                              V3(0, 0, 0),
                              V3(28, 1, 28))) &&
              scene_add(&scene,
                        solid(MESH_CUBE,
                              V3(.31f, .91f, -2),
                              V3(.39f, .80f, .35f))) &&
              scene_add(&scene,
                        solid(MESH_CUBE,
                              V3(4, .82f, -2),
                              V3(2, 1.64f, .3f))) &&
              scene_add(&scene,
                        solid(MESH_CUBE,
                              V3(-4, .62f, -4),
                              V3(2, 1.24f, 4))) &&
              scene_add(&scene,
                        solid(MESH_CUBE,
                              V3(8, .6f, -2),
                              V3(2, 1.20f, .35f))) &&
              scene_add(&scene,
                        solid(MESH_CUBE,
                              V3(8, 2.32f, -2),
                              V3(2, .18f, 2))),
          "Construct floating, tall, broad and "
          "overhead-blocked vault geometries");
    CollisionWorld *world = collision_create(&scene);
    MoveConfig config = movement_defaults();
    Player player;
    const float tick = 1.0f / 120;
    MoveInput vault = {.vault = true};
    check(world && player_init(
                       &player, world, config, V3(0, 0, -1)
                   ),
          "Spawn at off-axis floating obstacle");
    player_update(&player, world, config, vault, tick);
    check(player.vaulting &&
              player.traversal.style == VAULT_SUPPORTED &&
              player.traversal.crown > 1.28f &&
              player.traversal.hand_side >= 0,
          "Footprint detects a high surface missed by the "
          "old low centre ray");
    bool bounded = true, integrated = true;
    for (int i = 0; i < 150; i++)
    {
        Vec3 before = player.feet;
        bool traversing = player.vaulting;
        player_update(
            &player, world, config, (MoveInput){0}, tick
        );
        if (traversing)
        {
            Vec3 travel = vsub(player.feet, before);
            integrated &=
                fabsf(travel.x - player.velocity.x * tick) <
                    .001f &&
                fabsf(travel.z - player.velocity.z * tick) <
                    .001f;
        }
        for (int part = 1; part < RIG_BODY_COUNT; part++)
        {
            Vec3 local =
                quat_error(player.rig.body[part].local,
                           QUAT_IDENTITY);
            const RigSegment *limit = &rig_segments()[part];
            bounded &=
                local.x >= limit->minimum.x - .002f &&
                local.x <= limit->maximum.x + .002f &&
                local.y >= limit->minimum.y - .002f &&
                local.y <= limit->maximum.y + .002f &&
                local.z >= limit->minimum.z - .002f &&
                local.z <= limit->maximum.z + .002f;
        }
    }
    check(integrated,
          "Vault translation integrates the retained "
          "horizontal velocity without an exit reset");
    check(bounded,
          "All articulated joint limits hold throughout an "
          "off-axis vault");
    check(player.grounded && player.feet.z < -2.38f,
          "The off-axis vault completes on the far side");

    check(player_init(&player, world, config, V3(4, 0, -1)),
          "Spawn at over-limit wall");
    player_update(&player, world, config, vault, tick);
    check(!player.vaulting,
          "Obstacle above 1.50 metres is refused");

    check(
        player_init(&player, world, config, V3(-4, 0, -1)),
        "Spawn at broad platform"
    );
    player_update(&player, world, config, vault, tick);
    check(player.vaulting &&
              close_to(player.traversal.landing.y, 1.24f) &&
              player.traversal.landing.z < -2,
          "Broad platform offers a supported landing above "
          "the floor");
    printf("Raised vault staging near=%.3f launch=%.3f "
           "launched=%d\n",
           player.traversal.near_edge,
           player.traversal.launch_distance,
           player.traversal.launched);
    float raised_eye = player.rig.eye.y,
          raised_peak = raised_eye;
    for (int i = 0; i < 210; i++)
    {
        player_update(
            &player, world, config, (MoveInput){0}, tick
        );
        if (player.vaulting)
        {
            raised_peak =
                fmaxf(raised_peak, player.rig.eye.y);
        }
    }
    printf("Raised vault head rise %.3f m\n",
           raised_peak - raised_eye);
    check(raised_peak - raised_eye <= .40f,
          "The raised vault keeps head rise within 40 cm "
          "before the player stands on the platform");
    check(player.grounded &&
              close_to(player.feet.y, 1.24f) &&
              player.feet.z < -2,
          "A raised vault lands and stays on the platform");

    check(player_init(&player, world, config, V3(8, 0, -1)),
          "Spawn at obstructed vault");
    player_update(&player, world, config, vault, tick);
    check(!player.vaulting,
          "Overhead geometry prevents an otherwise "
          "reachable vault");
    collision_destroy(world);
    scene_destroy(&scene);
}

static void traversal_approaches (
    void
)
{
    Scene scene = {0};
    check(mesh_plane(&scene.meshes[MESH_PLANE]) &&
              mesh_cube(&scene.meshes[MESH_CUBE],
                        V3(1, 1, 1)) &&
              scene_add(&scene,
                        solid(MESH_PLANE,
                              V3(0, 0, 0),
                              V3(24, 1, 24))) &&
              scene_add(&scene,
                        solid(MESH_CUBE,
                              V3(0, .40f, 0),
                              V3(2, .80f, .44f))),
          "Construct a low obstacle for angle and distance "
          "vaults");
    CollisionWorld *world = collision_create(&scene);
    MoveConfig config = movement_defaults();
    const float dt = 1.f / 120;
    const float distances[] = {1.18f, 1.48f};
    bool traversed = world != NULL;
    unsigned accepted = 0;
    for (int angle = 0; angle < 8; angle++)
    {
        for (size_t d = 0;
             d < sizeof(distances) / sizeof(distances[0]);
             d++)
        {
            Vec3 start = V3(
                0, 0, (angle < 4 ? 1 : -1) * distances[d]
            );
            Player player;
            if (!player_init(&player, world, config, start))
            {
                traversed = false;
                continue;
            }
            float away_yaw = (angle < 4 ? 0 : BF_PI) +
                             ((angle % 4) - 1) * BF_PI / 8;
            player_update(&player,
                          world,
                          config,
                          (MoveInput){.vault = true,
                                      .yaw = away_yaw},
                          dt);
            /* A distant candidate needs player-driven
             * approach. */
            for (int tick = 0;
                 tick < 100 && player.approach_time > 0 &&
                 !player.vaulting;
                 tick++)
            {
                float yaw =
                    atan2f(player.approach_direction.x,
                           -player.approach_direction.z);
                player_update(&player,
                              world,
                              config,
                              (MoveInput){.forward = 1,
                                          .yaw = yaw},
                              dt);
            }
            if (!player.vaulting)
            {
                printf("Vault plan rejected angle=%d "
                       "distance=%.2f\n",
                       angle * 45,
                       distances[d]);
                traversed = false;
                continue;
            }
            accepted++;
            Vec3 traversal_direction =
                player.traversal.direction;
            for (int frame = 0;
                 frame < 360 && player.vaulting;
                 frame++)
            {
                player_update(&player,
                              world,
                              config,
                              (MoveInput){.yaw = away_yaw},
                              dt);
            }
            bool completed =
                player.grounded &&
                player.state != TUMBLED &&
                player.state != RECOVERING &&
                vdot(vsub(player.feet, start),
                     traversal_direction) > .75f;
            if (!completed)
            {
                printf(
                    "Vault did not complete angle=%d "
                    "distance=%.2f "
                    "grounded=%d state=%s progress=%.3f\n",
                    angle * 45,
                    distances[d],
                    player.grounded,
                    movement_state_name(player.state),
                    vdot(vsub(player.feet, start),
                         traversal_direction)
                );
            }
            traversed &= completed;
        }
    }
    printf("Vault approach sweep accepted %u/16 plans\n",
           accepted);
    check(traversed && accepted == 16,
          "Vault planning succeeds at eight angles and two "
          "distances");
    collision_destroy(world);
    scene_destroy(&scene);
}

static void corner_recovery (
    void
)
{
    Scene scene = {0};
    check(
        mesh_plane(&scene.meshes[MESH_PLANE]) &&
            mesh_cube(&scene.meshes[MESH_CUBE],
                      V3(1, 1, 1)) &&
            scene_add(&scene,
                      solid(MESH_PLANE,
                            V3(0, 0, 0),
                            V3(20, 1, 20))) &&
            scene_add(&scene,
                      solid(MESH_CUBE,
                            V3(-.05f, 1, 0),
                            V3(.10f, 2, 20))) &&
            scene_add(&scene,
                      solid(MESH_CUBE,
                            V3(0, 1, -.05f),
                            V3(20, 2, .10f))),
        "Construct perpendicular walls meeting at a corner"
    );
    CollisionWorld *world = collision_create(&scene);
    MoveConfig config = movement_defaults();
    const float dt = 1.f / 120;
    Player player;
    Vec3 start = V3(1.1f, 0, 1.1f);
    check(world &&
              player_init(&player, world, config, start),
          "Spawn outside the solid corner");
    for (int frame = 0; frame < 180; frame++)
    {
        player_update(&player,
                      world,
                      config,
                      (MoveInput){.forward = 1,
                                  .run = true,
                                  .yaw = -BF_PI / 4},
                      dt);
    }
    Vec3 normals[8];
    size_t contacts =
        collision_contacts(world,
                           vadd(player.feet,
                                V3(-.003f, 0, -.003f)),
                           config.radius,
                           config.stance[UPRIGHT].height,
                           V3(-.02f, 0, -.02f),
                           normals,
                           8);
    bool safely_blocked =
        player.blocked && vlength(player.velocity) < .02f &&
        player.feet.x > config.radius &&
        player.feet.z > config.radius && contacts >= 2;
    Vec3 blocked_at = player.feet;
    for (int frame = 0; frame < 90; frame++)
    {
        player_update(&player,
                      world,
                      config,
                      (MoveInput){.forward = -1,
                                  .yaw = -BF_PI / 4},
                      dt);
    }
    check(safely_blocked &&
              vlength(vsub(player.feet, blocked_at)) >
                  .45f &&
              player.feet.x > .7f && player.feet.z > .7f,
          "Multi-normal corner blocking keeps the player "
          "stable and allows retreat");
    collision_destroy(world);
    scene_destroy(&scene);
}

static void vault_clearance (
    void
)
{
    const struct
    {
        float height, x, distance, yaw, speed;
    } attempts[] = {{.70f, 0, .448f, 0, 2},
                    {.93f, .60f, 1.330f, .42f, 2},
                    {1.16f, 1.20f, 1.183f, 0, 0},
                    {1.39f, 1, .889f, -.21f, 2},
                    {1.39f, 1.20f, .742f, -.42f, 0}};
    MoveConfig config = movement_defaults();
    const float dt = 1.f / 120;
    bool stayed_above_floor = true, escaped = true;
    bool tumbled = false, rejected = false;
    bool stayed_upright = true, continuous = true;
    for (size_t i = 0;
         i < sizeof(attempts) / sizeof(attempts[0]);
         i++)
    {
        float h = attempts[i].height;
        Scene scene = {0};
        check(mesh_plane(&scene.meshes[MESH_PLANE]) &&
                  mesh_cube(&scene.meshes[MESH_CUBE],
                            V3(1, 1, 1)) &&
                  scene_add(&scene,
                            solid(MESH_PLANE,
                                  V3(0, 0, 0),
                                  V3(20, 1, 20))) &&
                  scene_add(&scene,
                            solid(MESH_CUBE,
                                  V3(0, h / 2, 0),
                                  V3(2, h, .36f))),
              "Construct a solid wall for the vault "
              "clearance regression");
        CollisionWorld *world = collision_create(&scene);
        Player player;
        Vec3 start =
            V3(attempts[i].x, 0, attempts[i].distance);
        check(world && player_init(
                           &player, world, config, start
                       ),
              "Spawn at the obstructed vault approach");
        float yaw = attempts[i].yaw;
        player.velocity =
            vscale(V3(sinf(yaw), 0, -cosf(yaw)),
                   attempts[i].speed);
        player_update(&player,
                      world,
                      config,
                      (MoveInput){.vault = true,
                                  .yaw = yaw},
                      dt);
        rejected |=
            !player.vaulting &&
            (player.infeasible || player.approach_time > 0);
        check(player.vaulting ||
                  (player.grounded &&
                   (player.infeasible ||
                    player.approach_time > 0) &&
                   vlength(vsub(player.feet, start)) <
                       .035f),
              "Edge vault starts or declines an infeasible "
              "transfer locally");
        for (int tick = 0; tick < 340; tick++)
        {
            MoveInput input = {.yaw = yaw};
            if (tick < 121 && attempts[i].speed > 0)
            {
                input.forward = 1;
            }
            if (tick > 7 && tick < 95)
            {
                input.yaw += sinf(tick * .29f) * 2.8f;
                input.pitch = cosf(tick * .21f) * 1.2f;
                input.forward = input.right =
                    tick % 7 < 3 ? -1 : 1;
            }
            Vec3 prior = player.feet;
            player_update(
                &player, world, config, input, dt
            );
            continuous &=
                vlength(vsub(player.feet, prior)) < .085f;
            tumbled |= player.state == TUMBLED;
            if (player.state == RECOVERING)
            {
                stayed_upright &=
                    quat_rotate(
                        player.rig.body[PELVIS].orientation,
                        V3(0, 1, 0)
                    )
                        .y > .55f;
            }
            stayed_above_floor &= player.feet.y >= -.012f;
        }
        escaped &=
            player.grounded && player.state == STANDING &&
            !collision_body(world,
                            player.feet,
                            config.radius,
                            config.stance[UPRIGHT].height);
        Vec3 before = player.feet;
        float away = before.z > 0 ? -1 : 1;
        for (int tick = 0; tick < 60; tick++)
        {
            player_update(&player,
                          world,
                          config,
                          (MoveInput){.forward = away},
                          dt);
        }
        escaped &= vlength(vsub(player.feet, before)) > .5f;
        collision_destroy(world);
        scene_destroy(&scene);
    }
    check(stayed_above_floor,
          "A vault with rapid aim and input changes cannot "
          "descend through the floor");
    check(
        !tumbled && rejected && stayed_upright && escaped &&
            continuous,
        "Blocked vaults brace upright outside the wall and "
        "let the player walk away"
    );
}

/* Rebuild the controller hand-off at the coordinates
 * supplied in SPEC-006. Injecting the failed state isolates
 * recovery from admission. */
static void cancelled_trench_vault (
    void
)
{
    Scene scene = {0};
    check(
        scene_trench(&scene),
        "Construct trench for the cancelled-vault hand-off"
    );
    /* Retain the old slot as an isolated recovery fixture.
     * The authored trench now covers it with steel panels.
     */
    for (size_t i = 0; i < scene.count; i++)
    {
        if (scene.objects[i].material == MAT_METAL)
        {
            scene.objects[i].solid = false;
        }
    }
    CollisionWorld *world = collision_create(&scene);
    Player player;
    MoveConfig config = movement_defaults();
    check(world && player_init(
                       &player, world, config, scene.spawn
                   ),
          "Initialise the recovery rig");
    player.feet = V3(-1.606f, -1.842f, -.604f);
    player.state = RECOVERING;
    player.posture = CROUCHED;
    player.grounded = false;
    rig_init(&player.rig,
             world,
             (RigIntent){.support = player.feet,
                         .posture = CROUCHED});
    float largest = 0;
    float dt = 1.f / 120;
    for (int i = 0; i < 180; i++)
    {
        Vec3 before = player.feet;
        player_update(
            &player, world, config, (MoveInput){0}, dt
        );
        largest = fmaxf(largest,
                        vlength(vsub(player.feet, before)));
    }
    check(player.state == STANDING &&
              player.support.kind == SUPPORT_FEET &&
              !collision_body(
                  world,
                  player.feet,
                  config.radius,
                  config.stance[UPRIGHT].height
              ) &&
              largest < .045f,
          "The reported cancelled pose separates locally "
          "and releases stable foot support");
    player_update(&player,
                  world,
                  config,
                  (MoveInput){.jump = true},
                  dt);
    check(
        player.jump_active,
        "Jump is restored at the released trench contact"
    );

    check(player_init(&player,
                      world,
                      config,
                      V3(4.25f, -.436f, -15.81f)),
          "Start at the bunker depression");
    for (int i = 0; i < 160; i++)
    {
        player_update(&player,
                      world,
                      config,
                      (MoveInput){.forward = 1,
                                  .yaw = -BF_PI / 2},
                      dt);
    }
    check(player.state == BRACED &&
              player.support.kind == SUPPORT_CONSTRAINED,
          "The bank and bunker arrest gravity together");
    player.state = RECOVERING;
    player.recovery_time = 0;
    config.recovery_timeout = .35f;
    for (int i = 0; i < 48; i++)
    {
        player_update(
            &player, world, config, (MoveInput){0}, dt
        );
    }
    check(player.state == BRACED && !player.grounded &&
              player.recovery_diagnosed,
          "A suspended recovery reaches its deadline and "
          "hands control to the brace");
    collision_destroy(world);
    scene_destroy(&scene);
}

static void optics (
    void
)
{
    CameraConfig config = camera_defaults();
    Camera finer, coarser;
    camera_init(&finer, config, V3(0, 1.64f, 0));
    coarser = finer;
    camera_look(&finer, config, 265, 91);
    check(
        finer.target_yaw > .79f &&
            finer.target_pitch < -.27f,
        "Mouse produces head control intentions in radians"
    );
    Rig rig = {.eye = V3(.02f, 1.63f, 0),
               .head = quat_angles(-.12f, -.16f, .04f)};
    for (int i = 0; i < 24; i++)
    {
        camera_update(&finer, config, &rig, 1.0f / 120);
    }
    camera_look(&coarser, config, 265, 91);
    for (int i = 0; i < 12; i++)
    {
        camera_update(&coarser, config, &rig, 1.0f / 60);
    }
    check(vlength(vsub(finer.current.eye,
                       coarser.current.eye)) < .001f &&
              fabsf(finer.current.yaw -
                    coarser.current.yaw) < .002f,
          "Head stabilisation agrees across equal elapsed "
          "time");
    check(vlength(vsub(finer.current.eye, rig.eye)) <
                  .001f &&
              fabsf(finer.current.yaw - finer.target_yaw) <
                  .01f &&
              fabsf(finer.current.pitch -
                    finer.target_pitch) < .003f &&
              fabsf(finer.current.roll - .04f) < .003f,
          "Camera follows independent look targets and "
          "retains physical head roll");
    rig.eye = V3(1.0f, 1.71f, 0);
    camera_update(&finer, config, &rig, 1.0f / 120);
    check(vlength(vsub(finer.current.eye, rig.eye)) <=
              config.max_head_lag + .001f,
          "Camera stabilisation cannot fall far behind the "
          "head");
    Mat4 attached =
        camera_attachment((CameraView){.eye = V3(2, 3, 4)},
                          V3(.4f, -.2f, -.5f));
    Vec3 point = mat_point(attached, V3(0, 0, 0));
    check(
        close_to(point.x, 2.4f) &&
            close_to(point.y, 2.8f) &&
            close_to(point.z, 3.5f),
        "Preserve the camera-relative attachment transform"
    );
}

typedef struct
{
    float low, high, slip, penetration;
    unsigned slides, samples, steps, shortest, longest;
} GaitResult;

static GaitResult measure_gait (
    Player *player,
    const CollisionWorld *world,
    MoveConfig config,
    bool run
)
{
    Camera camera;
    CameraConfig optics = camera_defaults();
    camera_init(&camera, optics, player->rig.eye);
    GaitResult result = {
        .low = 3, .high = 0, .shortest = 1000};
    int previous_cycle = -1;
    float previous = 0;
    for (int i = 0; i < 390; i++)
    {
        player_update(player,
                      world,
                      config,
                      (MoveInput){.forward = 1, .run = run},
                      1.0f / 120);
        camera_update(
            &camera, optics, &player->rig, 1.0f / 120
        );
        float height =
            camera.current.eye.y - player->feet.y;
        if (i > 80)
        {
            result.low = fminf(result.low, height);
            result.high = fmaxf(result.high, height);
            if (player->rig.phase < previous)
            {
                result.steps++;
                if (previous_cycle >= 0)
                {
                    unsigned interval =
                        (unsigned)(i - previous_cycle);
                    if (interval < result.shortest)
                    {
                        result.shortest = interval;
                    }
                    if (interval > result.longest)
                    {
                        result.longest = interval;
                    }
                }
                previous_cycle = i;
            }
            for (int f = 0; f < 2; f++)
            {
                const RigFoot *foot = &player->rig.foot[f];
                if (foot->touching && foot->planted)
                {
                    result.samples++;
                    result.slip += foot->slip;
                    result.slides += foot->slip > 2.6f;
                    result.penetration =
                        fmaxf(result.penetration,
                              -foot->separation);
                }
            }
        }
        previous = player->rig.phase;
    }
    return result;
}

static void articulated (
    void
)
{
    Scene scene = {0};
    check(
        mesh_plane(&scene.meshes[MESH_PLANE]) &&
            scene_add(&scene,
                      solid(MESH_PLANE,
                            V3(0, 0, 0),
                            V3(60, 1, 60))),
        "Construct the articulated controller test floor"
    );
    CollisionWorld *world = collision_create(&scene);
    MoveConfig config = movement_defaults();
    Player p;
    check(world &&
              player_init(&p, world, config, V3(0, 0, 0)) &&
              RIG_BODY_COUNT == 14 && p.rig.mass > 60 &&
              p.rig.mass < 95,
          "Construct all fourteen physical body segments");
    for (int i = 0; i < 150; i++)
    {
        player_update(
            &p, world, config, (MoveInput){0}, 1.0f / 120
        );
    }
    check(p.rig.foot[0].touching &&
              p.rig.foot[1].touching &&
              p.rig.joint_error < .00002f &&
              fabsf(p.rig.eye.y - 1.64f) < .024f,
          "Standing remains balanced with two feet and "
          "coherent joints");
    Vec3 start = p.rig.eye;
    for (int i = 0; i < 90; i++)
    {
        player_update(&p,
                      world,
                      config,
                      (MoveInput){.lean = -1},
                      1.0f / 120);
    }
    check(p.rig.eye.x < start.x - .076f &&
              fabsf(p.rig.body[PELVIS].joint.x) < .001f &&
              p.rig.foot[0].touching &&
              p.rig.foot[1].touching,
          "Lean moves the physical head while pelvis and "
          "feet stay supported");

    player_init(&p, world, config, V3(0, 0, 0));
    GaitResult walk =
        measure_gait(&p, world, config, false);
    player_init(&p, world, config, V3(0, 0, 0));
    GaitResult run = measure_gait(&p, world, config, true);
    printf("Measured gait camera walk=%.1f mm run=%.1f mm "
           "cycles=%u/%u stance_samples=%u/%u "
           "mean_slip=%.3f/%.3f m/s "
           "peak_penetration=%.3f/%.3f m\n",
           (walk.high - walk.low) * 1000,
           (run.high - run.low) * 1000,
           walk.steps,
           run.steps,
           walk.samples,
           run.samples,
           walk.slip / fmaxf(1, walk.samples),
           run.slip / fmaxf(1, run.samples),
           walk.penetration,
           run.penetration);
    check(run.steps > walk.steps && walk.samples > 60 &&
              run.samples > 55 &&
              run.high - run.low >
                  (walk.high - walk.low) * 1.3f &&
              walk.high - walk.low < .010f &&
              run.high - run.low < .016f,
          "Walking and running have distinct supported "
          "gaits and head motion");
    printf("Stride intervals walk=%u-%u ticks run=%u-%u "
           "ticks\n",
           walk.shortest,
           walk.longest,
           run.shortest,
           run.longest);
    check(walk.longest >= walk.shortest + 2 &&
              run.longest >= run.shortest + 2,
          "successive strides vary in duration without "
          "changing the simulation step");
    check(walk.penetration < .06f &&
              run.penetration < .078f &&
              walk.slip / fmaxf(1, walk.samples) < .90f &&
              run.slip / fmaxf(1, run.samples) < .60f,
          "Ground contacts stay bounded during walking and "
          "running");
    const RigBody *knee = &p.rig.body[LEFT_SHIN];
    Vec3 hinge = quat_error(knee->local, QUAT_IDENTITY);
    check(hinge.x >= -2.551f && hinge.x <= .036f &&
              fabsf(hinge.y) + fabsf(hinge.z) < .0001f &&
              p.rig.joint_error < .00002f,
          "Knee remains inside its hinge limits during a "
          "sprint");
    float before = p.velocity.z;
    player_update(&p,
                  world,
                  config,
                  (MoveInput){.forward = 1,
                              .yaw = BF_PI / 2,
                              .run = true},
                  1.0f / 120);
    check(before < -3.7f && p.velocity.z < -3.3f &&
              p.velocity.x > .02f && p.velocity.x < .15f,
          "A running quarter-turn preserves inertia on the "
          "first tick");
    collision_destroy(world);
    scene_destroy(&scene);
}

static void terrain_ik (
    void
)
{
    Scene scene = {0};
    Object ramp =
        solid(MESH_PLANE, V3(0, 0, 0), V3(22, 1, 22));
    ramp.model = mat_mul(mat_rotation(V3(1, 0, 0), .22f),
                         ramp.model);
    check(mesh_plane(&scene.meshes[MESH_PLANE]) &&
              scene_add(&scene, ramp),
          "Build a sloped surface for terrain IK");
    CollisionWorld *world = collision_create(&scene);
    Player p;
    MoveConfig config = movement_defaults();
    check(world &&
              player_init(&p, world, config, V3(0, 0, 0)),
          "Spawn the articulated character on the slope");
    float first = p.rig.foot[0].target.y;
    for (int i = 0; i < 150; i++)
    {
        player_update(&p,
                      world,
                      config,
                      (MoveInput){.forward = 1},
                      1.0f / 120);
    }
    check(p.rig.foot[0].target.y > first + .27f &&
              p.rig.foot[1].target.y > first + .27f &&
              fabsf(p.rig.foot[0].normal.z) > .15f &&
              fabsf(p.rig.foot[1].normal.z) > .15f,
          "Both leg targets rise and align their feet to "
          "the ramp");
    collision_destroy(world);
    scene_destroy(&scene);
}

static bool sack_seam (
    const Mesh *mesh
)
{
    unsigned rings = 0;
    for (size_t i = 0; i < mesh->vertex_count; i++)
    {
        const Vertex *start = &mesh->vertices[i];
        if (start->v != 0 || start->u <= 0 || start->u >= 1)
        {
            continue;
        }
        const Vertex *end = start;
        for (size_t j = i + 1; j < mesh->vertex_count; j++)
        {
            const Vertex *candidate = &mesh->vertices[j];
            if (candidate->u == start->u &&
                candidate->v == 1)
            {
                end = candidate;
                break;
            }
        }
        if (end == start ||
            !(vlength(vsub(end->position,
                           start->position)) < .0001f) ||
            !(vlength(vsub(end->normal, start->normal)) <
              .005f))
        {
            return false;
        }
        rings++;
    }
    return rings > 0;
}

static void display_geometry (
    void
)
{
    Scene scene = {0};
    check(scene_weathered(&scene),
          "Construct the weathered display meshes");
    check(sack_seam(&scene.meshes[MESH_SACK]) &&
              sack_seam(&scene.meshes[MESH_SACK_SLACK]) &&
              sack_seam(&scene.meshes[MESH_SACK_LOOSE]),
          "All sack profiles close smoothly across the UV "
          "seam");
    scene_destroy(&scene);
}

static void trench_display (
    void
)
{
    Scene scene = {0};
    check(scene_trench(&scene),
          "Build the trench and its visual terrain tiles");
    check(scene.objects[0].solid &&
              scene.objects[0].mesh == MESH_TERRAIN &&
              scene_render_mesh(&scene,
                                &scene.objects[0]) ==
                  MESH_TRENCH_DISPLAY,
          "The collision terrain retains its authored mesh "
          "and selects a display tile");
    float max_gap = 0;
    unsigned rings = 0, sticks = 0;
    bool physical = false, facing = true;
    for (float z = -15; z < 10; z += .41f)
    {
        float a =
            terrain_display_height(&scene, 8 - .0001f, z);
        float b =
            terrain_display_height(&scene, 8 + .0001f, z);
        max_gap = fmaxf(max_gap, fabsf(a - b));
    }
    check(max_gap < .002f,
          "Fine and coarse terrain samples meet across the "
          "tile edge");
    for (size_t i = 0; i < scene.count; i++)
    {
        const Object *object = &scene.objects[i];
        if (object->mesh < MESH_SCATTER)
        {
            continue;
        }
        physical |= object->solid;
        const Mesh *mesh = &scene.meshes[object->mesh];
        if (object->material == MAT_TIMBER)
        {
            sticks += mesh->index_count / 3;
        }
        if (object->material == MAT_STONE)
        {
            for (size_t j = 0; j < mesh->index_count;
                 j += 3)
            {
                Vec3 a = mesh->vertices[mesh->indices[j]]
                             .position;
                Vec3 b =
                    mesh->vertices[mesh->indices[j + 1]]
                        .position;
                Vec3 c =
                    mesh->vertices[mesh->indices[j + 2]]
                        .position;
                facing &=
                    vcross(vsub(b, a), vsub(c, a)).y > 0;
                rings++;
            }
        }
    }
    check(!physical && rings > 0 && sticks > 0,
          "Trench gravel and branches exist exclusively in "
          "visual batches");
    check(facing,
          "Gravel remains visible with back-face culling "
          "enabled");
    scene_destroy(&scene);
}

static void steep_contact (
    void
)
{
    Scene scene = {0};
    Object slope =
        solid(MESH_PLANE, V3(0, 0, 0), V3(12, 1, 10));
    slope.model =
        mat_mul(mat_rotation(V3(1, 0, 0), 1), slope.model);
    check(mesh_plane(&scene.meshes[MESH_PLANE]) &&
              scene_add(&scene,
                        solid(MESH_PLANE,
                              V3(0, 0, 0),
                              V3(12, 1, 12))) &&
              scene_add(&scene, slope),
          "Construct a steep face above a walkable floor");
    CollisionWorld *world = collision_create(&scene);
    MoveConfig config = movement_defaults();
    Player p;
    check(world &&
              player_init(&p, world, config, V3(0, 0, 1)),
          "Spawn below the steep face");
    p.feet = V3(0,
                tanf(1.f) * (.45f + config.radius) + .016f,
                -.45f);
    p.grounded = false;
    p.state = BRACED;
    p.support = (PlayerSupport){
        .kind = SUPPORT_BODY,
        .count = 1,
        .contacts = {{p.feet, V3(0, cosf(1), sinf(1)), 1}}};
    rig_init(&p.rig, world, (RigIntent){.support = p.feet});
    float start_y = p.feet.y, peak = start_y;
    for (int i = 0; i < 105; i++)
    {
        player_update(&p,
                      world,
                      config,
                      (MoveInput){.forward = 1,
                                  .right = .45f},
                      1.f / 120);
        peak = fmaxf(peak, p.feet.y);
    }
    printf("Steep face uphill gain=%.3f m, final height "
           "change=%.3f m\n",
           peak - start_y,
           p.feet.y - start_y);
    check(peak <= start_y + .012f &&
              p.feet.y < start_y - .25f,
          "Pressing uphill along a single steep face "
          "cannot generate lift");
    for (int i = 0; i < 105; i++)
    {
        player_update(&p,
                      world,
                      config,
                      (MoveInput){.forward = -1},
                      1.f / 120);
    }
    check(p.grounded && p.feet.z > .45f && p.feet.y < .03f,
          "The player slides down and walks away from "
          "steep contact");
    check(collision_capsule(world,
                            V3(0, .63f, -.4f),
                            V3(.38f, .63f, -.4f),
                            .08f,
                            .08f) &&
              !collision_capsule(world,
                                 V3(0, .08f, .60f),
                                 V3(.32f, .08f, .60f),
                                 .10f,
                                 .08f),
          "Limb capsules detect an oblique wall and admit "
          "floor contact");
    collision_destroy(world);
    scene_destroy(&scene);
}

static void prone_clearance (
    void
)
{
    Scene scene = {0};
    check(mesh_plane(&scene.meshes[MESH_PLANE]) &&
              mesh_cube(&scene.meshes[MESH_CUBE],
                        V3(1, 1, 1)) &&
              scene_add(&scene,
                        solid(MESH_PLANE,
                              V3(0, 0, 0),
                              V3(7, 1, 7))) &&
              scene_add(&scene,
                        solid(MESH_CUBE,
                              V3(0, .85f, -.4f),
                              V3(2, .30f, 2))) &&
              scene_add(&scene,
                        solid(MESH_CUBE,
                              V3(0, .5f, -1.15f),
                              V3(2, 1, .20f))),
          "Build a low passage with a dead end");
    CollisionWorld *world = collision_create(&scene);
    MoveConfig config = movement_defaults();
    Player p;
    check(world && player_init(
                       &p, world, config, V3(0, 0, 1.55f)
                   ),
          "Spawn outside the low passage");
    for (int i = 0; i < 510; i++)
    {
        player_update(&p,
                      world,
                      config,
                      (MoveInput){.prone = i == 0,
                                  .forward = i > 70},
                      1.f / 120);
    }
    float blocked_at = p.feet.z;
    const RigBody *head = &p.rig.body[HEAD];
    check(
        p.posture == LYING && vlength(p.velocity) < .10f &&
            !rig_low_blocked(&p.rig, world, p.feet, NULL) &&
            blocked_at < .3f && head->position.z > -1.0f,
        "The head stops at the dead end when overhead "
        "clearance prevents crouching"
    );
    for (int i = 0; i < 216; i++)
    {
        player_update(&p,
                      world,
                      config,
                      (MoveInput){.forward = -1},
                      1.f / 120);
    }
    check(p.posture == LYING && p.grounded &&
              p.feet.z > blocked_at + .9f,
          "The player can reverse out while prone");
    collision_destroy(world);
    scene_destroy(&scene);
}

static void gameplay_foundation (
    void
)
{
    Scene a = {0}, b = {0};
    check(scene_battlefield(&a) && scene_battlefield(&b),
          "Build the continuous battlefield twice");
    bool same = a.count == b.count;
    for (size_t i = 0; same && i < a.count; i++)
    {
        const Object *x = &a.objects[i], *y = &b.objects[i];
        same = x->mesh == y->mesh &&
               x->material == y->material &&
               x->solid == y->solid &&
               !memcmp(x->model.m,
                       y->model.m,
                       sizeof x->model.m) &&
               !memcmp(&x->colour,
                       &y->colour,
                       sizeof x->colour);
    }
    check(same,
          "Seeded battlefield placement is deterministic");
    scene_destroy(&b);
    CollisionWorld *world = collision_create(&a);
    check(world != NULL, "Index battlefield collision");
    RayHit south, north, depot, depot_wall;
    check(
        collision_ground(world, V3(-6, 0, 75), 3, &south) &&
            collision_ground(
                world, V3(-6, 0, -75), 3, &north
            ) &&
            close_to(
                vlength(vsub(south.point, north.point)), 150
            ) &&
            south.point.y < -1.5f && north.point.y < -1.5f,
        "Principal trench floors are exactly 150 metres "
        "apart"
    );
    check(collision_ground(world, V3(5, 1, 0), 2, &depot) &&
              close_to(depot.point.y, .35f) &&
              collision_ray(world,
                            V3(5, 1, -1),
                            V3(1, 0, 0),
                            7,
                            &depot_wall) &&
              depot_wall.point.x > 10,
          "Central depot has a raised floor and a solid "
          "exterior wall");
    MoveConfig config = movement_defaults();
    Player player;
    check(
        player_init(&player, world, config, a.spawn),
        "Spawn the articulated player at the south position"
    );
    bool stable = true;
    for (unsigned i = 0; i < 4500; i++)
    {
        player_update(&player,
                      world,
                      config,
                      (MoveInput){.forward = 1,
                                  .run = true},
                      1.f / 120);
        stable &= player.grounded && !player.blocked;
    }
    check(stable && player.feet.z < -74.4f &&
              player.feet.z > -76,
          "The continuous south ramp, yard and north ramp "
          "support a full-speed crossing");

    Player crater;
    Vec3 lip = V3(5, battlefield_height(5, 50), 50);
    check(player_init(&crater, world, config, lip),
          "Spawn at the shoulder of an intervening crater");
    float bottom = crater.feet.y;
    bool supported = true;
    for (unsigned i = 0; i < 900; i++)
    {
        player_update(&crater,
                      world,
                      config,
                      (MoveInput){.forward = 1},
                      1.f / 120);
        bottom = fminf(bottom, crater.feet.y);
        supported &= crater.grounded && !crater.blocked;
    }
    check(supported && lip.y - bottom > .7f &&
              crater.feet.y - bottom > .65f,
          "Walking enters and leaves the crater on "
          "continuous support");

    check(
        character_meshes(&a),
        "Build bind-space character meshes and shared prop"
    );
    size_t blended = 0;
    for (MeshKind k = MESH_CHARACTER; k < MESH_PROP_POLYMER;
         k++)
    {
        const Mesh *m = &a.meshes[k];
        for (size_t i = 0; i < m->vertex_count; i++)
        {
            SkinWeight w = m->skin[i];
            if (w.bone[0] >= CHARACTER_BONES ||
                w.bone[1] >= CHARACTER_BONES ||
                w.blend < 0 || w.blend > 1)
            {
                check(false,
                      "Skin weights normalise and "
                      "reference palette bones");
            }
            blended += w.bone[0] != w.bone[1] &&
                       w.blend > 0 && w.blend < 1;
        }
    }
    check(blended > 260,
          "Smooth weights span the elbow, knee, chest and "
          "neck rings");
    CameraView eye = {.eye = player.rig.eye,
                      .fov = camera_defaults().fov};
    CharacterPose pose = character_pose(
        &player.rig, &player, 1, eye, false, world
    );
    Vec3 bind[CHARACTER_BONES];
    character_bind(bind);
    check(vlength(
              vsub(mat_point(pose.bone[HEAD], bind[HEAD]),
                   player.rig.body[HEAD].joint)
          ) < .001f &&
              vlength(
                  vsub(mat_point(pose.bone[LEFT_SHIN],
                                 bind[LEFT_SHIN]),
                       player.rig.body[LEFT_SHIN].joint)
              ) < .001f,
          "World character skin maps bind joints to the "
          "physical rig");
    check(pose.grip_error[0] < .008f &&
              pose.grip_error[1] < .008f,
          "Both gloves meet their carried prop sockets");
    collision_destroy(world);
    scene_destroy(&a);
}

int main (
    void
)
{
    maths();
    geometry();
    tangent_space();
    physics();
    jump_physics();
    oblique_collision();
    slope_is_not_a_vault();
    vault_geometry();
    traversal_approaches();
    corner_recovery();
    vault_clearance();
    cancelled_trench_vault();
    optics();
    articulated();
    terrain_ik();
    display_geometry();
    trench_display();
    steep_contact();
    prone_clearance();
    gameplay_foundation();
    return EXIT_SUCCESS;
}

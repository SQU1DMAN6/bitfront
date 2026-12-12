#include "../../include/engine.h"
#include "../../include/battlefield.h"
#include "../../include/log.h"
#include "../../include/movement.h"
#include "../../include/platform.h"
#include "../../include/renderer.h"
#include "../../include/replay.h"
#include "rig_debug.h"

#include <math.h>
#include <stdio.h>
#include <sys/resource.h>

static const double STEP = 1.0 / 120.0;
static const double PRESENT_INTERVAL = 1.0 / 60.0;

typedef struct
{
    Camera camera;
    CameraConfig optics;
    MoveConfig motion;
    Player player;
    Rig previous_rig;
    Uint64 physics_total, physics_peak, physics_steps;
    unsigned rig_layers;
    bool cube, rig_view;
    double elapsed;
} Simulation;

static void update (
    Simulation *sim,
    const CollisionWorld *world,
    const Input *input,
    float dt
)
{
    sim->elapsed += dt;
    if (sim->cube)
    {
        return;
    }
    Camera *camera = &sim->camera;
    camera_free_look(camera,
                     sim->optics,
                     input_alt(input),
                     input->free_x,
                     input->free_y,
                     dt);
    Player *p = &sim->player;
    camera_look(
        camera, sim->optics, input->mouse_x, input->mouse_y
    );
    MoveInput controls = {
        .forward = (float)(input->held[SDL_SCANCODE_W] -
                           input->held[SDL_SCANCODE_S]),
        .right = (float)(input->held[SDL_SCANCODE_D] -
                         input->held[SDL_SCANCODE_A]),
        .yaw = camera->target_yaw,
        .pitch = camera->target_pitch,
        .lean = (float)(input->held[SDL_SCANCODE_E] -
                        input->held[SDL_SCANCODE_Q]),
        .run = input->held[SDL_SCANCODE_LSHIFT] ||
               input->held[SDL_SCANCODE_RSHIFT],
        .crouch = input->crouch,
        .prone = input->prone,
        .vault = input->vault,
        .jump = input->jump};
    sim->previous_rig = p->rig;
    Uint64 started = SDL_GetTicksNS();
    player_update(p, world, sim->motion, controls, dt);
    Uint64 elapsed = SDL_GetTicksNS() - started;
    sim->physics_total += elapsed;
    sim->physics_steps++;
    if (elapsed > sim->physics_peak)
    {
        sim->physics_peak = elapsed;
    }
    camera_update(camera, sim->optics, &p->rig, dt);
    if (input->query)
    {
        RayHit hit;
        CameraView view =
            camera_display(camera, camera->current, world);
        if (collision_ray(world,
                          view.eye,
                          camera_forward(view.yaw,
                                         view.pitch),
                          30,
                          &hit))
        {
            bf_log("interaction",
                   "Surface object=%zu distance=%.3f "
                   "point=(%.3f, %.3f, %.3f)",
                   hit.object,
                   hit.distance,
                   hit.point.x,
                   hit.point.y,
                   hit.point.z);
        }
        else
        {
            bf_log("interaction",
                   "No surface within 30 metres");
        }
    }
}

static bool capture (
    Renderer *renderer,
    const Simulation *sim,
    CameraView view,
    const char *directory,
    const char *name,
    unsigned frame
)
{
    char path[1024];
    int length = snprintf(
        path, sizeof(path), "%s/%s.png", directory, name
    );
    if (length < 0 || (size_t)length >= sizeof(path))
    {
        bf_log("error", "Screenshot path is too long");
        return false;
    }
    int width, height;
    renderer_size(renderer, &width, &height);
    const Player *p = &sim->player;
    bf_log("sample",
           "%s frame=%u size=%dx%d state=%s "
           "feet=%.5f,%.5f,%.5f eye=%.5f,%.5f,%.5f "
           "speed=%.5f velocity=%.5f,%.5f,%.5f yaw=%.5f "
           "pitch=%.5f roll=%.5f "
           "sway=%.5f,%.5f,%.5f blocked=%d t=%.5f debug=%d "
           "support=%s contacts=%zu load=%.1f",
           name,
           frame,
           width,
           height,
           sim->cube ? "cube"
                     : movement_state_name(p->state),
           p->feet.x,
           p->feet.y,
           p->feet.z,
           view.eye.x,
           view.eye.y,
           view.eye.z,
           hypotf(p->velocity.x, p->velocity.z),
           p->velocity.x,
           p->velocity.y,
           p->velocity.z,
           view.yaw,
           view.pitch,
           view.roll,
           view.attachment_offset.x,
           view.attachment_offset.y,
           view.attachment_offset.z,
           p->blocked,
           sim->elapsed,
           sim->rig_view,
           support_name(p->support.kind),
           p->support.count,
           p->support.normal_load);
    if (!sim->cube)
    {
        rig_debug_sample(&p->rig, name);
        bf_log("camera-sample",
               "%s character_yaw=%.5f character_pitch=%.5f "
               "alt=%d third=%d boom=%.4f",
               name,
               sim->camera.target_yaw,
               sim->camera.target_pitch,
               sim->camera.free_look,
               sim->camera.third_person,
               vlength(vsub(view.eye,
                            sim->camera.current.eye)));
    }
    return renderer_capture(renderer, path);
}

static bool loop (
    Platform *platform,
    Renderer *renderer,
    Scene *scene,
    Simulation *sim,
    CollisionWorld *world,
    Replay *replay,
    const char *directory
)
{
    Input input = {0};
    double accumulator = 0;
    Uint64 previous = SDL_GetTicksNS(), time_total = 0,
           worst = 0, steady_total = 0;
    const Uint64 budget = (Uint64)(PRESENT_INTERVAL * 1e9);
    unsigned rendered = 0, steady = 0, over_budget = 0;
    Uint64 simulation_total = 0;
    /* 0.1 ms bins, with a final overflow bin. */
    unsigned durations[2001] = {0};
    for (unsigned frame = 0;; frame++)
    {
        Uint64 start = SDL_GetTicksNS();
        char sample[64] = {0};
        if (replay != NULL && !replay_poll(replay,
                                           frame,
                                           platform->window,
                                           sample))
        {
            return false;
        }
        input_collect(&input,
                      platform->window,
                      replay != NULL);
        if (input.debug && !sim->cube)
        {
            sim->rig_view = !sim->rig_view;
            bf_log("rig",
                   "Debug view=%s layers=%#x",
                   sim->rig_view ? "on" : "off",
                   sim->rig_layers);
        }
        input.debug = false;
        if (input.camera_mode && !sim->cube)
        {
            sim->camera.third_person =
                !sim->camera.third_person;
            bf_log("camera",
                   "View=%s",
                   sim->camera.third_person ? "third"
                                            : "first");
        }
        input.camera_mode = false;
        if (input.render_view)
        {
            renderer_cycle_view(renderer);
            input.render_view = false;
        }
        if (input.render_ao)
        {
            renderer_toggle_ao(renderer);
            input.render_ao = false;
        }
        if (input.quit)
        {
            if (replay != NULL && !replay_finished(replay))
            {
                bf_log("error",
                       "Application quit before the replay "
                       "finished");
                return false;
            }
            break;
        }
        if (replay != NULL && replay_finished(replay))
        {
            bf_log("error",
                   "Replay finished without requesting "
                   "application shutdown");
            return false;
        }
        double seconds =
            replay != NULL
                ? PRESENT_INTERVAL
                : (double)(start - previous) * 1e-9;
        previous = start;
        accumulator += fmin(seconds, .125);
        Uint64 simulation_start = SDL_GetTicksNS();
        while (accumulator >= STEP)
        {
            update(sim, world, &input, (float)STEP);
            input_consume(&input);
            accumulator -= STEP;
        }
        Uint64 simulation_time =
            SDL_GetTicksNS() - simulation_start;
        float alpha = (float)(accumulator / STEP);
        CameraView view =
            camera_present(&sim->camera, alpha);
        if (!sim->cube)
        {
            view =
                camera_display(&sim->camera, view, world);
        }
        if (sim->cube)
        {
            float angle =
                (float)(sim->elapsed - STEP + accumulator);
            scene->objects[0].model =
                mat_mul(mat_rotation(V3(0, 1, 0),
                                     .5f + angle),
                        mat_rotation(vnormal(V3(1, 0, 1)),
                                     .32f + angle * .7f));
        }
        int width, height;
        if (!SDL_GetWindowSizeInPixels(platform->window,
                                       &width,
                                       &height))
        {
            bf_log("error",
                   "Querying window pixel size: %s",
                   SDL_GetError());
            return false;
        }
        if (width > 0 && height > 0)
        {
            if (!renderer_resize(renderer, width, height))
            {
                return false;
            }
            size_t objects = scene->count;
            CameraView display = view;
            if (sim->rig_view)
            {
                display = rig_debug_view(view,
                                         &sim->player.rig,
                                         world);
                if (!rig_debug_add(scene,
                                   &sim->previous_rig,
                                   &sim->player.rig,
                                   alpha,
                                   sim->rig_layers,
                                   &sim->player.support))
                {
                    bf_log("error",
                           "Building the rig debug view");
                    return false;
                }
            }
            CharacterPose pose;
            const CharacterPose *character = NULL;
            if (scene->meshes[MESH_UNIFORM].index_count &&
                !sim->rig_view)
            {
                bool first =
                    !sim->camera.third_person ||
                    vlength(vsub(display.eye,
                                 sim->camera.current.eye)) <
                        .42f;
                pose = character_pose(&sim->previous_rig,
                                      &sim->player,
                                      alpha,
                                      display,
                                      first,
                                      world);
                character = &pose;
            }
            bool drawn = renderer_draw(renderer,
                                       scene,
                                       display,
                                       (float)seconds,
                                       sim->cube,
                                       sim->rig_view,
                                       character);
            scene->count = objects;
            if (!drawn)
            {
                return false;
            }
            if (input.capture && sample[0] == '\0')
            {
                snprintf(
                    sample,
                    sizeof(sample),
                    "bitfront-%llu",
                    (unsigned long long)SDL_GetTicksNS()
                );
            }
            input.capture = false;
            if (sample[0] != '\0' && character)
            {
                bf_log("character-sample",
                       "%s view=%s left_socket_error=%.4f "
                       "right_socket_error=%.4f",
                       sample,
                       character->first_person ? "first"
                                               : "third",
                       character->grip_error[0],
                       character->grip_error[1]);
            }
            if (sample[0] != '\0' &&
                !capture(renderer,
                         sim,
                         view,
                         directory,
                         sample,
                         frame) &&
                replay != NULL)
            {
                return false;
            }
            if (!SDL_GL_SwapWindow(platform->window))
            {
                bf_log("error",
                       "OpenGL swap: %s",
                       SDL_GetError());
                return false;
            }
            Uint64 interval = SDL_GetTicksNS() - start;
            time_total += interval;
            if (interval > worst)
            {
                worst = interval;
            }
            if (rendered >= 4 && sample[0] == '\0')
            {
                steady++;
                steady_total += interval;
                simulation_total += simulation_time;
                over_budget += interval > budget;
                unsigned bin =
                    (unsigned)(interval / 100000);
                durations[bin < 2000 ? bin : 2000]++;
            }
            rendered++;
        }
        if (replay == NULL)
        {
            Uint64 spent = SDL_GetTicksNS() - start;
            if (spent < budget)
            {
                SDL_DelayPrecise(budget - spent);
            }
        }
    }
    if (rendered > 0)
    {
        bf_log("timing",
               "Frames=%u mean_ms=%.3f peak_ms=%.3f "
               "including captures and swap",
               rendered,
               (double)time_total / rendered * 1e-6,
               (double)worst * 1e-6);
    }
    if (sim->physics_steps)
    {
        bf_log("physics",
               "dt_ms=%.3f steps=%llu mean_step_ms=%.4f "
               "peak_step_ms=%.4f",
               STEP * 1000,
               (unsigned long long)sim->physics_steps,
               (double)sim->physics_total /
                   sim->physics_steps * 1e-6,
               (double)sim->physics_peak * 1e-6);
    }
    if (steady)
    {
        bf_log("timing",
               "Ordinary frames=%u mean_ms=%.3f "
               "over_16.67ms=%u cpu_simulation_ms=%.3f",
               steady,
               (double)steady_total / steady * 1e-6,
               over_budget,
               simulation_total * 1e-6 / steady);
    }
    if (steady)
    {
        unsigned samples = 0, p50 = 0, p95 = 0, p99 = 0;
        for (unsigned i = 0; i <= 2000; i++)
        {
            samples += durations[i];
            if (!p50 && samples >= (steady + 1) / 2)
            {
                p50 = i + 1;
            }
            if (!p95 && samples >= steady - steady / 20)
            {
                p95 = i + 1;
            }
            if (samples >= steady - steady / 100)
            {
                p99 = i + 1;
                break;
            }
        }
        bf_log("timing",
               "Throughput_fps=%.2f p50_ms<=%.1f "
               "p99_ms<=%.1f one_percent_low_estimate=%.2f "
               "p95_ms<=%.1f",
               steady * 1e9 / steady_total,
               p50 * .1,
               p99 * .1,
               10000.0 / p99,
               p95 * .1);
    }
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage) == 0)
    {
        bf_log("profile",
               "Peak process RSS KiB=%ld",
               usage.ru_maxrss);
    }
    renderer_profile(renderer);
    return true;
}

int engine_run (
    EngineOptions options
)
{
    Scene scene = {0};
    Platform platform = {0};
    Renderer *renderer = NULL;
    CollisionWorld *world = NULL;
    Replay *replay = NULL;
    int result = 1;
    Simulation sim = {.optics = camera_defaults(),
                      .motion = movement_defaults(),
                      .cube = options.cube,
                      .rig_layers = options.rig_layers
                                        ? options.rig_layers
                                        : DEBUG_ALL,
                      .rig_view = options.rig_layers &&
                                  !options.cube};
    if (options.sensitivity > 0)
    {
        sim.optics.sensitivity = options.sensitivity;
    }
    if (options.fov > 0)
    {
        sim.optics.fov = options.fov;
    }
    bf_log("engine",
           "FtR BitFront scene=%s simulation=120 Hz",
           options.weathered ? "weathered"
           : options.cube
               ? "cube"
               : (options.benchmark ? "benchmark"
                  : options.trench  ? "trench"
                                    : "battlefield"));
    if (options.replay_path != NULL)
    {
        replay = replay_open(options.replay_path);
        if (replay == NULL)
        {
            goto done;
        }
    }
    if (!platform_open(&platform,
                       options.cube,
                       replay != NULL))
    {
        goto done;
    }
    if (!(options.cube
              ? scene_cube(&scene)
              : (options.weathered ? scene_weathered(&scene)
                 : options.benchmark
                     ? scene_benchmark(&scene)
                 : options.trench
                     ? scene_trench(&scene)
                     : scene_battlefield(&scene))))
    {
        bf_log("error", "Creating scene geometry");
        goto done;
    }
    if (options.cube)
    {
        if (options.fov == 0)
        {
            sim.optics.fov = .90f;
        }
        camera_init(&sim.camera,
                    sim.optics,
                    V3(0, 0, 4.3f));
    }
    else
    {
        world = collision_create(&scene);
        if (world == NULL ||
            !player_init(&sim.player,
                         world,
                         sim.motion,
                         options.custom_start
                             ? options.start
                             : scene.spawn))
        {
            bf_log("error",
                   "Creating collision geometry or finding "
                   "spawn clearance");
            goto done;
        }
        camera_init(&sim.camera,
                    sim.optics,
                    sim.player.rig.eye);
        sim.previous_rig = sim.player.rig;
    }
    bool character =
        !options.cube &&
        (options.character > 0 ||
         (options.character == 0 && scene.battlefield));
    if (character && !character_meshes(&scene))
    {
        bf_log("error", "Creating character geometry");
        goto done;
    }
    bf_log("camera",
           "Vertical FOV=%.1f degrees initial_yaw=%.2f "
           "initial_pitch=%.2f",
           sim.optics.fov * 180 / BF_PI,
           sim.camera.current.yaw,
           sim.camera.current.pitch);
    renderer =
        renderer_create(&scene, world, options.render);
    if (renderer == NULL)
    {
        bf_log("error", "Creating the renderer");
        goto done;
    }
    if (loop(&platform,
             renderer,
             &scene,
             &sim,
             world,
             replay,
             options.capture_dir))
    {
        result = 0;
    }
done:
    renderer_destroy(renderer);
    collision_destroy(world);
    scene_destroy(&scene);
    platform_close(&platform);
    replay_close(replay);
    bf_log("shutdown",
           "Resources released status=%d",
           result);
    return result;
}

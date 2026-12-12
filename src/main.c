#include "../include/bf_math.h"
#include "../include/engine.h"
#include "core/rig_debug.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage (
    FILE *stream
)
{
    fputs(
        "Usage: bitfront [--scene "
        "battlefield|trench|cube|benchmark|weathered] "
        "[--fov "
        "DEGREES] [--sensitivity RADIANS_PER_PIXEL]\n"
        "                [--replay FILE --capture-dir "
        "DIRECTORY] [--start X,Y,Z]\n"
        "\nWASD move | Shift run | C crouch | Z prone | "
        "Space jump | V vault\n"
        "Mouse look | Alt free-look | F6 camera | Q/E lean "
        "| F query | F3 rig | "
        "F4 render view | F5 SSAO | F12 "
        "screenshot | Esc exit\n"
        "--debug-rig all or a list of "
        "bodies,joints,axes,colliders,com,contacts\n"
        "--view "
        "final|albedo|normals|roughness|metallic|depth|"
        "shadow|ao|indirect|detail\n"
        "--character on|off (default on in battlefield)\n"
        "--profile on|off|sync --ssao on|off --ao-radius M "
        "--ao-strength VALUE\n"
        "--indirect on|off --scatter on|off --anisotropy "
        "VALUE\n"
        "--camera-effects on|off --lens VALUE --vignette "
        "VALUE\n"
        "--grain VALUE --aberration VALUE --motion-blur "
        "VALUE\n"
        "--lighting overcast|sun --fog-density VALUE "
        "--fog-colour R,G,B\n"
        "--exposure VALUE --sun-intensity VALUE "
        "--ambient VALUE\n"
        "--sun-direction X,Y,Z --sun-colour R,G,B "
        "(linear)\n"
        "--shadow-size PIXELS --shadow-distance M "
        "--shadow-bias VALUE\n"
        "--map-albedo|--map-normal|--map-roughness|--map-"
        "metallic|--map-ao|--map-height FILE (metal "
        "preset)\n",
        stream
    );
}

static bool number (
    const char *value, float low, float high, float *result
)
{
    char *end;
    float read = strtof(value, &end);
    if (end == value || *end != '\0' || !isfinite(read) ||
        read < low || read > high)
    {
        return false;
    }
    *result = read;
    return true;
}

static bool vector_option (
    const char *value, Vec3 *v
)
{
    char extra;
    return sscanf(value,
                  "%f,%f,%f%c",
                  &v->x,
                  &v->y,
                  &v->z,
                  &extra) == 3 &&
           isfinite(v->x) && isfinite(v->y) &&
           isfinite(v->z);
}

static bool render_option (
    RenderConfig *r, const char *argument, const char *value
)
{
    const struct
    {
        const char *name;
        float *target, low, high;
    } ranges[] = {
        {"--fog-density", &r->fog_density, 0, .3f},
        {"--anisotropy", &r->anisotropy, 1, 16},
        {"--lens", &r->optics.lens, -.075f, .075f},
        {"--vignette", &r->optics.vignette, 0, .27f},
        {"--grain", &r->optics.grain, 0, .035f},
        {"--aberration", &r->optics.aberration, 0, .012f},
        {"--motion-blur", &r->optics.motion_blur, 0, 1},
        {"--ao-radius", &r->ao_radius, .05f, 3},
        {"--ao-strength", &r->ao_strength, 0, 2},
        {"--sun-intensity", &r->sun_intensity, 0, 20},
        {"--ambient", &r->ambient, 0, 3},
        {"--exposure", &r->exposure, .05f, 10},
        {"--shadow-distance", &r->shadow_distance, 5, 100},
        {"--shadow-bias", &r->shadow_bias, 0, .01f}};
    for (size_t i = 0;
         i < sizeof(ranges) / sizeof(ranges[0]);
         i++)
    {
        if (strcmp(argument, ranges[i].name) == 0)
        {
            return number(value,
                          ranges[i].low,
                          ranges[i].high,
                          ranges[i].target);
        }
    }
    if (strcmp(argument, "--lighting") == 0)
    {
        if (strcmp(value, "overcast") &&
            strcmp(value, "sun"))
        {
            return false;
        }
        renderer_lighting(r,
                          strcmp(value, "overcast") == 0);
        return true;
    }
    if (strcmp(argument, "--shadow-size") == 0)
    {
        float size;
        if (number(value, 128, 8192, &size) &&
            size == floorf(size))
        {
            r->shadow_size = (int)size;
            return true;
        }
        return false;
    }
    if (strcmp(argument, "--sun-direction") == 0 ||
        strcmp(argument, "--sun-colour") == 0 ||
        strcmp(argument, "--fog-colour") == 0)
    {
        Vec3 v;
        if (!vector_option(value, &v))
        {
            return false;
        }
        if (strcmp(argument, "--sun-direction") == 0)
        {
            if (vlength(v) < .001f || !isfinite(vlength(v)))
            {
                return false;
            }
            r->sun_direction = vnormal(v);
        }
        else
        {
            if (v.x < 0 || v.y < 0 || v.z < 0 || v.x > 4 ||
                v.y > 4 || v.z > 4)
            {
                return false;
            }
            if (strcmp(argument, "--fog-colour") == 0)
            {
                r->fog_colour = v;
            }
            else
            {
                r->sun_colour = v;
            }
        }
        return true;
    }
    if (strcmp(argument, "--profile") == 0)
    {
        r->wait_for_gpu = strcmp(value, "sync") == 0;
        if (r->wait_for_gpu)
        {
            r->profile = true;
            return true;
        }
    }
    if (strcmp(argument, "--ssao") == 0 ||
        strcmp(argument, "--indirect") == 0 ||
        strcmp(argument, "--scatter") == 0 ||
        strcmp(argument, "--camera-effects") == 0 ||
        strcmp(argument, "--profile") == 0)
    {
        if (strcmp(value, "on") != 0 &&
            strcmp(value, "off") != 0)
        {
            return false;
        }
        const struct
        {
            const char *flag;
            bool *setting;
        } toggles[] = {
            {"--ssao", &r->ao},
            {"--indirect", &r->indirect},
            {"--scatter", &r->scatter},
            {"--camera-effects", &r->optics.enabled},
            {"--profile", &r->profile}};
        for (size_t i = 0;
             i < sizeof toggles / sizeof *toggles;
             i++)
        {
            if (strcmp(argument, toggles[i].flag) == 0)
            {
                *toggles[i].setting =
                    strcmp(value, "on") == 0;
                return true;
            }
        }
        return false;
    }
    if (strcmp(argument, "--view") == 0)
    {
        for (int view = 0; view < VIEW_COUNT; view++)
        {
            if (strcmp(
                    value,
                    renderer_view_name((RenderView)view)
                ) == 0)
            {
                r->view = (RenderView)view;
                return true;
            }
        }
        return false;
    }
    const char *const maps[MAP_COUNT] = {"--map-albedo",
                                         "--map-normal",
                                         "--map-roughness",
                                         "--map-metallic",
                                         "--map-ao",
                                         "--map-height"};
    for (int i = 0; i < MAP_COUNT; i++)
    {
        if (strcmp(argument, maps[i]) == 0)
        {
            r->maps[i] = value;
            return true;
        }
    }
    return false;
}

int main (
    int argc, char **argv
)
{
    EngineOptions options = {.capture_dir = ".",
                             .render = renderer_defaults()};
    for (int i = 1; i < argc; i++)
    {
        const char *argument = argv[i];
        if (strcmp(argument, "--help") == 0)
        {
            usage(stdout);
            return 0;
        }
        if (i + 1 >= argc)
        {
            usage(stderr);
            return 2;
        }
        const char *value = argv[++i];
        if (strcmp(argument, "--scene") == 0 &&
            (strcmp(value, "battlefield") == 0 ||
             strcmp(value, "trench") == 0 ||
             strcmp(value, "cube") == 0 ||
             strcmp(value, "benchmark") == 0 ||
             strcmp(value, "weathered") == 0))
        {
            options.trench = strcmp(value, "trench") == 0;
            options.weathered =
                strcmp(value, "weathered") == 0;
            options.cube = strcmp(value, "cube") == 0;
            options.benchmark =
                strcmp(value, "benchmark") == 0;
        }
        else if (strcmp(argument, "--start") == 0 &&
                 vector_option(value, &options.start))
        {
            options.custom_start = true;
        }
        else if (strcmp(argument, "--fov") == 0)
        {
            char *end;
            float fov = strtof(value, &end);
            if (end == value || *end != '\0' ||
                !isfinite(fov) || fov < 40 || fov > 110)
            {
                fputs("Vertical field of view must be "
                      "between 40 and 110 degrees.\n",
                      stderr);
                return 2;
            }
            options.fov = fov * BF_PI / 180;
        }
        else if (strcmp(argument, "--sensitivity") == 0)
        {
            char *end;
            float sensitivity = strtof(value, &end);
            if (end == value || *end != '\0' ||
                !isfinite(sensitivity) ||
                sensitivity < .0001f || sensitivity > .05f)
            {
                fputs("Sensitivity must be between 0.0001 "
                      "and 0.05 radians per pixel.\n",
                      stderr);
                return 2;
            }
            options.sensitivity = sensitivity;
        }
        else if (strcmp(argument, "--debug-rig") == 0 &&
                 rig_debug_layers(value,
                                  &options.rig_layers))
        {
            continue;
        }
        else if (strcmp(argument, "--character") == 0 &&
                 (!strcmp(value, "on") ||
                  !strcmp(value, "off")))
        {
            options.character =
                !strcmp(value, "on") ? 1 : -1;
        }
        else if (strcmp(argument, "--replay") == 0)
        {
            options.replay_path = value;
        }
        else if (strcmp(argument, "--capture-dir") == 0)
        {
            options.capture_dir = value;
        }
        else if (!render_option(&options.render,
                                argument,
                                value))
        {
            usage(stderr);
            return 2;
        }
    }
    return engine_run(options);
}

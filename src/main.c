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
    fputs("Usage: bitfront [--scene trench|cube] [--fov "
          "DEGREES] [--sensitivity RADIANS_PER_PIXEL]\n"
          "                [--replay FILE --capture-dir "
          "DIRECTORY]\n"
          "\nWASD move | Shift run | C crouch | Z prone | "
          "Space jump | V vault\n"
          "Mouse look | Q/E lean | F query | F3 rig view | "
          "F12 "
          "screenshot | Esc exit\n"
          "--debug-rig all or a list of "
          "bodies,joints,axes,colliders,com,contacts\n",
          stream);
}

int main (
    int argc, char **argv
)
{
    EngineOptions options = {.capture_dir = "."};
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
            (strcmp(value, "trench") == 0 ||
             strcmp(value, "cube") == 0))
        {
            options.cube = strcmp(value, "cube") == 0;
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
        else if (strcmp(argument, "--replay") == 0)
        {
            options.replay_path = value;
        }
        else if (strcmp(argument, "--capture-dir") == 0)
        {
            options.capture_dir = value;
        }
        else
        {
            usage(stderr);
            return 2;
        }
    }
    return engine_run(options);
}

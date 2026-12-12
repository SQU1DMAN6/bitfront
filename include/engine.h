#ifndef BF_ENGINE_H
#define BF_ENGINE_H

#include "renderer.h"

typedef struct
{
    const char *replay_path, *capture_dir;
    float fov, sensitivity;
    unsigned rig_layers;
    int character; /* 0 follows the scene, 1 enables, -1
                      disables. */
    Vec3 start;
    bool cube, benchmark, weathered, trench, custom_start;
    RenderConfig render;
} EngineOptions;

int engine_run (EngineOptions options);

#endif

#ifndef BF_ENGINE_H
#define BF_ENGINE_H

#include "renderer.h"

typedef struct
{
    const char *replay_path, *capture_dir;
    float fov, sensitivity;
    unsigned rig_layers;
    Vec3 start;
    bool cube, benchmark, weathered, custom_start;
    RenderConfig render;
} EngineOptions;

int engine_run (EngineOptions options);

#endif

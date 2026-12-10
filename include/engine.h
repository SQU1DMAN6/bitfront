#ifndef BF_ENGINE_H
#define BF_ENGINE_H

#include <stdbool.h>

typedef struct
{
    const char *replay_path, *capture_dir;
    float fov, sensitivity;
    unsigned rig_layers;
    bool cube;
} EngineOptions;

int engine_run (EngineOptions options);

#endif

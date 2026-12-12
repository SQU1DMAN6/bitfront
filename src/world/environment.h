#ifndef BF_ENVIRONMENT_H
#define BF_ENVIRONMENT_H

#include "../../include/scene.h"

typedef float (*GroundHeight)(float x, float z);

bool environment_scatter (Scene *scene,
                          GroundHeight height);
bool environment_trench_scatter (Scene *scene);

#endif

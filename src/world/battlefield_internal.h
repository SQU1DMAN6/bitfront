#ifndef BF_BATTLEFIELD_INTERNAL_H
#define BF_BATTLEFIELD_INTERNAL_H
#include "../../include/scene.h"

float battlefield_centreline (float x, int side);
bool battlefield_piece (Scene *scene,
                        MeshKind mesh,
                        Material material,
                        Vec3 at,
                        Vec3 size,
                        float yaw,
                        Vec3 colour,
                        bool collision);
bool battlefield_structures (Scene *scene);
bool battlefield_scatter (Scene *scene);

#endif

#ifndef BF_TERRAIN_H
#define BF_TERRAIN_H

#include "../../include/scene.h"

/* These generate placement and appearance. Physics uses the
 * resulting mesh. */
float terrain_height (float x, float z);
float terrain_trench (float x, float z);
bool terrain_mesh (Mesh *mesh);
bool terrain_display_meshes (Scene *scene);
float terrain_display_height (const Scene *scene,
                              float x,
                              float z);

#endif

#ifndef BF_TERRAIN_H
#define BF_TERRAIN_H

#include "../../include/mesh.h"

/* These generate placement and appearance. Physics uses the
 * resulting mesh. */
float terrain_height (float x, float z);
float terrain_trench (float x, float z);
bool terrain_mesh (Mesh *mesh);

#endif

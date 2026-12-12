#ifndef BF_INDIRECT_H
#define BF_INDIRECT_H

#include "../../include/collision.h"

typedef struct
{
    unsigned texture;
    Vec3 origin, inverse_extent;
} IndirectField;

/* Static, deterministic sky visibility and nearby surface
 * return. The field borrows the existing solid BVH to bake.
 */
IndirectField indirect_create (const CollisionWorld *world,
                               bool battlefield);
void indirect_destroy (IndirectField *field);

#endif

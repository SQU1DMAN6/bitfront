#ifndef BF_MESH_H
#define BF_MESH_H

#include "bf_math.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct
{
    Vec3 position, normal;
    float u, v;
    Vec3 tint;
} Vertex;

typedef struct
{
    Vertex *vertices;
    uint32_t *indices;
    size_t vertex_count, index_count;
} Mesh;

typedef enum
{
    MESH_CUBE,
    MESH_PRISM,
    MESH_PLANE,
    MESH_BAG,
    MESH_TERRAIN,
    MESH_COUNT
} MeshKind;

/* Meshes own their arrays. Imported indices reference the
 * copied vertices. */
bool mesh_allocate (Mesh *mesh,
                    size_t vertex_count,
                    size_t index_count);
bool mesh_copy (Mesh *mesh,
                const Vertex *vertices,
                size_t vertex_count,
                const uint32_t *indices,
                size_t index_count);
void mesh_destroy (Mesh *mesh);
bool mesh_cube (Mesh *mesh, Vec3 size);
bool mesh_prism (Mesh *mesh);
bool mesh_plane (Mesh *mesh);
bool mesh_bag (Mesh *mesh);

/* Six unit-box faces in +X, -X, +Y, -Y, +Z, -Z order. */
void mesh_box_face (Mesh *mesh,
                    unsigned face,
                    Vec3 half,
                    Vec3 tint);

#endif

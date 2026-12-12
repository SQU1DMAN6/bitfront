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
    Vec3 tint; /* All-zero mesh tint selects uncoloured
                  vertices. */
    Vec3 tangent;
    float handedness;
} Vertex;

typedef struct
{
    uint8_t bone[2];
    float blend;
} SkinWeight;

typedef struct
{
    Vertex *vertices;
    SkinWeight *skin;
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
    MESH_WORN_BOX,
    MESH_SACK,
    MESH_SACK_SLACK,
    MESH_GRASS,
    MESH_WORN_STONE,
    MESH_WORN_METAL,
    MESH_SACK_LOOSE,
    MESH_BANK_DISPLAY,
    MESH_DISTANT_BANK = MESH_BANK_DISPLAY + 16,
    MESH_TRENCH_DISPLAY,
    MESH_SCATTER = MESH_TRENCH_DISPLAY + 25,
    MESH_SCATTER_END = MESH_SCATTER + 48,
    MESH_BATTLEFIELD_TILE = MESH_SCATTER_END,
    MESH_BATTLEFIELD_TILE_END = MESH_BATTLEFIELD_TILE + 91,
    MESH_TREE = MESH_BATTLEFIELD_TILE_END,
    MESH_CHARACTER,
    MESH_UNIFORM = MESH_CHARACTER,
    MESH_SLEEVES,
    MESH_WEBBING,
    MESH_BODY_KIT,
    MESH_FLESH,
    MESH_GLOVES,
    MESH_PATCH,
    MESH_PROP_POLYMER,
    MESH_PROP_METAL,
    MESH_COUNT
} MeshKind;

/* The grass index buffer is ordered in complete, spatially
 * distributed blades for screen-space detail selection. */
enum
{
    GRASS_BLADES = 24,
    SCATTER_BLADES = 7
};
#define SCATTER_TAPER .61f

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
bool mesh_tangents (const Mesh *mesh, Vertex *vertices);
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

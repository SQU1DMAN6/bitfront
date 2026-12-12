#ifndef BF_SCENE_H
#define BF_SCENE_H

#include "mesh.h"

typedef enum
{
    MAT_DIAGNOSTIC,
    MAT_EARTH,
    MAT_TIMBER,
    MAT_CANVAS,
    MAT_FOLIAGE,
    MAT_STONE,
    MAT_MUD,
    MAT_METAL,
    MAT_UNIFORM,
    MAT_WEBBING,
    MAT_POLYMER,
    MAT_SKIN,
    MAT_COATED_METAL,
    MAT_COUNT
} Material;

typedef struct
{
    Mat4 model;
    Vec3 colour;
    MeshKind mesh;
    Material material;
    bool solid;
} Object;

typedef struct
{
    Mesh meshes[MESH_COUNT];
    Object *objects;
    size_t count, capacity;
    Vec3 spawn;
    bool battlefield;
} Scene;

/* Constructors own CPU geometry until scene_destroy. */
bool scene_cube (Scene *scene);
bool scene_benchmark (Scene *scene);
bool scene_weathered (Scene *scene);
bool scene_detail_meshes (Scene *scene);
MeshKind scene_render_mesh (const Scene *scene,
                            const Object *object);
bool scene_trench (Scene *scene);
bool scene_add (Scene *scene, Object object);
void scene_destroy (Scene *scene);

#endif

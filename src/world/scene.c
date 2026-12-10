#include "../../include/scene.h"

#include <stdlib.h>

bool scene_add (
    Scene *scene, Object object
)
{
    if (scene->count == scene->capacity)
    {
        if (scene->capacity > SIZE_MAX / sizeof(Object) / 2)
        {
            return false;
        }
        size_t capacity =
            scene->capacity ? scene->capacity * 2 : 64;
        Object *objects =
            realloc(scene->objects,
                    capacity * sizeof(*objects));
        if (objects == NULL)
        {
            return false;
        }
        scene->objects = objects;
        scene->capacity = capacity;
    }
    scene->objects[scene->count++] = object;
    return true;
}

bool scene_cube (
    Scene *scene
)
{
    static const Vec3 colours[] = {{.15f, .68f, .75f},
                                   {.21f, .38f, .78f},
                                   {.95f, .70f, .24f},
                                   {.58f, .30f, .71f},
                                   {.88f, .34f, .23f},
                                   {.30f, .67f, .45f}};
    if (!mesh_cube(&scene->meshes[MESH_CUBE],
                   V3(1.75f, 1.75f, 1.75f)))
    {
        return false;
    }
    for (unsigned face = 0; face < 6; face++)
    {
        mesh_box_face(&scene->meshes[MESH_CUBE],
                      face,
                      V3(.875f, .875f, .875f),
                      colours[face]);
    }
    return scene_add(scene,
                     (Object){mat_identity(),
                              V3(1, 1, 1),
                              MESH_CUBE,
                              MAT_DIAGNOSTIC,
                              false});
}

void scene_destroy (
    Scene *scene
)
{
    for (size_t i = 0; i < MESH_COUNT; i++)
    {
        mesh_destroy(&scene->meshes[i]);
    }
    free(scene->objects);
    *scene = (Scene){0};
}

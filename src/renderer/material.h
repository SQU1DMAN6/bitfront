#ifndef BF_MATERIAL_H
#define BF_MATERIAL_H

#include "../../include/renderer.h"

typedef struct
{
    float roughness, metallic, ao, relief;
} Surface;

typedef struct
{
    unsigned texture;
    const char *path;
    bool srgb;
} CachedTexture;

typedef struct
{
    CachedTexture cache[MAP_COUNT];
    unsigned maps[MAP_COUNT], normal;
    size_t count, bytes;
} MaterialTextures;

const Surface *material_presets (void);
bool material_maps_create (MaterialTextures *textures,
                           const RenderConfig *config);
void material_maps_destroy (MaterialTextures *textures);

#endif

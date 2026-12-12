#define GL_GLEXT_PROTOTYPES
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include "../../include/log.h"
#include "indirect.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>

enum
{
    SIDE = 49,
    LEVELS = 13,
    RAYS = 16
};

IndirectField indirect_create (
    const CollisionWorld *world, bool battlefield
)
{
    if (world == NULL)
    {
        return (IndirectField){0};
    }
    const float step = battlefield ? 2 : .85f, level = .56f,
                radius = 5.5f;
    const Vec3 first = battlefield
                           ? V3(-56, -2.9f, -104)
                           : V3(-20.4f, -2.9f, -20.4f);
    const int width = battlefield ? 57 : SIDE,
              depth = battlefield ? 105 : SIDE;
    const int levels = battlefield ? 17 : LEVELS;
    const size_t bytes = (size_t)width * depth * levels * 2;
    uint8_t *values = malloc(bytes);
    if (values == NULL)
    {
        return (IndirectField){0};
    }
    Uint64 started = SDL_GetTicksNS();
    Vec3 directions[RAYS];
    float weights[RAYS];
    float total = 0;
    for (int i = 0; i < RAYS; i++)
    {
        float azimuth = i * 2.39996323f,
              elevation = (i + .6f) / RAYS;
        float horizon = sqrtf(1 - elevation * elevation);
        directions[i] = V3(horizon * cosf(azimuth),
                           elevation,
                           horizon * sinf(azimuth));
        weights[i] = .46f + elevation;
        total += weights[i];
    }
    size_t at = 0;
    for (int z = 0; z < depth; z++)
    {
        for (int y = 0; y < levels; y++)
        {
            for (int x = 0; x < width; x++)
            {
                Vec3 p =
                    vadd(first,
                         V3(x * step, y * level, z * step));
                float covered = 0;
                for (int ray = 0; ray < RAYS; ray++)
                {
                    RayHit hit;
                    if (collision_ray(world,
                                      p,
                                      directions[ray],
                                      radius,
                                      &hit))
                    {
                        covered +=
                            weights[ray] *
                            clampf((radius - hit.distance) /
                                       (radius - 1.4f),
                                   0,
                                   1);
                    }
                }
                RayHit below;
                float ground =
                    collision_ground(world, p, 3.4f, &below)
                        ? clampf(1 - below.distance / 3.4f,
                                 0,
                                 1)
                        : 0;
                values[at++] =
                    (uint8_t)(255.f * clampf(1 - covered /
                                                     total,
                                             0,
                                             1) +
                              .5f);
                values[at++] =
                    (uint8_t)(255.f * ground + .5f);
            }
        }
    }
    IndirectField field = {
        .origin =
            vsub(first,
                 V3(step * .5f, level * .5f, step * .5f)),
        .inverse_extent = V3(1 / (width * step),
                             1 / (levels * level),
                             1 / (depth * step))};
    glGenTextures(1, &field.texture);
    glBindTexture(GL_TEXTURE_3D, field.texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage3D(GL_TEXTURE_3D,
                 0,
                 GL_RG8,
                 width,
                 levels,
                 depth,
                 0,
                 GL_RG,
                 GL_UNSIGNED_BYTE,
                 values);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    free(values);
    glTexParameteri(GL_TEXTURE_3D,
                    GL_TEXTURE_MIN_FILTER,
                    GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D,
                    GL_TEXTURE_MAG_FILTER,
                    GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D,
                    GL_TEXTURE_WRAP_S,
                    GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D,
                    GL_TEXTURE_WRAP_T,
                    GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D,
                    GL_TEXTURE_WRAP_R,
                    GL_CLAMP_TO_EDGE);
    if (glGetError() != GL_NO_ERROR)
    {
        indirect_destroy(&field);
    }
    else
    {
        bf_log("resource",
               "Indirect field %dx%dx%d "
               "estimated_bytes=%zu bake_ms=%.3f",
               width,
               levels,
               depth,
               bytes,
               (SDL_GetTicksNS() - started) * 1e-6);
    }
    return field;
}

void indirect_destroy (
    IndirectField *field
)
{
    glDeleteTextures(1, &field->texture);
    *field = (IndirectField){0};
}

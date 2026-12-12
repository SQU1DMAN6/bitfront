#define GL_GLEXT_PROTOTYPES
#include <SDL3/SDL_opengl.h>

#include "../../include/bf_math.h"
#include "../../include/log.h"
#include "material_texture.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>

enum
{
    SIDE = 1024,
    LAYERS = 5,
    CHANNELS = 2
};

static float cell (
    unsigned x, unsigned y, unsigned seed
)
{
    uint32_t n = x * UINT32_C(171137) ^
                 y * UINT32_C(6384293) ^
                 seed * UINT32_C(1854899);
    n ^= n >> 16;
    n *= UINT32_C(0x7feb352d);
    n ^= n >> 15;
    n *= UINT32_C(0x846ca68b);
    n ^= n >> 16;
    return (float)(n >> 8) / 16777216.0f;
}

static float tile (
    float u,
    float v,
    unsigned rows,
    unsigned columns,
    unsigned seed
)
{
    float x = u * columns, y = v * rows;
    unsigned a = (unsigned)x, b = (unsigned)y;
    float dx = x - a, dy = y - b;
    dx = dx * dx * (3 - 2 * dx);
    dy = dy * dy * (3 - 2 * dy);
    unsigned x0 = a % columns, x1 = (a + 1) % columns;
    unsigned y0 = b % rows, y1 = (b + 1) % rows;
    return mixf(
        mixf(cell(x0, y0, seed), cell(x1, y0, seed), dx),
        mixf(cell(x0, y1, seed), cell(x1, y1, seed), dx),
        dy
    );
}

static void texel (
    unsigned layer, unsigned x, unsigned y, uint8_t *pixel
)
{
    float u = (float)x / SIDE, v = (float)y / SIDE;
    float lo = tile(u, v, 8, 8, layer);
    float mid = tile(u, v, 41, 41, layer + 11);
    float fine = tile(u, v, 157, 157, layer + 21);
    float fleck = cell(x, y, layer + 6);
    float albedo, relief;
    switch (layer)
    {
    case 0: /* Earth, compact soil and small mineral
               inclusions. */
        relief = .15f * lo + .31f * mid + .42f * fine +
                 .12f * fleck;
        albedo = .42f * lo + .39f * mid + .16f * fine +
                 .03f * fleck;
        break;
    case 1: /* Longer cells follow the grain, fine fibres
               fill the pores. */
    {
        float fibre = tile(u, v, 6, 110, 73);
        float annual =
            sinf(2 * BF_PI *
                 (24 * u + .43f * tile(u, v, 4, 12, 35)));
        relief = .54f * fibre + .26f * fine + .20f * lo;
        albedo = .42f * fibre + .23f * lo + .22f * fine +
                 .13f * (.5f + .5f * annual);
        break;
    }
    case 2: /* Periodic alternating warp and weft for coarse
               fabric. */
    {
        float warp =
                  sinf(2 * BF_PI * (96 * u + .10f * mid)),
              weft =
                  sinf(2 * BF_PI * (96 * v - .13f * mid));
        float weave = .5f + .25f * (warp + weft) *
                                (.55f + .45f * warp * weft);
        relief = .70f * weave + .30f * fine;
        albedo = .22f * lo + .32f * mid + .46f * relief;
        break;
    }
    case 3: /* Foliage tint variation. */
        relief = .38f * mid + .62f * fine;
        albedo = .52f * lo + .28f * mid + .20f * fine;
        break;
    default: /* Rough stone. */
        relief = .37f * mid + .43f * fine + .20f * fleck;
        albedo = .40f * lo + .42f * relief + .18f * fleck;
        break;
    }
    pixel[0] = (uint8_t)(clampf(albedo, 0, 1) * 255 + .5f);
    pixel[1] = (uint8_t)(clampf(relief, 0, 1) * 255 + .5f);
}

unsigned material_texture_create (
    void
)
{
    uint8_t *pixels =
        malloc((size_t)SIDE * SIDE * CHANNELS);
    if (pixels == NULL)
    {
        bf_log("error", "Material texture allocation");
        return 0;
    }
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
    glTexImage3D(GL_TEXTURE_2D_ARRAY,
                 0,
                 GL_RG8,
                 SIDE,
                 SIDE,
                 LAYERS,
                 0,
                 GL_RG,
                 GL_UNSIGNED_BYTE,
                 NULL);
    for (unsigned layer = 0; layer < LAYERS; layer++)
    {
        for (unsigned y = 0; y < SIDE; y++)
        {
            for (unsigned x = 0; x < SIDE; x++)
            {
                texel(layer,
                      x,
                      y,
                      pixels + ((size_t)y * SIDE + x) *
                                   CHANNELS);
            }
        }
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY,
                        0,
                        0,
                        0,
                        (GLint)layer,
                        SIDE,
                        SIDE,
                        1,
                        GL_RG,
                        GL_UNSIGNED_BYTE,
                        pixels);
    }
    free(pixels);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,
                    GL_TEXTURE_MIN_FILTER,
                    GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,
                    GL_TEXTURE_MAG_FILTER,
                    GL_LINEAR);
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    GLenum error = glGetError();
    if (error != GL_NO_ERROR)
    {
        bf_log("error",
               "Material texture upload: OpenGL error %#x",
               error);
        glDeleteTextures(1, &texture);
        return 0;
    }
    bf_log("resource",
           "Material textures %dx%d layers=%d "
           "channels=colour,relief mipmaps=on",
           SIDE,
           SIDE,
           LAYERS);
    return texture;
}

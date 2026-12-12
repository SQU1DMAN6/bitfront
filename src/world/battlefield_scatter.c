#include "../../include/battlefield.h"
#include "battlefield_internal.h"

#include <math.h>

static float random_value (
    uint32_t *seed
)
{
    *seed = *seed * 1664525u + 1013904223u;
    return (*seed >> 8) * (1.f / 16777216.f);
}

static bool crown (
    Mesh *m
)
{
    enum
    {
        SIDES = 16,
        LEVELS = 10
    };
    if (!mesh_allocate(m,
                       SIDES * LEVELS,
                       6 * SIDES * (LEVELS - 1)))
    {
        return false;
    }
    const float heights[] = {.11f,
                             .17f,
                             .26f,
                             .36f,
                             .42f,
                             .51f,
                             .59f,
                             .70f,
                             .81f,
                             1};
    const float widths[] = {.08f,
                            .53f,
                            .36f,
                            .46f,
                            .27f,
                            .33f,
                            .18f,
                            .20f,
                            .11f,
                            .009f};
    size_t index = 0;
    for (int row = 0; row < LEVELS; row++)
    {
        for (int side = 0; side < SIDES; side++)
        {
            int at = row * SIDES + side;
            float a = side * 2.f * BF_PI / SIDES;
            float r = widths[row] *
                      (.78f + .29f * sinf(side * 53.f +
                                          row * 2.1f));
            float t = .72f + .24f * row / (LEVELS - 1) +
                      .08f * cosf(side * 2.45f);
            m->vertices[at] = (Vertex){
                .position =
                    V3(r * cosf(a),
                       heights[row] +
                           (.036f - .0039f * row) *
                               sinf(side * 13.f + row),
                       r * sinf(a) +
                           .056f * sinf(row * .82f)),
                .normal =
                    vnormal(V3(cosf(a), .32f, sinf(a))),
                .u = side / (float)SIDES,
                .v = heights[row],
                .tint = V3(t, t, t)};
            if (row + 1 < LEVELS)
            {
                unsigned next =
                    row * SIDES + (side + 1) % SIDES;
                const unsigned face[] = {at,
                                         at + SIDES,
                                         next,
                                         next,
                                         at + SIDES,
                                         next + SIDES};
                for (unsigned i = 0;
                     i < sizeof face / sizeof *face;
                     i++)
                {
                    m->indices[index++] = face[i];
                }
            }
        }
    }
    return true;
}

bool battlefield_scatter (
    Scene *s
)
{
    uint32_t seed = 0x192c7eab;
    if (!crown(&s->meshes[MESH_TREE]))
    {
        return false;
    }
    for (int i = 0; i < 1900; i++)
    {
        float x = -55 + 110 * random_value(&seed),
              z = -103 + 206 * random_value(&seed);
        float variant = random_value(&seed),
              yaw = 2 * BF_PI * random_value(&seed);
        float y = battlefield_height(x, z);
        bool route = fabsf(x + 6) < 2.1f;
        bool buildings =
            (fabsf(z) < 14 && fabsf(x) < 18) ||
            (fabsf(x - 10) < 3.5f &&
             fabsf(z - 43) < 3.6f) ||
            (fabsf(x + 18) < 3.5f && fabsf(z + 36) < 3.6f);
        if (buildings || route || y < -.8f)
        {
            continue;
        }
        if (fabsf(x) > 26 && variant > .91f &&
            sinf(z * .12f + x * .13f) * cosf(x * .19f) >
                -.25f)
        {
            float h = 4.5f + 4.4f * random_value(&seed);
            if (!battlefield_piece(s,
                                   MESH_CUBE,
                                   MAT_TIMBER,
                                   V3(x, y + h * .26f, z),
                                   V3(.22f, h * .55f, .22f),
                                   yaw,
                                   V3(.36f, .30f, .25f),
                                   true) ||
                !battlefield_piece(
                    s,
                    MESH_TREE,
                    MAT_FOLIAGE,
                    V3(x, y + .35f, z),
                    V3(h * .45f, h, h * .44f),
                    yaw,
                    V3(.31f, .37f, .22f),
                    false
                ))
            {
                return false;
            }
        }
        else if (variant < .89f)
        {
            float scale = .28f + variant * .66f;
            Vec3 colour = vmix(V3(.46f, .46f, .26f),
                               V3(.57f, .56f, .33f),
                               variant);
            if (!battlefield_piece(
                    s,
                    MESH_GRASS,
                    MAT_FOLIAGE,
                    V3(x, y - .04f, z),
                    V3(scale, .35f * scale, scale),
                    yaw,
                    colour,
                    false
                ))
            {
                return false;
            }
        }
        else if (!battlefield_piece(s,
                                    MESH_WORN_STONE,
                                    MAT_STONE,
                                    V3(x, y - .09f, z),
                                    V3(.43f, .26f, .39f),
                                    yaw,
                                    V3(.48f, .46f, .41f),
                                    false))
        {
            return false;
        }
    }
    return true;
}

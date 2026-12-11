#include "terrain.h"

#include <math.h>

typedef struct
{
    float ax, az, bx, bz;
    float width_a, width_b, depth_a, depth_b;
} Cut;

/* A connected fictional test layout in metres, with a
 * graded eastern exit. */
static const Cut cuts[] = {
    {0, 16, 0, -3, 1.25f, 1.40f, 1.90f, 2.05f},
    {0, -3, 2.3f, -9, 1.40f, 1.0f, 2.05f, 2.3f},
    {2.3f, -9, 2.3f, -22, 1.0f, 1.35f, 2.3f, 1.55f},
    {0, -2, -13, -2, 1.40f, 1.45f, 2.05f, 1.75f},
    {-13, -2, -16, -10, 1.45f, 1.08f, 1.75f, 1.40f},
    {0, -2, 6, -2, 1.40f, 1.55f, 2.05f, 1.8f},
    {6, -2, 15, -2, 1.55f, 1.7f, 1.8f, 0}};

static float smooth (
    float t
)
{
    t = clampf(t, 0, 1);
    return t * t * (3 - 2 * t);
}

static float crater (
    float x,
    float z,
    float cx,
    float cz,
    float radius,
    float depth
)
{
    float distance = hypotf(x - cx, z - cz) / radius;
    return -depth * (1 - smooth(distance)) +
           .22f * expf(-45 * (distance - .92f) *
                       (distance - .92f));
}

static void profile (
    float x, float z, float *depth, float *bank
)
{
    *depth = 0;
    *bank = 0;
    for (size_t i = 0; i < sizeof(cuts) / sizeof(cuts[0]);
         i++)
    {
        Cut cut = cuts[i];
        float dx = cut.bx - cut.ax, dz = cut.bz - cut.az;
        float t =
            clampf(((x - cut.ax) * dx + (z - cut.az) * dz) /
                       (dx * dx + dz * dz),
                   0,
                   1);
        float d = hypotf(x - cut.ax - t * dx,
                         z - cut.az - t * dz);
        float width = mixf(cut.width_a, cut.width_b, t);
        float centre = mixf(cut.depth_a, cut.depth_b, t);
        *depth =
            fmaxf(*depth,
                  centre *
                      (1 - smooth((d - width) / .85f)));
        float shoulder = d - width - 1.14f;
        *bank =
            fmaxf(*bank,
                  .24f * expf(-shoulder * shoulder * 5) *
                      clampf(centre, 0, 1));
    }
}

float terrain_trench (
    float x, float z
)
{
    float depth, bank;
    profile(x, z, &depth, &bank);
    return depth;
}

float terrain_height (
    float x, float z
)
{
    float depth, bank;
    profile(x, z, &depth, &bank);
    float roughness = 1 - .85f * clampf(depth, 0, 1);
    float land = .31f * sinf(x * .16f + z * .06f) +
                 .24f * cosf(z * .21f - x * .08f);
    land += roughness * (.12f * sinf(x * .7f - z * .52f) +
                         .07f * cosf(z * 1.3f + x * .8f));
    land += crater(x, z, 20, -8, 3.2f, 1.30f) +
            crater(x, z, -8, 10, 2.9f, 1.10f);
    land += crater(x, z, 8, -19, 2.2f, .72f);
    float ridge = fmaxf(fabsf(x + 1.6f * sinf(z * .13f)),
                        fabsf(z + 1.8f * cosf(x * .14f)));
    float edge = smooth((ridge - 32) / 8);
    float crest = 7.0f + 1.2f * sinf(x * .21f + z * .18f);
    return land - depth + bank * (1 - clampf(depth, 0, 1)) +
           edge * crest;
}

bool terrain_mesh (
    Mesh *mesh
)
{
    enum
    {
        SIDE = 251
    };
    const float size = 80, step = size / (SIDE - 1);
    if (!mesh_allocate(mesh,
                       SIDE * SIDE,
                       6 * (SIDE - 1) * (SIDE - 1)))
    {
        return false;
    }
    for (unsigned row = 0; row < SIDE; row++)
    {
        for (unsigned column = 0; column < SIDE; column++)
        {
            float x = column * step - size * .5f,
                  z = row * step - size * .5f;
            float y = terrain_height(x, z);
            Vec3 normal = vnormal(
                V3(terrain_height(x - step, z) -
                       terrain_height(x + step, z),
                   2 * step,
                   terrain_height(x, z - step) -
                       terrain_height(x, z + step))
            );
            float depth = terrain_trench(x, z);
            float green = 1 - clampf(depth, 0, 1);
            green *= .53f +
                     .28f * sinf(x * .28f + z * .17f) +
                     .19f * cosf(z * .62f - x * .14f);
            Vec3 tint = vmix(V3(.42f, .31f, .22f),
                             V3(.36f, .43f, .25f),
                             green);
            mesh->vertices[row * SIDE + column] =
                (Vertex){.position = V3(x, y, z),
                         .normal = normal,
                         .u = x,
                         .v = z,
                         .tint = tint};
        }
    }
    size_t index = 0;
    for (unsigned row = 0; row < SIDE - 1; row++)
    {
        for (unsigned column = 0; column < SIDE - 1;
             column++)
        {
            uint32_t a = row * SIDE + column, b = a + 1,
                     c = a + SIDE, d = c + 1;
            mesh->indices[index++] = a;
            mesh->indices[index++] = c;
            mesh->indices[index++] = b;
            mesh->indices[index++] = b;
            mesh->indices[index++] = c;
            mesh->indices[index++] = d;
        }
    }
    return true;
}

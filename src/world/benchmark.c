#include "environment.h"
#include <math.h>

static bool place (
    Scene *s,
    MeshKind mesh,
    Material material,
    Vec3 point,
    Vec3 size,
    Vec3 colour,
    float yaw
)
{
    return scene_add(
        s,
        (Object){
            mat_mul(mat_translate(point),
                    mat_mul(mat_rotation(V3(0, 1, 0), yaw),
                            mat_scale(size))),
            colour,
            mesh,
            material,
            true}
    );
}

bool scene_benchmark (
    Scene *s
)
{
    s->spawn = V3(0, 0, 5.f);
    if (!mesh_cube(&s->meshes[MESH_CUBE], V3(1, 1, 1)) ||
        !mesh_plane(&s->meshes[MESH_PLANE]) ||
        !mesh_bag(&s->meshes[MESH_BAG]))
    {
        return false;
    }
    if (!place(s,
               MESH_PLANE,
               MAT_MUD,
               V3(0, 0, -2),
               V3(26, 1, 25),
               V3(.38f, .30f, .23f),
               0) ||
        !place(s,
               MESH_CUBE,
               MAT_STONE,
               V3(0, .14f, -.65f),
               V3(6.6f, .28f, 2.2f),
               V3(.57f, .57f, .53f),
               0) ||
        !place(s,
               MESH_CUBE,
               MAT_STONE,
               V3(2.15f, .93f, -.65f),
               V3(1.2f, 1.30f, 1.10f),
               V3(.64f, .63f, .59f),
               .27f) ||
        !place(s,
               MESH_CUBE,
               MAT_METAL,
               V3(.40f, .71f, -.42f),
               V3(1.20f, .84f, .86f),
               V3(.73f, .76f, .80f),
               .36f) ||
        !place(s,
               MESH_CUBE,
               MAT_TIMBER,
               V3(-2.12f, .76f, -.62f),
               V3(1.24f, .94f, .91f),
               V3(.55f, .37f, .22f),
               -.28f))
    {
        return false;
    }
    for (int i = 0; i < 4; i++)
    {
        if (!place(s,
                   MESH_CUBE,
                   MAT_TIMBER,
                   V3(-2.6f + i * .31f, 1.25f, -.66f),
                   V3(.25f, .08f, .94f),
                   V3(.64f, .45f, .29f),
                   -.28f) ||
            !place(s,
                   MESH_BAG,
                   MAT_CANVAS,
                   V3(-3.27f + i * .49f, .20f, 1.30f),
                   V3(.70f, .44f, .62f),
                   V3(.52f, .50f, .34f),
                   i * .033f) ||
            !place(s,
                   MESH_BAG,
                   MAT_CANVAS,
                   V3(-3.27f + i * .49f, .51f, 1.24f),
                   V3(.65f, .41f, .63f),
                   V3(.48f, .47f, .33f),
                   -.04f))
        {
            return false;
        }
    }
    if (!place(s,
               MESH_CUBE,
               MAT_METAL,
               V3(.40f, 1.15f, -.42f),
               V3(1.25f, .075f, .89f),
               V3(.78f, .80f, .82f),
               .36f) ||
        !place(s,
               MESH_CUBE,
               MAT_METAL,
               V3(.41f, .79f, .034f),
               V3(.43f, .14f, .054f),
               V3(.51f, .54f, .56f),
               .36f))
    {
        return false;
    }
    return place(s,
                 MESH_CUBE,
                 MAT_TIMBER,
                 V3(-3.7f, 1.35f, -2.4f),
                 V3(.22f, 2.7f, .24f),
                 V3(.49f, .34f, .23f),
                 .15f) &&
           place(s,
                 MESH_CUBE,
                 MAT_TIMBER,
                 V3(-2.7f, 2.43f, -2.4f),
                 V3(2.3f, .21f, .24f),
                 V3(.46f, .31f, .22f),
                 0) &&
           place(s,
                 MESH_CUBE,
                 MAT_EARTH,
                 V3(-3.9f, .12f, -.57f),
                 V3(1.08f, .24f, 2.5f),
                 V3(.51f, .39f, .27f),
                 .04f) &&
           place(s,
                 MESH_BAG,
                 MAT_FOLIAGE,
                 V3(3.5f, .36f, -2.8f),
                 V3(1.12f, .72f, .84f),
                 V3(.33f, .43f, .23f),
                 .27f);
}

/* Mud between two worn tracks grades into a bank behind the
 * stores. */
static float bank_height (
    float x, float z
)
{
    float d = z + 9 + 1.5f * sinf(.37f * x) +
              .58f * cosf(.91f * x);
    float ridge = expf(-d * d * .094f) *
                  (1.65f + .53f * sinf(.74f * x) +
                   .28f * cosf(1.7f * x));
    float variation = .045f * sinf(x * 2.3f + z * .56f) *
                          cosf(z * 1.82f) +
                      .021f * sinf(3.87f * x - 2.6f * z);
    float rut = fabsf(fabsf(x + .28f * sinf(z * .75f)) - 1);
    return ridge + variation -
           .083f * expf(-rut * rut * 18) - .018f;
}

/* Broken ridge shoulders and narrow runoff cuts fade out at
 * the stores, where the render surface meets the solid
 * deck. */
static float bank_display_height (
    float x, float z
)
{
    float natural = clampf((-z - 3) * .21f, 0, 1);
    natural = fmaxf(natural,
                    clampf((fabsf(x) - 4.5f) * .42f, 0, 1));
    float planks = fmaxf(fabsf(x - 4.8f) * .52f,
                         fabsf(z - 1.6f) * 1.15f);
    natural *= clampf((planks - .72f) * 2.5f, 0, 1);
    float channel = fabsf(x - 4.4f - .83f * sinf(z * .54f) -
                          .31f * sinf(1.6f * z));
    float shoulder = sinf(.47f * x + .72f * sinf(z * .67f));
    float bank = expf(-.105f * (z + 9.3f) * (z + 9.3f));
    float broken =
        .11f * sinf(1.9f * x + .8f * sinf(2.1f * z)) *
            sinf(2.2f * z - .51f * x) +
        .028f * sinf(5.1f * x + 2.4f * z);
    return bank_height(x, z) +
           natural *
               clampf(.31f * bank * shoulder + broken -
                          .21f *
                              expf(-channel * channel *
                                   4.3f) *
                              bank,
                      -.14f,
                      .19f);
}

enum
{
    BANK_SIDE = 121,
    BANK_DISPLAY_SIDE = 81,
    BANK_TILES = 4,
    BANK_TILE_SIDE = (BANK_DISPLAY_SIDE - 1) / BANK_TILES +
        1
};
_Static_assert(
    BANK_TILES *BANK_TILES ==
        MESH_DISTANT_BANK - MESH_BANK_DISPLAY,
    "Terrain mesh range must match the tile grid"
);
static const float BANK_STEP = .35f;
static const float DISPLAY_STEP = .525f;

/* Match the triangles used by the indexed display mesh. */
static float scatter_height (
    float x, float z
)
{
    float u = (x + 21) / DISPLAY_STEP,
          v = (z + 74 * BANK_STEP) / DISPLAY_STEP;
    float a = floorf(u), b = floorf(v);
    float tx = u - a, tz = v - b;
    float px = a * DISPLAY_STEP - 21,
          pz = b * DISPLAY_STEP - 74 * BANK_STEP;
    float right =
        bank_display_height(px + DISPLAY_STEP, pz);
    float back = bank_display_height(px, pz + DISPLAY_STEP);
    if (tx + tz <= 1)
    {
        return (1 - tx - tz) * bank_display_height(px, pz) +
               tx * right + tz * back;
    }
    return (tx + tz - 1) *
               bank_display_height(px + DISPLAY_STEP,
                                   pz + DISPLAY_STEP) +
           (1 - tz) * right + (1 - tx) * back;
}

static float distant_height (
    float x, float z
)
{
    float distance = fmaxf(0, -z - 74 * BANK_STEP);
    float amount = clampf(distance / 12.f, 0, 1);
    float radius = 21 * (1 + .055f * distance / 1.8f);
    float side =
        clampf((fabsf(x) / radius - .63f) * 2.7f, 0, 1);
    float far_edge = clampf((distance - 45) / 11, 0, 1);
    float hills =
        .9f + 1.3f * sinf(.15f * x + .07f * z) +
        .80f * sinf(.31f * x - .139f * z) +
        1.6f * sinf(.15f * z + .38f * sinf(.28f * x)) -
        5.2f * side * side - 4.3f * far_edge * far_edge;
    return mixf(bank_display_height(clampf(x, -21, 21),
                                    -74 * BANK_STEP),
                hills,
                amount);
}

static bool landscape_mesh (
    Mesh *m,
    GroundHeight height,
    unsigned tile_x,
    unsigned tile_z
)
{
    bool physical = height == bank_height;
    bool distant = height == distant_height;
    const unsigned side = physical  ? BANK_SIDE
                          : distant ? BANK_DISPLAY_SIDE
                                    : BANK_TILE_SIDE;
    const unsigned rows = distant ? 32 : side;
    const float step = physical ? BANK_STEP : DISPLAY_STEP;
    const unsigned x0 = tile_x * (BANK_TILE_SIDE - 1);
    const unsigned z0 = tile_z * (BANK_TILE_SIDE - 1);
    if (!mesh_allocate(m,
                       rows * side,
                       6 * (rows - 1) * (side - 1)))
    {
        return false;
    }
    size_t index = 0;
    for (unsigned z = 0; z < rows; z++)
    {
        for (unsigned x = 0; x < side; x++)
        {
            float stretch =
                distant ? 1 + .055f * (rows - 1 - z) : 1;
            float px =
                physical ? (x - 60.f) * BANK_STEP
                         : ((x0 + x) * step - 21) * stretch;
            float pz = physical
                           ? (z - 74.f) * BANK_STEP
                           : (distant ? (z - 31.f) * 1.8f
                                      : (z0 + z) * step) -
                                 74 * BANK_STEP;
            float y = height(px, pz);
            Vec3 normal =
                vnormal(V3(height(px - .04f, pz) -
                               height(px + .04f, pz),
                           .08f,
                           height(px, pz - .04f) -
                               height(px, pz + .04f)));
            unsigned a = z * side + x;
            float green = clampf((y - .08f) * .95f, 0, 1);
            m->vertices[a] = (Vertex){
                .position = V3(px, y, pz),
                .normal = normal,
                .u = px,
                .v = pz,
                .tint = vmix(V3(.43f, .34f, .263f),
                             V3(.39f, .393f, .242f),
                             green)};
            if (x + 1 < side && z + 1 < rows)
            {
                const unsigned face[] = {a,
                                         a + side,
                                         a + 1,
                                         a + 1,
                                         a + side,
                                         a + side + 1};
                for (int i = 0; i < 6; i++)
                {
                    m->indices[index++] = face[i];
                }
            }
        }
    }
    return true;
}

static float random_fraction (
    uint32_t *state
)
{
    *state = *state * 1664525u + 1013904223u;
    return (*state >> 8) / 16777216.f;
}

static bool display_bank (
    Scene *s
)
{
    for (unsigned z = 0; z < BANK_TILES; z++)
    {
        for (unsigned x = 0; x < BANK_TILES; x++)
        {
            MeshKind mesh = (MeshKind)(MESH_BANK_DISPLAY +
                                       z * BANK_TILES + x);
            if (!landscape_mesh(&s->meshes[mesh],
                                bank_display_height,
                                x,
                                z) ||
                (mesh != MESH_BANK_DISPLAY &&
                 !scene_add(s,
                            (Object){mat_identity(),
                                     V3(1, 1, 1),
                                     mesh,
                                     MAT_MUD,
                                     false})))
            {
                return false;
            }
        }
    }
    return true;
}

bool scene_weathered (
    Scene *s
)
{
    if (!scene_benchmark(s) || !scene_detail_meshes(s) ||
        !landscape_mesh(
            &s->meshes[MESH_TERRAIN], bank_height, 0, 0
        ) ||
        !landscape_mesh(&s->meshes[MESH_DISTANT_BANK],
                        distant_height,
                        0,
                        0))
    {
        return false;
    }
    s->objects[0] = (Object){mat_identity(),
                             V3(1, 1, 1),
                             MESH_TERRAIN,
                             MAT_MUD,
                             true};
    uint32_t seed = 593;
    /* The timber case has separate face boards, battens and
     * nail heads in its own frame. Its original box remains
     * the solid. */
    Mat4 crate =
        mat_mul(mat_translate(V3(-2.12f, .76f, -.62f)),
                mat_rotation(V3(0, 1, 0), -.28f));
    for (int i = 0; i < 6; i++)
    {
        Vec3 centre =
            V3((i - 2.5f) * .20f, .003f * sinf(i), .465f);
        Mat4 board = mat_mul(
            crate,
            mat_mul(
                mat_translate(centre),
                mat_scale(V3(.188f + .011f * sinf(4 * i),
                             .885f + .018f * cosf(7 * i),
                             .034f + .006f * sinf(5 * i)))
            )
        );
        if (!scene_add(
                s,
                (
                    Object
                ){board,
                  vscale(V3(.50f, .386f, .271f),
                         .85f +
                             .13f * random_fraction(&seed)),
                  MESH_CUBE,
                  MAT_TIMBER,
                  false}
            ))
        {
            return false;
        }
        for (int end = -1; end <= 1; end += 2)
        {
            Vec3 pin =
                V3(centre.x + .033f, end * .34f, .521f);
            Mat4 nail = mat_mul(
                crate,
                mat_mul(mat_translate(pin),
                        mat_scale(V3(.018f, .019f, .013f)))
            );
            if (!scene_add(s,
                           (Object){nail,
                                    V3(.41f, .39f, .33f),
                                    MESH_CUBE,
                                    MAT_METAL,
                                    false}))
            {
                return false;
            }
        }
    }
    for (int end = -1; end <= 1; end += 2)
    {
        Mat4 batten = mat_mul(
            crate,
            mat_mul(mat_translate(V3(0, end * .34f, .493f)),
                    mat_scale(V3(1.23f, .109f, .049f)))
        );
        if (!scene_add(s,
                       (Object){batten,
                                V3(.45f, .35f, .24f),
                                MESH_CUBE,
                                MAT_TIMBER,
                                false}))
        {
            return false;
        }
    }
    /* Scattered planks at the edge of the working area. */
    for (int i = 0; i < 7; i++)
    {
        float x = 3.5f + .43f * i,
              z = 1.6f + .15f * sinf(i * 5.f);
        if (!place(s,
                   MESH_CUBE,
                   MAT_TIMBER,
                   V3(x, bank_height(x, z) + .035f, z),
                   V3(.38f, .07f, 1.45f),
                   V3(.41f, .34f, .25f),
                   .08f * sinf(i * 4.f)))
        {
            return false;
        }
    }
    return display_bank(s) &&
           scene_add(s,
                     (Object){mat_identity(),
                              V3(1, 1, 1),
                              MESH_DISTANT_BANK,
                              MAT_EARTH,
                              false}) &&
           environment_scatter(s, scatter_height);
}

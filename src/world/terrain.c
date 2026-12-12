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

/* Tiles follow the existing grid. Fine tiles subdivide the
 * wall and its floor; interpolation on shared tile edges
 * keeps their silhouettes continuous at mixed resolutions.
 */
enum
{
    TRENCH_TILES = 5,
    TILE_CELLS = 50,
    TERRAIN_CELLS = 250
};
static const float TERRAIN_MIN = -40, TERRAIN_STEP = .32f;
_Static_assert(
    TRENCH_TILES *TRENCH_TILES ==
        MESH_SCATTER - MESH_TRENCH_DISPLAY,
    "Trench display mesh range must match the tile grid"
);
_Static_assert(
    TRENCH_TILES *TILE_CELLS == TERRAIN_CELLS,
    "Trench grid must be covered by whole tiles"
);

static float interpolated_height (
    const Mesh *mesh, unsigned side, float u, float v
)
{
    unsigned x = (unsigned)clampf(floorf(u), 0, side - 2);
    unsigned z = (unsigned)clampf(floorf(v), 0, side - 2);
    float a = clampf(u - x, 0, 1), b = clampf(v - z, 0, 1);
    const Vertex *corner = &mesh->vertices[z * side + x];
    float right = corner[1].position.y,
          back = corner[side].position.y;
    if (a + b <= 1)
    {
        return corner[0].position.y * (1 - a - b) +
               right * a + back * b;
    }
    return corner[side + 1].position.y * (a + b - 1) +
           right * (1 - b) + back * (1 - a);
}

static float random_cell (
    int x, int z, uint32_t seed
)
{
    uint32_t h = (uint32_t)x * 0x9e3779b1u ^
                 (uint32_t)z * 0x85ebca77u ^ seed;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    return ((h ^ (h >> 16)) >> 8) / 16777216.f;
}

static float terrain_noise (
    float x, float z, uint32_t seed
)
{
    int a = (int)floorf(x), b = (int)floorf(z);
    float u = smooth(x - a), v = smooth(z - b);
    return mixf(mixf(random_cell(a, b, seed),
                     random_cell(a + 1, b, seed),
                     u),
                mixf(random_cell(a, b + 1, seed),
                     random_cell(a + 1, b + 1, seed),
                     u),
                v);
}

static float display_height (
    const Mesh *ground, float x, float z
)
{
    float u = (x - TERRAIN_MIN) / TERRAIN_STEP,
          v = (z - TERRAIN_MIN) / TERRAIN_STEP;
    float original = interpolated_height(
        ground, TERRAIN_CELLS + 1, u, v
    );
    float depth = terrain_trench(x, z);
    float bed = smooth((depth - .95f) / .75f);
    float bulk =
        terrain_noise(.45f * x, .51f * z, 1667u) - .5f;
    float broken = terrain_noise(1.66f * x + .62f * z,
                                 1.74f * z - .54f * x,
                                 331u) -
                   .5f;
    float chips =
        terrain_noise(3.9f * x, 4.3f * z, 7433u) - .5f;
    float wall = smooth(depth * 2.f) * (1 - bed);
    return original +
           (.19f * bulk + .14f * broken + .045f * chips) *
               (1 - .71f * bed) +
           .072f * wall * broken;
}

static Vec3 bank_colour (
    float x, float z, Vec3 normal
)
{
    float depth = terrain_trench(x, z);
    float broad = terrain_noise(.34f * x, .43f * z, 23119u);
    float clods = terrain_noise(1.41f * x, 1.81f * z, 711u);
    float exposed = smooth((.89f - normal.y) / .54f);
    float mineral =
        smooth((depth + .30f * (clods - .5f) - .17f) /
               .52f) *
        (1 - smooth((depth - 1.20f) / .52f));
    Vec3 loose = vmix(V3(.375f, .275f, .183f),
                      V3(.51f, .381f, .255f),
                      broad);
    Vec3 seam = vmix(V3(.40f, .342f, .279f),
                     V3(.62f, .485f, .327f),
                     clods);
    Vec3 bank = vmix(loose,
                     seam,
                     mineral * (.48f + .46f * exposed));
    float sod =
        (1 - smooth((depth + exposed * .69f) / .65f)) *
        smooth((broad - .29f) / .55f);
    bank = vmix(bank, V3(.35f, .415f, .252f), sod * .78f);
    float packed =
        smooth((depth - .96f) / .82f) * (1 - exposed);
    return vmix(bank,
                vmix(V3(.30f, .235f, .179f),
                     V3(.46f, .346f, .242f),
                     broad),
                packed * .8f);
}

static Vertex display_vertex (
    const Mesh *ground, float u, float v
)
{
    float x = TERRAIN_MIN + u * TERRAIN_STEP;
    float z = TERRAIN_MIN + v * TERRAIN_STEP;
    const float step = .10f;
    Vec3 normal = vnormal(
        V3(display_height(ground, x - step, z) -
               display_height(ground, x + step, z),
           2 * step,
           display_height(ground, x, z - step) -
               display_height(ground, x, z + step))
    );
    return (Vertex){
        .position = V3(x, display_height(ground, x, z), z),
        .normal = normal,
        .u = x,
        .v = z,
        .tint = bank_colour(x, z, normal)};
}

/* Use the coarser neighbour's sampling interval along a
 * shared edge. Interpolate the attributes as well as the
 * height. */
static Vertex tile_edge_vertex (
    const Mesh *ground,
    float u,
    float v,
    bool column,
    float spacing
)
{
    float coordinate = column ? v : u;
    float lower = floorf(coordinate / spacing) * spacing;
    float fraction = (coordinate - lower) / spacing;
    if (fraction == 0)
    {
        return display_vertex(ground, u, v);
    }
    Vertex a = column ? display_vertex(ground, u, lower)
                      : display_vertex(ground, lower, v);
    Vertex b =
        column ? display_vertex(ground, u, lower + spacing)
               : display_vertex(ground, lower + spacing, v);
    return (Vertex){
        .position = vmix(a.position, b.position, fraction),
        .normal = vmix(a.normal, b.normal, fraction),
        .u = mixf(a.u, b.u, fraction),
        .v = mixf(a.v, b.v, fraction),
        .tint = vmix(a.tint, b.tint, fraction)};
}

static bool fine_tile (
    unsigned tile_x, unsigned tile_z
)
{
    unsigned x0 = tile_x * TILE_CELLS,
             z0 = tile_z * TILE_CELLS;
    for (unsigned z = 0; z <= TILE_CELLS; z += 5)
    {
        for (unsigned x = 0; x <= TILE_CELLS; x += 5)
        {
            if (terrain_trench(
                    TERRAIN_MIN + (x0 + x) * TERRAIN_STEP,
                    TERRAIN_MIN + (z0 + z) * TERRAIN_STEP
                ) > .22f)
            {
                return true;
            }
        }
    }
    return false;
}

static bool display_tile (
    Mesh *mesh,
    const Mesh *ground,
    unsigned tile_x,
    unsigned tile_z,
    const float *spacing
)
{
    unsigned x0 = tile_x * TILE_CELLS,
             z0 = tile_z * TILE_CELLS;
    unsigned tile = tile_z * TRENCH_TILES + tile_x;
    float step = spacing[tile];
    unsigned cells = (unsigned)(TILE_CELLS / step),
             side = cells + 1;
    if (!mesh_allocate(mesh,
                       side * side,
                       6 * cells * cells))
    {
        return false;
    }
    float left =
        tile_x ? fmaxf(step, spacing[tile - 1]) : step;
    float right = tile_x + 1 < TRENCH_TILES
                      ? fmaxf(step, spacing[tile + 1])
                      : step;
    float front =
        tile_z ? fmaxf(step, spacing[tile - TRENCH_TILES])
               : step;
    float back =
        tile_z + 1 < TRENCH_TILES
            ? fmaxf(step, spacing[tile + TRENCH_TILES])
            : step;
    unsigned offset = 0;
    for (unsigned z = 0; z < side; z++)
    {
        for (unsigned x = 0; x < side; x++)
        {
            float u = x0 + x * step, v = z0 + z * step;
            unsigned a = z * side + x;
            if (x == 0 || x == cells)
            {
                mesh->vertices[a] =
                    tile_edge_vertex(ground,
                                     u,
                                     v,
                                     true,
                                     x == 0 ? left : right);
            }
            else if (z == 0 || z == cells)
            {
                mesh->vertices[a] =
                    tile_edge_vertex(ground,
                                     u,
                                     v,
                                     false,
                                     z == 0 ? front : back);
            }
            else
            {
                mesh->vertices[a] =
                    display_vertex(ground, u, v);
            }
            if (x < cells && z < cells)
            {
                const unsigned indices[] = {a,
                                            a + side,
                                            a + 1,
                                            a + 1,
                                            a + side,
                                            a + side + 1};
                for (unsigned i = 0; i < 6; i++)
                {
                    mesh->indices[offset++] = indices[i];
                }
            }
        }
    }
    return true;
}

bool terrain_display_meshes (
    Scene *scene
)
{
    float spacing[TRENCH_TILES * TRENCH_TILES];
    for (unsigned z = 0; z < TRENCH_TILES; z++)
    {
        for (unsigned x = 0; x < TRENCH_TILES; x++)
        {
            spacing[z * TRENCH_TILES + x] =
                fine_tile(x, z) ? .5f : 2.f;
        }
    }
    for (unsigned z = 0; z < TRENCH_TILES; z++)
    {
        for (unsigned x = 0; x < TRENCH_TILES; x++)
        {
            MeshKind kind =
                (MeshKind)(MESH_TRENCH_DISPLAY +
                           z * TRENCH_TILES + x);
            if (!display_tile(&scene->meshes[kind],
                              &scene->meshes[MESH_TERRAIN],
                              x,
                              z,
                              spacing) ||
                (kind != MESH_TRENCH_DISPLAY &&
                 !scene_add(scene,
                            (Object){mat_identity(),
                                     V3(1, 1, 1),
                                     kind,
                                     MAT_EARTH,
                                     false})))
            {
                return false;
            }
        }
    }
    return true;
}

float terrain_display_height (
    const Scene *scene, float x, float z
)
{
    float u =
        (x - TERRAIN_MIN) / (TILE_CELLS * TERRAIN_STEP);
    float v =
        (z - TERRAIN_MIN) / (TILE_CELLS * TERRAIN_STEP);
    unsigned tx =
        (unsigned)clampf(floorf(u), 0, TRENCH_TILES - 1);
    unsigned tz =
        (unsigned)clampf(floorf(v), 0, TRENCH_TILES - 1);
    const Mesh *tile =
        &scene->meshes[MESH_TRENCH_DISPLAY +
                       tz * TRENCH_TILES + tx];
    unsigned side =
        (unsigned)sqrtf((float)tile->vertex_count);
    return interpolated_height(tile,
                               side,
                               (u - tx) * (side - 1),
                               (v - tz) * (side - 1));
}

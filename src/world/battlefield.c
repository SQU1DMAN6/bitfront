#include "../../include/battlefield.h"
#include "../../include/log.h"
#include "battlefield_internal.h"

#include <math.h>

enum
{
    WEST = -56,
    SOUTH = 104,
    TILE = 16,
    ROWS = 13,
    COLUMNS = 7
};

static float smooth (
    float low, float high, float value
)
{
    float t = clampf((value - low) / (high - low), 0, 1);
    return t * t * (3 - 2 * t);
}

float battlefield_centreline (
    float x, int side
)
{
    return side * (75.f + 1.85f * sinf((x + 6) * .19f));
}

static float trench (
    float x, float z, int side
)
{
    float distance =
        fabsf(z - battlefield_centreline(x, side));
    float main =
        (1 - smooth(1.10f, 2.95f, distance)) *
        (1 - smooth(18, 23, fabsf(x - 1.5f * side)));
    float line = (75 - side * z);
    float route = (1 - smooth(1.05f, 2.65f, fabsf(x + 6))) *
                  (1 - smooth(1, 10.5f, line)) *
                  smooth(-4, -1, line);
    float rear = (1 - smooth(1.05f, 2.80f, fabsf(x - 11))) *
                 (1 - smooth(7.0f, 12.5f, -line)) *
                 smooth(-3, 1, -line);
    float dugout =
        (1 - smooth(2.2f, 3.5f, fabsf(x - 5 * side))) *
        (1 - smooth(6.9f, 8.7f, -line)) *
        smooth(-1.25f, 0, -line);
    return fmaxf(fmaxf(main, route), fmaxf(rear, dugout));
}

static float bowl (
    float x,
    float z,
    float cx,
    float cz,
    float radius,
    float depth
)
{
    float distance = hypotf(x - cx, z - cz) / radius;
    return -.85f * depth * (1 - smooth(.06f, 1, distance)) +
           .15f * depth *
               (smooth(.57f, .86f, distance) -
                smooth(.86f, 1.24f, distance));
}

float battlefield_height (
    float x, float z
)
{
    float outer = smooth(12, 44, fabsf(x + 2));
    float ridge = .48f * sinf(.101f * x + .037f * z) +
                  .32f * sinf(.133f * z - .072f * x);
    float surface =
        .23f + ridge +
        outer *
            (1.65f + .95f * sinf(.066f * z + x * .06f)) +
        .09f * sinf(x * .54f + z * .26f) *
            cosf(z * .31f - x * .16f);
    surface += bowl(x, z, 5, 42, 5.4f, 1.22f) +
               bowl(x, z, -15, 32, 4.5f, 1.04f) +
               bowl(x, z, 13, -26, 7, 1.05f) +
               bowl(x, z, -17, -48, 5.2f, 1.15f) +
               bowl(x, z, 9, -57, 3.6f, .68f);
    float track = (1 - smooth(1.3f, 4.8f, fabsf(x + 6))) *
                  (1 - smooth(57, 68, fabsf(z)));
    surface = mixf(surface,
                   .21f + .20f * sinf(z * .075f),
                   track * .85f);
    float yard = (1 - smooth(12, 19, fabsf(x + 2))) *
                 (1 - smooth(10, 17, fabsf(z)));
    surface = mixf(surface, .22f, yard);
    float cut = fmaxf(trench(x, z, 1), trench(x, z, -1));
    return mixf(surface,
                -1.59f + .045f * sinf(x * .27f),
                cut);
}

static Vec3 terrain_colour (
    float x, float z, float h, Vec3 normal
)
{
    float noise =
        .5f + .20f * sinf(x * .73f + z * .265f) +
        .14f * sinf(x * .091f - z * .145f) +
        .12f * cosf((z + sinf(x * .18f) * 4) * .54f);
    float tracks =
        1 - smooth(1.1f,
                   3.4f,
                   fabsf(x + 6 + .54f * sinf(z * .11f)));
    float bare =
        fmaxf(tracks, 1 - smooth(-1.15f, -.19f, h));
    bare = fmaxf(bare, 1 - smooth(.65f, .91f, normal.y));
    float yard = (1 - smooth(11, 17, fabsf(x + 2))) *
                 (1 - smooth(8, 13, fabsf(z)));
    Vec3 grass = vmix(V3(.46f, .47f, .26f),
                      V3(.69f, .65f, .40f),
                      noise);
    Vec3 earth = vmix(V3(.44f, .33f, .24f),
                      V3(.68f, .56f, .43f),
                      noise);
    return vmix(vmix(grass, earth, bare),
                V3(.61f, .57f, .49f),
                yard * .8f);
}

static bool ground_mesh (
    Mesh *mesh,
    int x0,
    int z0,
    int width,
    int depth,
    bool display
)
{
    unsigned stride = (unsigned)width + 1;
    if (!mesh_allocate(mesh,
                       stride * (depth + 1),
                       6u * width * depth))
    {
        return false;
    }
    size_t index = 0;
    for (int row = 0; row <= depth; row++)
    {
        for (int column = 0; column <= width; column++)
        {
            float x = x0 + column, z = z0 + row;
            float y = battlefield_height(x, z);
            unsigned vertex = row * stride + column;
            Vec3 n = V3(0, 1, 0);
            Vec3 colour = {0};
            if (display)
            {
                n = vnormal(
                    V3(battlefield_height(x - 1, z) -
                           battlefield_height(x + 1, z),
                       2,
                       battlefield_height(x, z - 1) -
                           battlefield_height(x, z + 1))
                );
                colour = terrain_colour(x, z, y, n);
            }
            mesh->vertices[vertex] =
                (Vertex){.position = V3(x, y, z),
                         .normal = n,
                         .u = x,
                         .v = z,
                         .tint = colour};
            if (row < depth && column < width)
            {
                const unsigned face[] = {vertex,
                                         vertex + stride,
                                         vertex + 1,
                                         vertex + 1,
                                         vertex + stride,
                                         vertex + stride +
                                             1};
                for (unsigned i = 0;
                     i < sizeof(face) / sizeof(*face);
                     i++)
                {
                    mesh->indices[index++] = face[i];
                }
            }
        }
    }
    return true;
}

bool battlefield_piece (
    Scene *s,
    MeshKind mesh,
    Material material,
    Vec3 at,
    Vec3 size,
    float yaw,
    Vec3 colour,
    bool collision
)
{
    Mat4 transform =
        mat_mul(mat_translate(at),
                mat_mul(mat_rotation(V3(0, 1, 0), yaw),
                        mat_scale(size)));
    return scene_add(
        s,
        (Object){
            transform, colour, mesh, material, collision}
    );
}

bool scene_battlefield (
    Scene *s
)
{
    s->battlefield = true;
    s->spawn = V3(-6, battlefield_height(-6, 75), 75);
    if (!mesh_cube(&s->meshes[MESH_CUBE], V3(1, 1, 1)) ||
        !mesh_bag(&s->meshes[MESH_BAG]) ||
        !mesh_prism(&s->meshes[MESH_PRISM]) ||
        !scene_detail_meshes(s) ||
        !ground_mesh(&s->meshes[MESH_TERRAIN],
                     WEST,
                     -SOUTH,
                     TILE * COLUMNS,
                     TILE * ROWS,
                     false) ||
        !scene_add(s,
                   (Object){mat_identity(),
                            V3(1, 1, 1),
                            MESH_TERRAIN,
                            MAT_EARTH,
                            true}))
    {
        return false;
    }
    for (int row = 0; row < ROWS; row++)
    {
        for (int col = 0; col < COLUMNS; col++)
        {
            MeshKind kind =
                MESH_BATTLEFIELD_TILE + row * COLUMNS + col;
            if (!ground_mesh(&s->meshes[kind],
                             WEST + col * TILE,
                             -SOUTH + row * TILE,
                             TILE,
                             TILE,
                             true) ||
                !scene_add(s,
                           (Object){mat_identity(),
                                    V3(1, 1, 1),
                                    kind,
                                    MAT_EARTH,
                                    false}))
            {
                return false;
            }
        }
    }
    if (!battlefield_structures(s) ||
        !battlefield_scatter(s))
    {
        return false;
    }
    bf_log("world",
           "Battlefield 112x208 m, objective=(0,0,0) "
           "positions=(-6,%.2f,75),(-6,%.2f,-75) "
           "separation=150.00 m objects=%zu",
           s->spawn.y,
           battlefield_height(-6, -75),
           s->count);
    return true;
}

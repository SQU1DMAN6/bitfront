#include "environment.h"
#include "terrain.h"

#include <math.h>

enum
{
    GRID = 4,
    TRIALS = 10,
    TRENCH_TRIALS = 17,
    MAX_SCATTER = 3 * TRENCH_TRIALS * TRENCH_TRIALS,
    TYPES = 3,
    BLADES = SCATTER_BLADES
};
enum
{
    LEAF_VERTICES = 5,
    LEAF_INDICES = 18,
    CHIP_SIDES = 6,
    TWIG_RINGS = 3,
    TWIG_SIDES = 4,
    TWIG_BRANCHES = 3,
    TWIG_VERTICES = TWIG_BRANCHES * TWIG_RINGS * TWIG_SIDES,
    TWIG_INDICES = TWIG_BRANCHES * (TWIG_RINGS - 1) *
        TWIG_SIDES * 6
};
_Static_assert(
    GRID * GRID * TYPES == MESH_SCATTER_END - MESH_SCATTER,
    "Scatter mesh range must match the tile grid"
);

typedef struct
{
    Vec3 root, tint;
    float height, width, heading, shape;
} Scatter;

static float random_unit (
    uint32_t *seed
)
{
    *seed = *seed * 1664525u + 1013904223u;
    return (*seed >> 8) / 16777216.f;
}

static void foliage (
    Mesh *mesh,
    const Scatter *patch,
    unsigned offset,
    unsigned patches,
    const Scene *ground
)
{
    for (unsigned blade = 0; blade < BLADES; blade++)
    {
        float a = patch->heading + blade * 2.39996f;
        float radius =
            patch->width * sqrtf((blade + .4f) / BLADES);
        float fan = .69f + .25f * sinf(patch->shape * 7 +
                                       blade * 4.8f);
        bool broad = patch->shape > .72f && blade < 4;
        float length =
            patch->height * fan * (broad ? .66f : 1.f);
        Vec3 out = V3(cosf(a), 0, sinf(a)),
             side = vcross(out, V3(0, 1, 0));
        Vec3 root = vadd(patch->root, vscale(out, radius));
        if (ground != NULL)
        {
            root.y = terrain_display_height(ground,
                                            root.x,
                                            root.z);
        }
        root.y -= .014f + radius * .09f;
        Vec3 mid = vadd(
            root,
            vadd(vscale(out,
                        length * (broad ? .61f : .18f)),
                 V3(0, .62f * length, 0))
        );
        Vec3 tip = vadd(
            root,
            vadd(vscale(out,
                        length * (broad ? 1.12f : .41f)),
                 V3(0, length * (broad ? .68f : 1.f), 0))
        );
        float width = length * (broad ? .21f : .053f);
        Vec3 pairs[] = {
            vadd(root, vscale(side, -.70f * width)),
            vadd(root, vscale(side, .70f * width)),
            vadd(mid, vscale(side, -width)),
            vadd(mid, vscale(side, width)),
            tip};
        unsigned at = blade * patches + offset;
        unsigned base = at * LEAF_VERTICES;
        for (unsigned j = 0; j < LEAF_VERTICES; j++)
        {
            mesh->vertices[base + j] = (Vertex){
                .position = pairs[j],
                .normal = vnormal(
                    vadd(out, V3(0, broad ? 1.4f : .67f, 0))
                ),
                .u = blade / (float)(BLADES - 1),
                .v = fmaxf(0, pairs[j].y - root.y),
                .tint =
                    vscale(patch->tint,
                           .58f + .125f * j + .11f * fan)};
        }
        static const unsigned triangles[] = {0,
                                             2,
                                             1,
                                             1,
                                             2,
                                             3,
                                             2,
                                             4,
                                             3,
                                             0,
                                             1,
                                             2,
                                             1,
                                             3,
                                             2,
                                             2,
                                             3,
                                             4};
        for (unsigned j = 0; j < LEAF_INDICES; j++)
        {
            mesh->indices[at * LEAF_INDICES + j] =
                base + triangles[j];
        }
    }
}

static void chip (
    Mesh *mesh,
    const Scatter *patch,
    unsigned offset,
    bool branch,
    const Scene *raised
)
{
    Vec3 along =
        V3(cosf(patch->heading), 0, sinf(patch->heading));
    Vec3 across = vcross(along, V3(0, 1, 0));
    unsigned base = offset * (CHIP_SIDES + 1);
    Vec3 up = V3(0, 1, 0);
    if (raised != NULL)
    {
        float x = patch->root.x, z = patch->root.z;
        const float step = .12f;
        up = vnormal(V3(
            terrain_display_height(raised, x - step, z) -
                terrain_display_height(raised, x + step, z),
            2 * step,
            terrain_display_height(raised, x, z - step) -
                terrain_display_height(raised, x, z + step)
        ));
    }
    Vec3 crown = V3(.33f * up.x, up.y, .33f * up.z);
    Vec3 peak =
        vadd(patch->root, vscale(crown, patch->height));
    float reveal =
        raised == NULL
            ? patch->height
            : fmaxf(0,
                    peak.y - terrain_display_height(
                                 raised, peak.x, peak.z
                             ));
    mesh->vertices[base] = (Vertex){.position = peak,
                                    .normal = up,
                                    .u = .5f,
                                    .v = reveal,
                                    .tint = patch->tint};
    for (unsigned i = 0; i < CHIP_SIDES; i++)
    {
        float a = i * (2 * BF_PI / CHIP_SIDES);
        float irregular =
            .78f + .17f * cosf(i * 7 + patch->shape * 6);
        Vec3 rim =
            vadd(vscale(along, cosf(a) * patch->width),
                 vscale(across,
                        sinf(a) * patch->width *
                            (branch ? .17f : .73f)));
        Vec3 ground =
            vadd(patch->root, vscale(rim, irregular));
        if (raised != NULL)
        {
            ground.y = terrain_display_height(raised,
                                              ground.x,
                                              ground.z);
        }
        ground.y -= .018f;
        mesh->vertices[base + i + 1] = (Vertex){
            .position = ground,
            .normal = vnormal(vadd(vnormal(rim), up)),
            .u = (cosf(a) + 1) * .5f,
            .tint = vscale(patch->tint,
                           .80f + .17f * irregular)};
        unsigned index = (offset * CHIP_SIDES + i) * 3;
        mesh->indices[index] = base;
        mesh->indices[index + 1] =
            base + (i + 1) % CHIP_SIDES + 1;
        mesh->indices[index + 2] = base + i + 1;
    }
}

static Vec3 on_ground (
    const Scene *scene, Vec3 point, float height
)
{
    point.y =
        terrain_display_height(scene, point.x, point.z) +
        height;
    return point;
}

static void twig (
    const Scene *scene,
    Mesh *mesh,
    const Scatter *patch,
    unsigned offset
)
{
    Vec3 along =
        V3(cosf(patch->heading), 0, sinf(patch->heading));
    Vec3 across = vcross(along, V3(0, 1, 0));
    float span = patch->width, thickness = patch->height;
    float bend = .16f * (patch->shape - .2f);
    Vec3 root = patch->root;
    Vec3 main_start =
        on_ground(scene,
                  vadd(root, vscale(along, -.45f * span)),
                  thickness * .65f);
    Vec3 main_joint =
        on_ground(scene,
                  vadd(root, vscale(across, bend * span)),
                  thickness * 1.21f);
    Vec3 main_tip =
        on_ground(scene,
                  vadd(root, vscale(along, .56f * span)),
                  thickness * .52f);
    Vec3 branch_join =
        on_ground(scene,
                  vmix(main_start, main_joint, .62f),
                  thickness * .87f);
    Vec3 path[TWIG_BRANCHES][TWIG_RINGS] = {
        {main_start, main_joint, main_tip},
        {main_joint,
         on_ground(scene,
                   vadd(root,
                        vadd(vscale(along, .11f * span),
                             vscale(across, .17f * span))),
                   thickness * 1.31f),
         on_ground(scene,
                   vadd(root,
                        vadd(vscale(along, .28f * span),
                             vscale(across, .33f * span))),
                   thickness * .58f)},
        {branch_join,
         on_ground(scene,
                   vadd(root,
                        vadd(vscale(along, .01f * span),
                             vscale(across, -.12f * span))),
                   thickness * .98f),
         on_ground(scene,
                   vadd(root,
                        vadd(vscale(along, .13f * span),
                             vscale(across, -.23f * span))),
                   thickness * .35f)}};
    for (unsigned branch = 0; branch < TWIG_BRANCHES;
         branch++)
    {
        unsigned base = offset * TWIG_VERTICES +
                        branch * TWIG_RINGS * TWIG_SIDES;
        unsigned index =
            offset * TWIG_INDICES +
            branch * (TWIG_INDICES / TWIG_BRANCHES);
        for (unsigned ring = 0; ring < TWIG_RINGS; ring++)
        {
            Vec3 centre = path[branch][ring];
            Vec3 direction = vnormal(
                vsub(path[branch][ring == 2 ? 2 : ring + 1],
                     path[branch][ring == 0 ? 0 : ring - 1])
            );
            Vec3 side =
                vnormal(vcross(direction, V3(0, 1, 0)));
            Vec3 up = vcross(side, direction);
            float radius = thickness *
                           (branch == 0 ? 1 : .61f) *
                           (1 - .425f * ring);
            for (unsigned corner = 0; corner < TWIG_SIDES;
                 corner++)
            {
                float angle = (corner + .5f) *
                              (2 * BF_PI / TWIG_SIDES);
                Vec3 n = vadd(vscale(side, cosf(angle)),
                              vscale(up, sinf(angle)));
                Vec3 point =
                    vadd(centre, vscale(n, radius));
                unsigned a =
                    base + ring * TWIG_SIDES + corner;
                mesh->vertices[a] = (Vertex){
                    .position = point,
                    .normal = n,
                    .u = ring * .5f,
                    .v = fmaxf(
                        0,
                        point.y -
                            terrain_display_height(scene,
                                                   point.x,
                                                   point.z)
                    ),
                    .tint = vscale(patch->tint,
                                   .76f + .084f * corner +
                                       .073f * ring)};
                if (ring + 1 < TWIG_RINGS)
                {
                    unsigned next =
                        base + ring * TWIG_SIDES +
                        (corner + 1) % TWIG_SIDES;
                    mesh->indices[index++] = a;
                    mesh->indices[index++] = a + TWIG_SIDES;
                    mesh->indices[index++] = next;
                    mesh->indices[index++] = next;
                    mesh->indices[index++] = a + TWIG_SIDES;
                    mesh->indices[index++] =
                        next + TWIG_SIDES;
                }
            }
        }
    }
}

static bool scatter_meshes (
    Scene *scene,
    Scatter groups[TYPES][MAX_SCATTER],
    const unsigned used[TYPES],
    unsigned cell,
    bool trench
)
{
    static const Material materials[] = {
        MAT_FOLIAGE, MAT_STONE, MAT_TIMBER};
    for (unsigned kind = 0; kind < TYPES; kind++)
    {
        if (used[kind] == 0)
        {
            continue;
        }
        MeshKind id =
            (MeshKind)(MESH_SCATTER + cell * TYPES + kind);
        Mesh *mesh = &scene->meshes[id];
        size_t vertices =
            kind ? CHIP_SIDES + 1 : BLADES * LEAF_VERTICES;
        size_t indices =
            kind ? CHIP_SIDES * 3 : BLADES * LEAF_INDICES;
        bool forked = trench && kind == 2;
        if (forked)
        {
            vertices = TWIG_VERTICES;
            indices = TWIG_INDICES;
        }
        if (!mesh_allocate(mesh,
                           used[kind] * vertices,
                           used[kind] * indices) ||
            !scene_add(scene,
                       (Object){mat_identity(),
                                V3(1, 1, 1),
                                id,
                                materials[kind],
                                false}))
        {
            return false;
        }
        for (unsigned i = 0; i < used[kind]; i++)
        {
            if (forked)
            {
                twig(scene, mesh, &groups[kind][i], i);
            }
            else if (kind)
            {
                chip(mesh,
                     &groups[kind][i],
                     i,
                     kind == 2,
                     trench ? scene : NULL);
            }
            else
            {
                foliage(mesh,
                        &groups[kind][i],
                        i,
                        used[kind],
                        trench ? scene : NULL);
            }
        }
    }
    return true;
}

static bool scatter_cell (
    Scene *scene,
    GroundHeight height,
    unsigned cell_x,
    unsigned cell_z
)
{
    Scatter groups[TYPES][MAX_SCATTER];
    unsigned used[TYPES] = {0};
    unsigned cell = cell_z * GRID + cell_x;
    uint32_t seed = 593u + 104729u * cell;
    for (unsigned iz = 0; iz < TRIALS; iz++)
    {
        for (unsigned ix = 0; ix < TRIALS; ix++)
        {
            float x =
                -19 + (cell_x +
                       (ix + random_unit(&seed)) / TRIALS) *
                          9.5f;
            float z =
                -23 + (cell_z +
                       (iz + random_unit(&seed)) / TRIALS) *
                          8.5f;
            float choice = random_unit(&seed),
                  shape = random_unit(&seed);
            float heading = random_unit(&seed) * 2 * BF_PI;
            if ((fabsf(x) < 4.6f && z > -3.1f &&
                 z < 1.95f) ||
                (x > 3.15f && x < 6.6f && z > .63f &&
                 z < 2.60f))
            {
                continue;
            }
            float y = height(x, z);
            float grade = hypotf(height(x + .17f, z) - y,
                                 height(x, z + .17f) - y) /
                          .17f;
            float patchiness = clampf(
                .47f + .23f * sinf(.81f * x + .57f * z) +
                    .29f * cosf(.34f * x - .93f * z) +
                    .12f * sinf(2.31f * x - 1.2f * z),
                0,
                1
            );
            float tracks =
                fabsf(fabsf(x + .28f * sinf(z * .75f)) - 1);
            float rooted =
                clampf((tracks - .13f) * 3.f, 0, 1) *
                clampf((1.25f - grade) * .95f, 0, 1);
            float growth =
                patchiness * rooted *
                (.36f +
                 .45f * clampf((y + .07f) * 1.4f, 0, 1));
            if (fabsf(x) < 3.3f && z > 1.95f)
            {
                growth *= .18f;
            }
            Vec3 point = V3(x, y, z);
            if (choice < growth)
            {
                Vec3 tint =
                    vmix(V3(.28f, .35f, .16f),
                         V3(.58f, .52f, .28f),
                         clampf(.66f * shape +
                                    .34f * (1 - patchiness),
                                0,
                                1));
                float blade =
                    .098f + .52f * shape * shape *
                                (.46f + patchiness);
                groups[0][used[0]++] = (Scatter){
                    point,
                    tint,
                    blade,
                    blade * (.55f + .31f * patchiness),
                    heading,
                    shape};
            }
            else if (choice > .86f && grade < 1.05f)
            {
                // Broken branches and slivers collect near
                // the scrub and stores.
                bool timber = choice > .975f && z > -13 &&
                              tracks > .3f;
                unsigned kind = timber ? 2 : 1;
                float size = .019f + .146f * shape * shape;
                Vec3 tint = timber
                                ? V3(.42f, .32f, .23f)
                                : vmix(V3(.32f, .29f, .25f),
                                       V3(.58f, .54f, .47f),
                                       shape);
                groups[kind][used[kind]++] =
                    (Scatter){point,
                              tint,
                              size * (timber ? .32f : .55f),
                              size * (timber ? 1.9f : 1.f),
                              heading,
                              shape};
            }
        }
    }
    return scatter_meshes(scene, groups, used, cell, false);
}

bool environment_scatter (
    Scene *scene, GroundHeight height
)
{
    for (unsigned z = 0; z < GRID; z++)
    {
        for (unsigned x = 0; x < GRID; x++)
        {
            if (!scatter_cell(scene, height, x, z))
            {
                return false;
            }
        }
    }
    return true;
}

static bool near_timbers (
    const Scene *scene, Vec3 point
)
{
    for (size_t i = 1; i < scene->count; i++)
    {
        const Object *o = &scene->objects[i];
        if (!o->solid)
        {
            continue;
        }
        const float *m = o->model.m;
        float half_x =
            .5f * (fabsf(m[0]) + fabsf(m[8])) + .12f;
        float half_z =
            .5f * (fabsf(m[2]) + fabsf(m[10])) + .12f;
        if (fabsf(point.x - m[12]) < half_x &&
            fabsf(point.z - m[14]) < half_z &&
            fabsf(point.y - m[13]) <
                .5f * fabsf(m[5]) + .31f)
        {
            return true;
        }
    }
    return false;
}

static bool trench_scatter_cell (
    Scene *scene, unsigned cell_x, unsigned cell_z
)
{
    Scatter groups[TYPES][MAX_SCATTER];
    unsigned used[TYPES] = {0};
    unsigned cell = cell_z * GRID + cell_x;
    uint32_t seed = 55189u + 104729u * cell;
    for (unsigned iz = 0; iz < TRENCH_TRIALS; iz++)
    {
        for (unsigned ix = 0; ix < TRENCH_TRIALS; ix++)
        {
            float x =
                -25 + (cell_x + (ix + random_unit(&seed)) /
                                    TRENCH_TRIALS) *
                          13;
            float z =
                -24 + (cell_z + (iz + random_unit(&seed)) /
                                    TRENCH_TRIALS) *
                          11;
            float choice = random_unit(&seed),
                  shape = random_unit(&seed);
            float heading = random_unit(&seed) * 2 * BF_PI;
            float depth = terrain_trench(x, z);
            Vec3 point = on_ground(scene, V3(x, 0, z), 0);
            float grade = hypotf(terrain_display_height(
                                     scene, x + .16f, z
                                 ) - point.y,
                                 terrain_display_height(
                                     scene, x, z + .16f
                                 ) - point.y) /
                          .16f;
            float cluster = clampf(
                .45f + .25f * sinf(.83f * x + .40f * z) +
                    .22f * cosf(.62f * z - .32f * x) +
                    .19f * sinf(1.67f * z + .9f * x),
                0,
                1
            );
            float wall =
                clampf((grade - .36f) * 1.17f, 0, 1);
            float floor =
                clampf((depth - 1.12f) * 1.1f, 0, 1) *
                (1 - wall);
            float green = cluster * (.23f + .16f * wall) *
                          (1 - .91f * floor);
            float rubble = .17f + .20f * cluster +
                           .23f * wall + .14f * floor;
            float litter = (.033f + .086f * cluster) *
                           (1 - .49f * wall);
            if (choice >= green + rubble + litter ||
                near_timbers(scene, point))
            {
                continue;
            }
            if (choice < green)
            {
                Vec3 tint = vmix(V3(.27f, .34f, .17f),
                                 V3(.58f, .51f, .29f),
                                 shape);
                float length =
                    (.10f + .40f * shape * shape) *
                    (1 - .46f * wall);
                groups[0][used[0]++] =
                    (Scatter){point,
                              tint,
                              length,
                              .51f * length,
                              heading,
                              shape};
            }
            else if (choice < green + rubble)
            {
                Vec3 tint = vmix(V3(.31f, .268f, .218f),
                                 V3(.62f, .563f, .45f),
                                 shape);
                float size = .029f + .123f * shape * shape;
                groups[1][used[1]++] =
                    (Scatter){point,
                              tint,
                              .54f * size,
                              size,
                              heading,
                              shape};
                unsigned crumbs = shape > .64f ? 2 : 1;
                for (unsigned i = 0; i < crumbs; i++)
                {
                    float a = heading + 2.39f * (i + 1);
                    float radius = size * (1.4f + .73f * i);
                    Vec3 crumb = on_ground(
                        scene,
                        vadd(point,
                             V3(radius * cosf(a),
                                0,
                                radius * sinf(a))),
                        0
                    );
                    groups[1][used[1]++] = (Scatter){
                        crumb,
                        vscale(tint, .90f + .06f * i),
                        radius * .116f,
                        radius * .23f,
                        a,
                        1 - shape};
                }
            }
            else
            {
                Vec3 tint = vmix(V3(.29f, .214f, .143f),
                                 V3(.58f, .46f, .324f),
                                 shape);
                float span = (.21f + .48f * shape * shape) *
                             (1 - .42f * wall);
                groups[2][used[2]++] =
                    (Scatter){point,
                              tint,
                              .009f + .017f * shape,
                              span,
                              heading,
                              shape};
            }
        }
    }
    return scatter_meshes(scene, groups, used, cell, true);
}

bool environment_trench_scatter (
    Scene *scene
)
{
    for (unsigned z = 0; z < GRID; z++)
    {
        for (unsigned x = 0; x < GRID; x++)
        {
            if (!trench_scatter_cell(scene, x, z))
            {
                return false;
            }
        }
    }
    return true;
}

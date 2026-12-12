#include "../../include/scene.h"

#include <math.h>

/* Static display meshes share the transform and broad shape
 * of each solid. Contact and support queries continue to
 * read the authored collision mesh. */
MeshKind scene_render_mesh (
    const Scene *s, const Object *o
)
{
    if (o->mesh == MESH_TERRAIN &&
        s->meshes[MESH_TRENCH_DISPLAY].index_count)
    {
        return MESH_TRENCH_DISPLAY;
    }
    if (o->mesh == MESH_TERRAIN &&
        s->meshes[MESH_BANK_DISPLAY].index_count)
    {
        return MESH_BANK_DISPLAY;
    }
    if (s->meshes[MESH_WORN_BOX].index_count &&
        o->material != MAT_DIAGNOSTIC)
    {
        if (o->mesh == MESH_CUBE)
        {
            return o->material == MAT_STONE
                       ? MESH_WORN_STONE
                   : o->material == MAT_METAL
                       ? MESH_WORN_METAL
                       : MESH_WORN_BOX;
        }
        if (o->mesh == MESH_BAG &&
            o->material == MAT_CANVAS)
        {
            float phase = sinf(o->model.m[12] * 3.28f +
                               o->model.m[14] * 1.73f);
            return phase < -.32f  ? MESH_SACK_SLACK
                   : phase > .42f ? MESH_SACK_LOOSE
                                  : MESH_SACK;
        }
        if (o->material == MAT_FOLIAGE &&
            (o->mesh == MESH_PRISM || o->mesh == MESH_BAG))
        {
            return MESH_GRASS;
        }
    }
    return o->mesh;
}

static void grid_cell (
    uint32_t *out, uint32_t a, unsigned stride
)
{
    const uint32_t corners[] = {a,
                                a + 1,
                                a + stride,
                                a + 1,
                                a + stride + 1,
                                a + stride};
    for (int i = 0; i < 6; i++)
    {
        out[i] = corners[i];
    }
}

static bool worn_box (
    Mesh *m, const Mesh *cube, Material material
)
{
    enum
    {
        SIDE = 7
    };
    if (!mesh_allocate(m,
                       6 * SIDE * SIDE,
                       36 * (SIDE - 1) * (SIDE - 1)))
    {
        return false;
    }
    size_t index = 0;
    float rim = material == MAT_METAL ? .012f : .037f;
    const float at[] = {
        0, rim, .13f, .51f, .84f, 1 - rim, 1};
    for (unsigned face = 0; face < 6; face++)
    {
        const Vertex *corners = cube->vertices + face * 4;
        for (unsigned y = 0; y < SIDE; y++)
        {
            for (unsigned x = 0; x < SIDE; x++)
            {
                Vec3 p = vmix(vmix(corners[0].position,
                                   corners[1].position,
                                   at[x]),
                              vmix(corners[3].position,
                                   corners[2].position,
                                   at[x]),
                              at[y]);
                float rad = .5f - rim;
                Vec3 inner = V3(clampf(p.x, -rad, rad),
                                clampf(p.y, -rad, rad),
                                clampf(p.z, -rad, rad));
                Vec3 n = vnormal(vsub(p, inner));
                Vec3 damage = material == MAT_STONE
                                  ? V3(-.46f, .48f, .43f)
                              : material == MAT_METAL
                                  ? V3(.05f, .36f, .50f)
                                  : V3(.47f, .46f, -.19f);
                Vec3 d = vsub(p, damage);
                float damage_size =
                    material == MAT_STONE ? .42f : .19f;
                float chip =
                    expf(-vdot(d, d) *
                         (material == MAT_STONE ? 74 : 38));
                float depth =
                    rim * (.22f + damage_size * chip);
                float wear =
                    .82f * rim +
                    .16f * rim *
                        sinf(19 * p.x + 7 * p.y - 12 * p.z);
                unsigned a = (face * SIDE + y) * SIDE + x;
                m->vertices[a] = (Vertex){
                    .position =
                        vadd(inner,
                             vscale(n, wear - depth)),
                    .normal = vnormal(vsub(
                        n,
                        vscale(vsub(d,
                                    vscale(n, vdot(n, d))),
                               .60f * chip)
                    )),
                    .u = at[x],
                    .v = at[y],
                    .tint = vscale(
                        V3(1, 1, 1),
                        1 - chip * (material == MAT_STONE
                                        ? .12f
                                        : .052f)
                    )};
                if (x + 1 < SIDE && y + 1 < SIDE)
                {
                    grid_cell(m->indices + index, a, SIDE);
                    index += 6;
                }
            }
        }
    }
    return true;
}

static Vec3 sack_point (
    float x, float angle, float sag
)
{
    float edge = powf(fabsf(x), 3.3f);
    float taper = sqrtf(fmaxf(.012f, 1 - edge));
    float crease =
        .025f * sinf(13 * x + 3 * angle) * sinf(2 * angle) +
        .012f * cosf(22 * x + angle);
    float cy = cosf(angle), cz = sinf(angle);
    float end = powf(fabsf(x), 4.f);
    float folded = sag * (.18f + .73f * end) *
                   sinf(8.7f * x + 4 * angle + 1.5f * sag) *
                   cosf(2 * angle);
    float welt =
        expf(-82 * powf(cy - .12f * sinf(5 * x + sag), 2));
    return V3(.5f * x,
              .5f * taper *
                      copysignf(powf(fabsf(cy), .68f), cy) *
                      (1 + crease + folded * .28f) -
                  .035f * (1 - x * x) * cy * cy +
                  sag * (.021f * sinf(5 * x + 2 * angle) -
                         .015f * cosf(3 * angle)),
              .53f * taper *
                      copysignf(powf(fabsf(cz), .69f), cz) *
                      (1 + crease + .065f * welt +
                       folded * .18f) +
                  sag * .026f * sinf(4 * x + angle));
}

static bool sack (
    Mesh *m, float sag
)
{
    enum
    {
        RINGS = 17,
        SIDES = 20
    };
    if (!mesh_allocate(m,
                       RINGS * (SIDES + 1) + 2,
                       6 * SIDES * (RINGS - 1) + 6 * SIDES))
    {
        return false;
    }
    size_t index = 0;
    for (unsigned r = 0; r < RINGS; r++)
    {
        float x = 2.f * r / (RINGS - 1) - 1;
        for (unsigned j = 0; j <= SIDES; j++)
        {
            float t = 2 * BF_PI * j / SIDES;
            Vec3 along =
                vsub(sack_point(x + .001f, t, sag),
                     sack_point(x - .001f, t, sag));
            Vec3 around =
                vsub(sack_point(x, t + .001f, sag),
                     sack_point(x, t - .001f, sag));
            unsigned a = r * (SIDES + 1) + j;
            Vec3 point = sack_point(x, t, sag);
            float welt = expf(
                -82 *
                powf(cosf(t) - .12f * sinf(5 * x + sag), 2)
            );
            m->vertices[a] = (Vertex){
                .position = point,
                .normal = vnormal(vcross(around, along)),
                .u = r / (float)(RINGS - 1),
                .v = j / (float)SIDES,
                .tint =
                    vscale(V3(1, 1, 1), 1 - .13f * welt)};
            if (j < SIDES && r + 1 < RINGS)
            {
                grid_cell(m->indices + index, a, SIDES + 1);
                index += 6;
            }
        }
    }
    for (unsigned end = 0; end < 2; end++)
    {
        unsigned cap = RINGS * (SIDES + 1) + end,
                 base = end * (RINGS - 1) * (SIDES + 1);
        float side = end ? 1 : -1;
        m->vertices[cap] =
            (Vertex){.position = V3(side * .5f, 0, 0),
                     .normal = V3(side, 0, 0),
                     .tint = V3(1, 1, 1)};
        for (unsigned j = 0; j < SIDES; j++)
        {
            m->indices[index++] = cap;
            m->indices[index++] = base + j + (end ? 0 : 1);
            m->indices[index++] = base + j + (end ? 1 : 0);
        }
    }
    return true;
}

/* Bent, two-sided leaves with a dark basal sheath and straw
 * tips. */
static bool grass (
    Mesh *m
)
{
    if (!mesh_allocate(m,
                       GRASS_BLADES * 5,
                       GRASS_BLADES * 18))
    {
        return false;
    }
    for (unsigned i = 0; i < GRASS_BLADES; i++)
    {
        float a = i * 2.39996f,
              h = .42f + .54f * fabsf(sinf(i * 4.78f)),
              r = .36f *
                  sqrtf(fmodf((i + .5f) * .618034f, 1));
        Vec3 out = V3(cosf(a), 0, sinf(a)),
             side = V3(-out.z, 0, out.x);
        Vec3 base = vscale(out, r),
             mid = vadd(base,
                        vadd(vscale(out, .09f * h),
                             V3(0, .54f * h, 0)));
        Vec3 tip =
            vadd(base,
                 vadd(vscale(out, .25f * h), V3(0, h, 0)));
        Vec3 pos[] = {vadd(base, vscale(side, -.027f)),
                      vadd(base, vscale(side, .027f)),
                      vadd(mid, vscale(side, -.019f)),
                      vadd(mid, vscale(side, .019f)),
                      tip};
        Vec3 normal = vnormal(vadd(out, V3(0, .36f, 0)));
        unsigned start = i * 5;
        for (unsigned j = 0; j < 5; j++)
        {
            Vec3 shade = vmix(V3(.54f, .49f, .38f),
                              V3(1.12f, 1.06f, .85f),
                              j * .25f);
            m->vertices[start + j] =
                (Vertex){.position = pos[j],
                         .normal = normal,
                         .tint = shade,
                         .u = (j % 2),
                         .v = j * .25f};
        }
        const unsigned indices[] = {0,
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
        for (int j = 0; j < 18; j++)
        {
            m->indices[i * 18 + j] = start + indices[j];
        }
    }
    return true;
}

bool scene_detail_meshes (
    Scene *s
)
{
    return worn_box(&s->meshes[MESH_WORN_BOX],
                    &s->meshes[MESH_CUBE],
                    MAT_TIMBER) &&
           worn_box(&s->meshes[MESH_WORN_STONE],
                    &s->meshes[MESH_CUBE],
                    MAT_STONE) &&
           worn_box(&s->meshes[MESH_WORN_METAL],
                    &s->meshes[MESH_CUBE],
                    MAT_METAL) &&
           sack(&s->meshes[MESH_SACK], .65f) &&
           sack(&s->meshes[MESH_SACK_SLACK], -.82f) &&
           sack(&s->meshes[MESH_SACK_LOOSE], 1.37f) &&
           grass(&s->meshes[MESH_GRASS]);
}

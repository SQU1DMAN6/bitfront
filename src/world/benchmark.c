#include "../../include/scene.h"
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

static bool bank_mesh (
    Mesh *m
)
{
    enum
    {
        N = 121
    };
    if (!mesh_allocate(m, N * N, 6 * (N - 1) * (N - 1)))
    {
        return false;
    }
    size_t index = 0;
    for (unsigned z = 0; z < N; z++)
    {
        for (unsigned x = 0; x < N; x++)
        {
            float px = (x - 60.f) * .35f,
                  pz = (z - 74.f) * .35f,
                  y = bank_height(px, pz);
            Vec3 normal =
                vnormal(V3(bank_height(px - .04f, pz) -
                               bank_height(px + .04f, pz),
                           .08f,
                           bank_height(px, pz - .04f) -
                               bank_height(px, pz + .04f)));
            unsigned a = z * N + x;
            float green = clampf((y - .08f) * .95f, 0, 1);
            m->vertices[a] = (Vertex){
                .position = V3(px, y, pz),
                .normal = normal,
                .u = px,
                .v = pz,
                .tint = vmix(V3(.43f, .34f, .263f),
                             V3(.39f, .393f, .242f),
                             green)};
            if (x + 1 < N && z + 1 < N)
            {
                const unsigned face[] = {a,
                                         a + N,
                                         a + 1,
                                         a + 1,
                                         a + N,
                                         a + N + 1};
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

bool scene_weathered (
    Scene *s
)
{
    if (!scene_benchmark(s) || !scene_detail_meshes(s) ||
        !bank_mesh(&s->meshes[MESH_TERRAIN]))
    {
        return false;
    }
    s->objects[0] = (Object){mat_identity(),
                             V3(1, 1, 1),
                             MESH_TERRAIN,
                             MAT_MUD,
                             true};
    uint32_t seed = 593;
    for (int i = 0; i < 320; i++)
    {
        float x = (random_fraction(&seed) - .5f) * 37,
              z = -15 + random_fraction(&seed) * 22;
        if ((fabsf(x) < 3.9f && z > -4) ||
            (z > 0 && fabsf(x) < 4.9f))
        {
            continue;
        }
        float h = .18f + .66f * random_fraction(&seed);
        Mat4 model = mat_mul(
            mat_translate(
                V3(x, bank_height(x, z) - .04f, z)
            ),
            mat_mul(mat_rotation(
                        V3(0, 1, 0),
                        6.28f * random_fraction(&seed)
                    ),
                    mat_scale(V3(h * 1.8f, h, h * 1.8f)))
        );
        if (!scene_add(s,
                       (Object){
                           model,
                           vmix(V3(.33f, .36f, .18f),
                                V3(.57f, .51f, .27f),
                                random_fraction(&seed)),
                           MESH_GRASS,
                           MAT_FOLIAGE,
                           false}))
        {
            return false;
        }
    }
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
            mat_mul(mat_translate(centre),
                    mat_scale(V3(.195f, .89f, .032f)))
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
    return true;
}

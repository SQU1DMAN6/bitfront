#include "../../include/log.h"
#include "environment.h"
#include "terrain.h"

#include <math.h>

static const Vec3 timber = {.32f, .22f, .14f};
static const Vec3 canvas = {.56f, .50f, .32f};

static bool place (
    Scene *scene,
    MeshKind mesh,
    Material material,
    Vec3 colour,
    Vec3 position,
    Vec3 size,
    float yaw,
    bool solid
)
{
    Mat4 model =
        mat_mul(mat_translate(position),
                mat_mul(mat_rotation(V3(0, 1, 0), yaw),
                        mat_scale(size)));
    return scene_add(
        scene,
        (Object){model, colour, mesh, material, solid}
    );
}

static bool box (
    Scene *s,
    Vec3 position,
    Vec3 size,
    float yaw,
    bool solid
)
{
    return place(s,
                 MESH_CUBE,
                 MAT_TIMBER,
                 timber,
                 position,
                 size,
                 yaw,
                 solid);
}

static bool bag_barrier (
    Scene *s, float x, float z, float yaw, int rows
)
{
    float floor = terrain_height(x, z);
    Mat4 frame = mat_mul(mat_translate(V3(x, floor, z)),
                         mat_rotation(V3(0, 1, 0), yaw));
    for (int row = 0; row < rows; row++)
    {
        for (int i = -2; i <= 2; i++)
        {
            float offset = i * .53f + .09f * (row % 2);
            Vec3 shade = vscale(
                canvas,
                .89f + .06f * (float)((i + 2 + row) % 3)
            );
            Vec3 centre = mat_point(
                frame,
                V3(offset, .13f + row * .235f, .024f * i)
            );
            if (!place(s,
                       MESH_BAG,
                       MAT_CANVAS,
                       shade,
                       centre,
                       V3(.68f, .30f, .47f),
                       yaw + .07f * i,
                       true))
            {
                return false;
            }
        }
    }
    return true;
}

static bool sandbags (
    Scene *s
)
{
    if (!bag_barrier(s, 0, 5.6f, 0, 2) ||
        !bag_barrier(s, -11.65f, -2, BF_PI / 2, 5))
    {
        return false;
    }
    for (int i = 0; i < 7; i++)
    {
        float x = 7.8f + i * .64f,
              z_edge = -4.4f + .12f * sinf((float)i);
        if (!place(s,
                   MESH_BAG,
                   MAT_CANVAS,
                   canvas,
                   V3(x,
                      terrain_height(x, z_edge) + .13f,
                      z_edge),
                   V3(.74f, .31f, .49f),
                   .12f,
                   true))
        {
            return false;
        }
    }
    return true;
}

static bool bracing (
    Scene *s
)
{
    for (int i = 0; i < 13; i++)
    {
        float z = 13 - i * 1.09f;
        for (int side = -1; side <= 1; side += 2)
        {
            float x = side * 1.26f;
            float y = terrain_height(side * 1.12f, z);
            if (!box(s,
                     V3(x, y + .71f, z),
                     V3(.15f, 1.6f, .16f),
                     .03f * side,
                     true))
            {
                return false;
            }
            for (int row = 0; row < 3; row++)
            {
                Vec3 p = V3(x + side * .09f,
                            y + .32f + row * .30f,
                            z - .49f);
                if (!box(
                        s, p, V3(.10f, .23f, 1.02f), 0, true
                    ))
                {
                    return false;
                }
            }
        }
        float floor = terrain_height(-.58f, z);
        if (!box(s,
                 V3(-.58f, floor + .012f, z),
                 V3(.65f, .045f, .27f),
                 .09f,
                 false))
        {
            return false;
        }
    }
    return true;
}

static bool bunker (
    Scene *s, float x, float z, float yaw
)
{
    float y = terrain_height(x, z);
    Mat4 frame = mat_mul(mat_translate(V3(x, y, z)),
                         mat_rotation(V3(0, 1, 0), yaw));
    for (int side = -1; side <= 1; side += 2)
    {
        for (int i = 0; i < 6; i++)
        {
            Vec3 p = mat_point(
                frame,
                V3((i - 2.5f) * .53f, .92f, side * 1.12f)
            );
            if (!box(
                    s, p, V3(.55f, 1.98f, .18f), yaw, true
                ))
            {
                return false;
            }
        }
        if (!box(s,
                 mat_point(frame,
                           V3(0, 1.79f, side * .98f)),
                 V3(3.5f, .19f, .21f),
                 yaw,
                 true))
        {
            return false;
        }
    }
    for (int i = 0; i < 8; i++)
    {
        float plank = (i - 3.5f) * .44f;
        if (!box(s,
                 mat_point(frame, V3(plank, 2.10f, 0)),
                 V3(.45f, .32f, 2.74f),
                 yaw,
                 true))
        {
            return false;
        }
    }
    return place(s,
                 MESH_CUBE,
                 MAT_EARTH,
                 V3(.46f, .41f, .29f),
                 V3(x, y + 2.34f, z),
                 V3(3.17f, .22f, 2.48f),
                 yaw,
                 true);
}

static bool bunker_aprons (
    Scene *s, float x, float z, float yaw
)
{
    const float width = 3.46f, near = 1.16f, far = 2.57f;
    const float thickness = .062f;
    float roof = terrain_height(x, z) + 2.45f;
    Mat4 frame = mat_mul(mat_translate(V3(x, 0, z)),
                         mat_rotation(V3(0, 1, 0), yaw));
    for (int side = -1; side <= 1; side += 2)
    {
        float bank = INFINITY;
        for (int across = -3; across <= 3; across++)
        {
            Vec3 tip = mat_point(
                frame, V3(width * across / 6, 0, side * far)
            );
            bank =
                fminf(bank, terrain_height(tip.x, tip.z));
        }
        bank -= .065f;
        float span = side * (far - near),
              rise = bank - roof;
        float pitch = atan2f(-rise, far - near) * side;
        Vec3 centre = V3(0,
                         .5f * (bank + roof) -
                             .5f * thickness * cosf(pitch),
                         side * near + .5f * span -
                             .5f * thickness * sinf(pitch));
        Mat4 model = mat_mul(
            frame,
            mat_mul(
                mat_translate(centre),
                mat_mul(mat_rotation(V3(1, 0, 0), pitch),
                        mat_scale(V3(width,
                                     thickness,
                                     hypotf(span, rise))))
            )
        );
        if (!scene_add(s,
                       (Object){model,
                                V3(.55f, .55f, .52f),
                                MESH_CUBE,
                                MAT_METAL,
                                true}))
        {
            return false;
        }
    }
    return true;
}

static bool shrubs (
    Scene *s
)
{
    const Vec3 shrubs[] = {{12, 0, -10},
                           {19, 0, 5},
                           {-10, 0, 8},
                           {-18, 0, -13},
                           {25, 0, -19},
                           {22, 0, 16}};
    for (size_t i = 0;
         i < sizeof(shrubs) / sizeof(shrubs[0]);
         i++)
    {
        Vec3 p = shrubs[i];
        p.y = terrain_height(p.x, p.z);
        for (int layer = 0; layer < 3; layer++)
        {
            float width = 1 - layer * .22f;
            if (!place(s,
                       MESH_PRISM,
                       MAT_FOLIAGE,
                       V3(.29f, .38f, .20f),
                       vadd(p, V3(0, layer * .26f, 0)),
                       V3(width, 1.1f, width * .83f),
                       .5f * (float)(i + layer),
                       false))
            {
                return false;
            }
        }
    }
    return true;
}

bool scene_trench (
    Scene *scene
)
{
    scene->spawn = V3(0, terrain_height(0, 10.6f), 10.6f);
    bool ready =
        mesh_cube(&scene->meshes[MESH_CUBE], V3(1, 1, 1)) &&
        mesh_prism(&scene->meshes[MESH_PRISM]) &&
        mesh_plane(&scene->meshes[MESH_PLANE]) &&
        mesh_bag(&scene->meshes[MESH_BAG]) &&
        terrain_mesh(&scene->meshes[MESH_TERRAIN]) &&
        scene_add(scene,
                  (Object){mat_identity(),
                           V3(1, 1, 1),
                           MESH_TERRAIN,
                           MAT_EARTH,
                           true}) &&
        sandbags(scene) && bracing(scene) &&
        bunker(scene, -8, -2, 0) &&
        bunker(scene, 2.3f, -15, BF_PI / 2) &&
        bunker_aprons(scene, -8, -2, 0) &&
        bunker_aprons(scene, 2.3f, -15, BF_PI / 2) &&
        shrubs(scene) && scene_detail_meshes(scene) &&
        terrain_display_meshes(scene) &&
        environment_trench_scatter(scene);
    if (ready)
    {
        bf_log("world",
               "Fictional trench generated objects=%zu "
               "spawn=(%.3f, %.3f, %.3f)",
               scene->count,
               scene->spawn.x,
               scene->spawn.y,
               scene->spawn.z);
    }
    return ready;
}

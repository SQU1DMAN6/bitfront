#include "../../include/battlefield.h"
#include "battlefield_internal.h"

#include <math.h>
#include <stdlib.h>

static const Vec3 wood = {.40f, .32f, .24f},
                  pale_wood = {.53f, .46f, .34f},
                  masonry = {.57f, .53f, .47f},
                  steel = {.37f, .42f, .42f},
                  rust = {.46f, .30f, .22f},
                  concrete = {.56f, .54f, .49f};

static bool box (
    Scene *s, Material mat, Vec3 pos, Vec3 size, Vec3 colour
)
{
    return battlefield_piece(
        s, MESH_CUBE, mat, pos, size, 0, colour, true
    );
}

static bool trim (
    Scene *s,
    Material mat,
    Vec3 pos,
    Vec3 size,
    float yaw,
    Vec3 colour
)
{
    return battlefield_piece(
        s, MESH_CUBE, mat, pos, size, yaw, colour, false
    );
}

static bool trench_lining (
    Scene *s, int side
)
{
    Vec3 sacks = side > 0 ? V3(.56f, .50f, .35f)
                          : V3(.49f, .47f, .37f);
    for (int x = -18; x <= 18; x++)
    {
        float z = battlefield_centreline(x, side);
        for (int wall = -1; wall <= 1; wall += 2)
        {
            if ((wall == -1 && abs(x + 6) < 4) ||
                (wall == 1 && (abs(x - 11) < 3 ||
                               abs(x - 5 * side) < 4)))
            {
                continue;
            }
            float edge = z + side * wall * 1.62f;
            Vec3 panel =
                side < 0 && x % 5 < 2 ? steel : wood;
            Material mat = side < 0 && x % 5 < 2
                               ? MAT_METAL
                               : MAT_TIMBER;
            if (!box(s,
                     mat,
                     V3(x, -.77f, edge),
                     V3(1.10f, 1.66f, .18f),
                     panel) ||
                !trim(s,
                      MAT_TIMBER,
                      V3(x - .31f,
                         -.69f,
                         edge - side * wall * .11f),
                      V3(.10f, 1.63f, .11f),
                      0,
                      pale_wood))
            {
                return false;
            }
            if (x % 12 > 3)
            {
                continue;
            }
            for (unsigned row = 0; row < 2; row++)
            {
                for (int bag = 0; bag < 2; bag++)
                {
                    if (!battlefield_piece(
                            s,
                            MESH_BAG,
                            MAT_CANVAS,
                            V3(x + bag * .50f - .33f +
                                   row * .13f,
                               .17f + row * .15f,
                               edge + wall * side * .09f),
                            V3(.56f, .19f, .39f),
                            .12f * sinf(x + bag + row),
                            vscale(sacks,
                                   .91f + bag * .10f),
                            false
                        ))
                    {
                        return false;
                    }
                }
            }
        }
        if (x % 7 < 2 &&
            !trim(s,
                  MAT_TIMBER,
                  V3(x, battlefield_height(x, z) - .01f, z),
                  V3(.40f, .09f, 1.65f),
                  .035f * sinf(x),
                  wood))
        {
            return false;
        }
    }
    return box(s,
               MAT_TIMBER,
               V3(-14,
                  -1.27f,
                  battlefield_centreline(-14, side)),
               V3(2.2f, .46f, .70f),
               pale_wood) &&
           box(s,
               MAT_TIMBER,
               V3(16,
                  -1.28f,
                  battlefield_centreline(16, side)),
               V3(1.2f, .47f, .75f),
               wood);
}

static bool dugout (
    Scene *s, int side
)
{
    float x = side * 5.f, z = side * 79.8f;
    Material wall = side > 0 ? MAT_TIMBER : MAT_STONE;
    Vec3 colour = side > 0 ? wood : masonry;
    for (int edge = -1; edge <= 1; edge += 2)
    {
        if (!box(s,
                 wall,
                 V3(x + edge * 2.02f, -.54f, z),
                 V3(.24f, 2.20f, 4.60f),
                 colour))
        {
            return false;
        }
    }
    if (!box(s,
             wall,
             V3(x, -.53f, z + 2.15f * side),
             V3(4.2f, 2.20f, .23f),
             colour) ||
        !trim(s,
              MAT_TIMBER,
              V3(x, battlefield_height(x, z) - .091f, z),
              V3(4.25f, .22f, 4.70f),
              0,
              pale_wood) ||
        !box(s,
             wall,
             V3(x, .70f, z),
             V3(4.75f, .41f, 4.97f),
             colour) ||
        !box(s,
             MAT_TIMBER,
             V3(x + 1.52f, -1.17f, z),
             V3(.52f, .62f, 2.7f),
             wood))
    {
        return false;
    }
    for (int beam = -2; beam <= 2; beam++)
    {
        if (!trim(s,
                  MAT_TIMBER,
                  V3(x, .39f, z + beam * .90f),
                  V3(4.36f, .19f, .18f),
                  0,
                  pale_wood))
        {
            return false;
        }
    }
    return trim(s,
                MAT_METAL,
                V3(x, .46f, z - 2.53f * side),
                V3(2.28f, .21f, .04f),
                0,
                side > 0 ? V3(.37f, .47f, .53f) : rust);
}

static bool apron (
    Scene *s, float x, int side
)
{
    Mat4 slope = mat_mul(
        mat_translate(V3(x, .23f, side * 7.f)),
        mat_mul(mat_rotation(V3(1, 0, 0), side * .119f),
                mat_scale(V3(2.46f, .103f, 1.25f)))
    );
    return scene_add(
        s,
        (Object){
            slope, concrete, MESH_CUBE, MAT_STONE, true}
    );
}

static bool depot (
    Scene *s
)
{
    /* South loading entrance and a north exit flank the
       central yard. The missing roof leaves the shell open.
     */
    if (!apron(s, 5, 1) || !apron(s, .94f, -1) ||
        !box(s,
             MAT_STONE,
             V3(5, .23f, 0),
             V3(13, .24f, 13),
             concrete) ||
        !box(s,
             MAT_STONE,
             V3(11.3f, 1.65f, 0),
             V3(.42f, 2.65f, 13),
             masonry) ||
        !box(s,
             MAT_STONE,
             V3(-1.3f, 1.77f, -3.8f),
             V3(.40f, 2.89f, 5.7f),
             masonry) ||
        !box(s,
             MAT_STONE,
             V3(-1.3f, .91f, 3.8f),
             V3(.40f, 1.15f, 5.45f),
             masonry) ||
        !box(s,
             MAT_STONE,
             V3(9.23f, 1.86f, 6.30f),
             V3(4.5f, 3.10f, .45f),
             masonry) ||
        !box(s,
             MAT_STONE,
             V3(.42f, 1.86f, 6.30f),
             V3(3.65f, 3.10f, .45f),
             masonry) ||
        !box(s,
             MAT_STONE,
             V3(6.86f, 1.48f, -6.28f),
             V3(8.9f, 2.25f, .43f),
             masonry) ||
        !box(s,
             MAT_TIMBER,
             V3(4.62f, 3.40f, 6.32f),
             V3(5.05f, .31f, .47f),
             wood) ||
        !box(s,
             MAT_METAL,
             V3(8.55f, 3.71f, -1.0f),
             V3(5.7f, .25f, 11.75f),
             steel) ||
        !box(s,
             MAT_STONE,
             V3(7.48f, .57f, 5.72f),
             V3(.98f, .52f, .59f),
             concrete))
    {
        return false;
    }
    for (int i = 0; i < 7; i++)
    {
        float z = -5.9f + 1.96f * i;
        if (!trim(s,
                  MAT_TIMBER,
                  V3(7.74f, 3.46f, z),
                  V3(7.55f, .22f, .19f),
                  .05f * sinf(i * 3.1f),
                  pale_wood))
        {
            return false;
        }
        if (!trim(s,
                  MAT_METAL,
                  V3(11.55f, 1.44f, z),
                  V3(.09f, 2.48f, .14f),
                  0,
                  rust))
        {
            return false;
        }
    }
    for (int i = 0; i < 18; i++)
    {
        float x = 5.83f + .307f * i;
        if (!trim(s,
                  MAT_METAL,
                  V3(x, 3.854f, -1),
                  V3(.069f, .055f, 11.72f),
                  0,
                  i % 5 == 0 ? rust : steel))
        {
            return false;
        }
    }
    for (int i = 0; i < 5; i++)
    {
        float z = -5.14f + 1.94f * i;
        if (!trim(s,
                  MAT_STONE,
                  V3(11.47f, .49f + i * .019f, z),
                  V3(.20f, .45f, 1.84f),
                  0,
                  concrete) ||
            !trim(s,
                  MAT_METAL,
                  V3(11.53f, 2.75f, z),
                  V3(.13f, .12f, 1.58f),
                  0,
                  rust))
        {
            return false;
        }
    }
    for (int i = 0; i < 25; i++)
    {
        float x =
            .3f + sinf(i * 4.32f) * 1.2f + (i % 3) * .54f;
        float z = 3.02f + cosf(i * 5.72f) * 2.08f;
        if (!battlefield_piece(
                s,
                MESH_WORN_STONE,
                MAT_STONE,
                V3(x, .35f + (i % 4) * .035f, z),
                V3(.42f, .13f + (i % 3) * .08f, .31f),
                i * .61f,
                vscale(masonry, .80f + (i % 5) * .06f),
                false
            ))
        {
            return false;
        }
    }
    return trim(s,
                MAT_METAL,
                V3(8.84f, 2.80f, 6.55f),
                V3(3.0f, .47f, .045f),
                0,
                rust) &&
           trim(s,
                MAT_CANVAS,
                V3(8.84f, 2.80f, 6.58f),
                V3(1.36f, .16f, .03f),
                0,
                V3(.77f, .65f, .40f));
}

static bool annex (
    Scene *s, float x, float z, bool siding
)
{
    Material wall = siding ? MAT_TIMBER : MAT_STONE;
    Vec3 colour = siding ? pale_wood : masonry;
    float y = battlefield_height(x, z);
    return box(s,
               MAT_STONE,
               V3(x, y, z),
               V3(5.05f, .26f, 4.5f),
               concrete) &&
           box(s,
               wall,
               V3(x - 2.34f, y + 1.27f, z),
               V3(.25f, 2.6f, 4.42f),
               colour) &&
           box(s,
               wall,
               V3(x + 2.34f, y + 1.27f, z),
               V3(.25f, 2.6f, 4.42f),
               colour) &&
           box(s,
               wall,
               V3(x, y + 1.27f, z - 2.12f),
               V3(4.8f, 2.6f, .25f),
               colour) &&
           box(s,
               wall,
               V3(x - 1.55f, y + 1.27f, z + 2.11f),
               V3(1.48f, 2.6f, .25f),
               colour) &&
           box(s,
               wall,
               V3(x + 1.55f, y + 1.27f, z + 2.11f),
               V3(1.48f, 2.6f, .25f),
               colour) &&
           box(s,
               MAT_METAL,
               V3(x, y + 2.63f, z),
               V3(5.22f, .22f, 4.90f),
               siding ? rust : steel);
}

static bool loading_yard (
    Scene *s
)
{
    /* Detached loading block and fractured raised service
     * slab. */
    return box(s,
               MAT_STONE,
               V3(3.84f, .39f, 10.2f),
               V3(2.25f, .49f, .69f),
               concrete) &&
           box(s,
               MAT_TIMBER,
               V3(3.84f, .592f, 10.2f),
               V3(2.28f, .10f, .71f),
               wood) &&
           box(s,
               MAT_STONE,
               V3(9.88f, .40f, 10.0f),
               V3(2.05f, .70f, 2.40f),
               masonry) &&
           box(s,
               MAT_STONE,
               V3(10.68f, .24f, 12.30f),
               V3(1.08f, .41f, 2.33f),
               masonry) &&
           box(s,
               MAT_STONE,
               V3(-16, -.02f, 22.0f),
               V3(3.4f, .91f, .44f),
               masonry) &&
           trim(s,
                MAT_METAL,
                V3(3.85f, .43f, 10.56f),
                V3(1.78f, .14f, .03f),
                0,
                V3(.56f, .43f, .29f));
}

static bool water_tower (
    Scene *s
)
{
    const float x = 12.4f, z = -12.4f;
    for (int i = 0; i < 4; i++)
    {
        Vec3 pos = V3(x + (i % 2 ? 1 : -1),
                      2.20f,
                      z + (i < 2 ? 1 : -1));
        if (!box(s,
                 MAT_METAL,
                 pos,
                 V3(.20f, 4.7f, .20f),
                 rust))
        {
            return false;
        }
    }
    return box(s,
               MAT_METAL,
               V3(x, 4.38f, z),
               V3(2.95f, .20f, 2.80f),
               steel) &&
           box(s,
               MAT_METAL,
               V3(x, 5.44f, z),
               V3(2.64f, 2.0f, 2.44f),
               rust) &&
           box(s,
               MAT_METAL,
               V3(x, 6.50f, z),
               V3(2.83f, .24f, 2.63f),
               steel);
}

bool battlefield_structures (
    Scene *s
)
{
    return trench_lining(s, 1) && trench_lining(s, -1) &&
           dugout(s, 1) && dugout(s, -1) && depot(s) &&
           annex(s, -13, 1, false) &&
           annex(s, 10, 43, true) &&
           annex(s, -18, -36, true) && loading_yard(s) &&
           water_tower(s);
}

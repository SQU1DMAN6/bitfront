#include "../../include/character.h"

#include <math.h>
#include <stdlib.h>

typedef struct
{
    float y, width, depth, z, blend;
} Ring;

typedef struct
{
    Mesh *mesh;
    Vec3 joint[CHARACTER_BONES];
    size_t vertices, indices;
    unsigned a, b;
} Tailor;

void character_bind (
    Vec3 joint[CHARACTER_BONES]
)
{
    const RigSegment *rig = rig_segments();
    joint[PELVIS] = V3(0, 0, 0);
    for (unsigned i = 1; i < RIG_BODY_COUNT; i++)
    {
        joint[i] =
            vadd(joint[rig[i].parent], rig[i].attachment);
    }
    joint[LEFT_GLOVE] =
        vadd(joint[LEFT_FOREARM], V3(0, -.247f, 0));
    joint[RIGHT_GLOVE] =
        vadd(joint[RIGHT_FOREARM], V3(0, -.247f, 0));
}

static bool tube (
    Tailor *t,
    const Ring *rows,
    unsigned count,
    unsigned sides,
    Vec3 centre,
    float corners,
    Vec3 colour
)
{
    if (t->vertices + count * (sides + 1) >
            t->mesh->vertex_count ||
        t->indices + 6 * (count - 1) * sides >
            t->mesh->index_count)
    {
        return false;
    }
    unsigned first = t->vertices;
    for (unsigned row = 0; row < count; row++)
    {
        Ring r = rows[row];
        Ring before = rows[row ? row - 1 : row],
             after = rows[row + (row + 1 < count)];
        for (unsigned face = 0; face <= sides; face++)
        {
            float a = 2 * BF_PI * face / sides, c = cosf(a),
                  s = sinf(a);
            float rx =
                copysignf(powf(fabsf(c), corners), c);
            float rz =
                copysignf(powf(fabsf(s), corners), s);
            Vec3 p = vadd(
                centre,
                V3(rx * r.width, r.y, rz * r.depth + r.z)
            );
            float dy = after.y - before.y;
            Vec3 rise =
                V3(rx * (after.width - before.width),
                   dy,
                   rz * (after.depth - before.depth) +
                       after.z - before.z);
            Vec3 circle = V3(-s * r.width, 0, c * r.depth);
            Vec3 normal = vnormal(vcross(rise, circle));
            float fold =
                .93f +
                .07f * sinf(.37f * row +
                            (float)(face % sides) * 2.55f);
            t->mesh->vertices[t->vertices] =
                (Vertex){.position = p,
                         .normal = normal,
                         .u = face / (float)sides,
                         .v = r.y + centre.y,
                         .tint = vscale(colour, fold)};
            if (t->mesh->skin)
            {
                t->mesh->skin[t->vertices] =
                    (SkinWeight){{t->a, t->b}, r.blend};
            }
            t->vertices++;
            if (row + 1 == count || face == sides)
            {
                continue;
            }
            unsigned at = first + row * (sides + 1) + face,
                     above = at + sides + 1;
            const unsigned quad[] = {at,
                                     above,
                                     at + 1,
                                     at + 1,
                                     above,
                                     above + 1};
            for (unsigned k = 0; k < 6; k++)
            {
                t->mesh->indices[t->indices++] = quad[k];
            }
        }
    }
    return true;
}

static bool pad (
    Tailor *t,
    unsigned bone,
    Vec3 offset,
    Vec3 full,
    Vec3 colour,
    float corners
)
{
    float y = full.y * .5f, w = full.x * .5f,
          d = full.z * .5f;
    const Ring rows[] = {
        {-y, .001f, .001f, 0, 0},
        {-y * .99f, w * .73f, d * .73f, 0, 0},
        {-y * .68f, w, d, 0, 0},
        {y * .67f, w, d, 0, 0},
        {y * .99f, w * .75f, d * .75f, 0, 0},
        {y, .001f, .001f, 0, 0}};
    t->a = t->b = bone;
    Vec3 centre = t->mesh->skin
                      ? vadd(t->joint[bone], offset)
                      : offset;
    return tube(t,
                rows,
                sizeof rows / sizeof *rows,
                12,
                centre,
                corners,
                colour);
}

static bool clothes (
    Tailor *t
)
{
    const Ring hips[] = {{-.129f, .023f, .024f, 0, 0},
                         {-.100f, .149f, .084f, 0, 0},
                         {-.014f, .168f, .101f, .013f, 0},
                         {.093f, .159f, .100f, 0, .36f},
                         {.159f, .151f, .098f, 0, 1},
                         {.267f, .161f, .104f, -.007f, 1},
                         {.334f, .162f, .112f, 0, 1}};
    t->a = PELVIS;
    t->b = LOWER_TORSO;
    if (!tube(t,
              hips,
              sizeof hips / sizeof *hips,
              18,
              t->joint[PELVIS],
              .78f,
              V3(.95f, 1, .93f)))
    {
        return false;
    }
    const Ring chest[] = {{-.027f, .164f, .112f, 0, 0},
                          {.021f, .164f, .101f, 0, .36f},
                          {.097f, .175f, .112f, 0, 1},
                          {.172f, .187f, .112f, -.009f, 1},
                          {.222f, .175f, .101f, 0, 1},
                          {.270f, .120f, .080f, 0, 1},
                          {.300f, .062f, .061f, 0, 1}};
    t->a = LOWER_TORSO;
    t->b = UPPER_TORSO;
    if (!tube(t,
              chest,
              sizeof chest / sizeof *chest,
              18,
              t->joint[UPPER_TORSO],
              .79f,
              V3(1, 1, 1)))
    {
        return false;
    }
    const Ring leg[] = {
        {-.757f, .043f, .047f, 0, 1},
        {-.689f, .051f, .051f, 0, 1},
        {-.583f, .055f, .056f, 0, 1},
        {-.474f, .063f, .056f, 0, 1},
        {-.412f, .065f, .061f, .002f, .81f},
        {-.374f, .073f, .065f, -.003f, .41f},
        {-.322f, .070f, .064f, 0, .09f},
        {-.235f, .078f, .075f, .004f, 0},
        {-.139f, .091f, .085f, 0, 0},
        {-.056f, .092f, .091f, -.003f, 0},
        {.025f, .091f, .087f, .004f, 0},
        {.080f, .031f, .034f, 0, 0}};
    for (unsigned side = 0; side < 2; side++)
    {
        unsigned thigh = side ? RIGHT_THIGH : LEFT_THIGH;
        t->a = thigh;
        t->b = thigh + 1;
        if (!tube(t,
                  leg,
                  sizeof leg / sizeof *leg,
                  16,
                  t->joint[thigh],
                  .89f,
                  V3(1, 1, .95f)))
        {
            return false;
        }
    }
    return true;
}

static bool sleeves (
    Tailor *t
)
{
    const Ring sleeve[] = {
        {-.544f, .033f, .035f, 0, 1},
        {-.515f, .043f, .039f, 0, 1},
        {-.457f, .041f, .039f, 0, 1},
        {-.365f, .049f, .050f, -.001f, 1},
        {-.316f, .052f, .051f, -.004f, .78f},
        {-.285f, .049f, .049f, 0, .5f},
        {-.244f, .054f, .050f, .001f, .11f},
        {-.177f, .055f, .055f, 0, 0},
        {-.079f, .065f, .061f, 0, 0},
        {-.018f, .069f, .061f, 0, 0},
        {.022f, .060f, .058f, 0, 0},
        {.057f, .014f, .014f, 0, 0}};
    for (unsigned side = 0; side < 2; side++)
    {
        t->a = side ? RIGHT_ARM : LEFT_ARM;
        t->b = t->a + 1;
        if (!tube(t,
                  sleeve,
                  sizeof sleeve / sizeof *sleeve,
                  16,
                  t->joint[t->a],
                  .83f,
                  V3(1, 1, .96f)))
        {
            return false;
        }
    }
    return true;
}

static bool webbing (
    Tailor *t
)
{
    const Vec3 drab = V3(.39f, .38f, .27f),
               dark = V3(.30f, .31f, .23f),
               khaki = V3(.49f, .45f, .34f);
    if (!pad(t,
             UPPER_TORSO,
             V3(0, .126f, -.092f),
             V3(.305f, .244f, .107f),
             drab,
             .52f) ||
        !pad(t,
             UPPER_TORSO,
             V3(0, .133f, .086f),
             V3(.314f, .244f, .099f),
             drab,
             .55f) ||
        !pad(t,
             PELVIS,
             V3(0, .056f, 0),
             V3(.343f, .055f, .220f),
             dark,
             .61f) ||
        !pad(t,
             UPPER_TORSO,
             V3(.035f, .123f, .151f),
             V3(.213f, .294f, .131f),
             dark,
             .50f))
    {
        return false;
    }
    for (int side = -1; side <= 1; side += 2)
    {
        if (!pad(t,
                 UPPER_TORSO,
                 V3(side * .114f, .218f, .004f),
                 V3(.069f, .133f, .261f),
                 dark,
                 .50f) ||
            !pad(t,
                 UPPER_TORSO,
                 V3(side * .153f, .093f, 0),
                 V3(.115f, .112f, .205f),
                 dark,
                 .48f) ||
            !pad(t,
                 side > 0 ? RIGHT_THIGH : LEFT_THIGH,
                 V3(side * .052f, -.172f, .007f),
                 V3(.105f, .172f, .118f),
                 khaki,
                 .47f) ||
            !pad(t,
                 HEAD,
                 V3(side * .084f, .103f, .008f),
                 V3(.029f, .092f, .093f),
                 dark,
                 .57f))
        {
            return false;
        }
    }
    for (int pouch = -1; pouch <= 1; pouch++)
    {
        if (!pad(t,
                 UPPER_TORSO,
                 V3(pouch * .083f, .063f, -.161f),
                 V3(.075f, .129f, .066f),
                 drab,
                 .43f) ||
            !pad(t,
                 UPPER_TORSO,
                 V3(pouch * .083f, .110f, -.180f),
                 V3(.071f, .035f, .055f),
                 khaki,
                 .49f))
        {
            return false;
        }
    }
    return true;
}

static bool kit (
    Tailor *t
)
{
    const Vec3 rubber = V3(.22f, .217f, .189f),
               khaki = V3(.41f, .406f, .32f),
               glass = V3(.16f, .22f, .235f);
    if (!pad(t,
             HEAD,
             V3(0, .178f, .008f),
             V3(.207f, .132f, .230f),
             khaki,
             .83f) ||
        !pad(t,
             HEAD,
             V3(0, .145f, -.063f),
             V3(.197f, .041f, .137f),
             khaki,
             .70f) ||
        !pad(t,
             HEAD,
             V3(0, .093f, -.084f),
             V3(.161f, .041f, .072f),
             rubber,
             .55f) ||
        !pad(t,
             HEAD,
             V3(-.041f, .094f, -.119f),
             V3(.071f, .028f, .020f),
             glass,
             .52f) ||
        !pad(t,
             HEAD,
             V3(.041f, .094f, -.119f),
             V3(.071f, .028f, .020f),
             glass,
             .52f))
    {
        return false;
    }
    for (unsigned leg = 0; leg < 2; leg++)
    {
        unsigned shin = leg ? RIGHT_SHIN : LEFT_SHIN,
                 foot = shin + 1;
        if (!pad(t,
                 shin,
                 V3(0, -.029f, -.049f),
                 V3(.132f, .151f, .066f),
                 khaki,
                 .60f) ||
            !pad(t,
                 foot,
                 V3(0, .018f, -.061f),
                 V3(.104f, .116f, .241f),
                 khaki,
                 .57f) ||
            !pad(t,
                 foot,
                 V3(0, -.037f, -.070f),
                 V3(.109f, .026f, .257f),
                 rubber,
                 .52f) ||
            !pad(t,
                 foot,
                 V3(0, .039f, .011f),
                 V3(.103f, .143f, .110f),
                 rubber,
                 .63f))
        {
            return false;
        }
    }
    return true;
}

static bool flesh (
    Tailor *t
)
{
    const Ring face[] = {
        {.001f, .034f, .039f, -.016f, 0},
        {.024f, .052f, .056f, -.010f, .22f},
        {.058f, .075f, .071f, -.007f, .66f},
        {.094f, .084f, .091f, .002f, 1},
        {.132f, .085f, .089f, .009f, 1},
        {.171f, .073f, .078f, .01f, 1},
        {.194f, .031f, .033f, .008f, 1}};
    t->a = UPPER_TORSO;
    t->b = HEAD;
    Vec3 brown = V3(.60f, .43f, .33f);
    return tube(t,
                face,
                sizeof face / sizeof *face,
                20,
                t->joint[HEAD],
                .83f,
                brown) &&
           pad(t,
               HEAD,
               V3(0, .062f, -.091f),
               V3(.034f, .040f, .038f),
               brown,
               .9f) &&
           pad(t,
               HEAD,
               V3(0, .036f, -.082f),
               V3(.055f, .012f, .023f),
               V3(.51f, .34f, .28f),
               .94f) &&
           pad(t,
               HEAD,
               V3(0, -.015f, 0),
               V3(.107f, .102f, .094f),
               brown,
               .91f);
}

static bool gloves (
    Tailor *t
)
{
    for (unsigned side = 0; side < 2; side++)
    {
        unsigned hand = side ? RIGHT_GLOVE : LEFT_GLOVE;
        Vec3 olive = V3(.30f, .31f, .25f),
             grip = V3(.22f, .226f, .19f);
        if (!pad(t,
                 hand,
                 V3(0, -.024f, 0),
                 V3(.072f, .090f, .052f),
                 olive,
                 .60f) ||
            !pad(t,
                 hand,
                 V3(side ? -.031f : .031f, -.028f, -.006f),
                 V3(.033f, .057f, .043f),
                 grip,
                 .72f))
        {
            return false;
        }
        for (int finger = 0; finger < 4; finger++)
        {
            if (!pad(t,
                     hand,
                     V3(.024f - .016f * finger,
                        -.070f,
                        -.011f),
                     V3(.017f,
                        .045f - (finger == 0 ? .009f : 0),
                        .042f),
                     grip,
                     .63f))
            {
                return false;
            }
        }
    }
    return true;
}

static bool patch (
    Tailor *t
)
{
    /* Fictional two-bar unit device. */
    return pad(t,
               UPPER_TORSO,
               V3(-.071f, .167f, -.153f),
               V3(.071f, .038f, .012f),
               V3(.24f, .325f, .37f),
               .50f) &&
           pad(t,
               UPPER_TORSO,
               V3(-.077f, .174f, -.161f),
               V3(.043f, .006f, .009f),
               V3(.71f, .67f, .54f),
               .53f) &&
           pad(t,
               UPPER_TORSO,
               V3(-.066f, .162f, -.161f),
               V3(.043f, .006f, .009f),
               V3(.71f, .67f, .54f),
               .53f);
}

static bool prop (
    Tailor *t, bool metal
)
{
    const Vec3 grey = V3(.245f, .256f, .253f),
               black = V3(.18f, .187f, .172f),
               olive = V3(.36f, .34f, .275f);
    if (!metal)
    {
        if (!pad(t,
                 0,
                 V3(0, .005f, .176f),
                 V3(.063f, .073f, .173f),
                 olive,
                 .43f) ||
            !pad(t,
                 0,
                 V3(0, -.027f, .265f),
                 V3(.071f, .121f, .032f),
                 black,
                 .47f) ||
            !pad(t,
                 0,
                 V3(0, -.081f, -.014f),
                 V3(.034f, .111f, .054f),
                 black,
                 .53f) ||
            !pad(t,
                 0,
                 V3(0, .006f, -.209f),
                 V3(.069f, .076f, .245f),
                 olive,
                 .45f))
        {
            return false;
        }
        for (int ridge = 0; ridge < 6; ridge++)
        {
            if (!pad(t,
                     0,
                     V3(0, -.015f, -.129f - .031f * ridge),
                     V3(.075f, .041f, .010f),
                     black,
                     .52f))
            {
                return false;
            }
        }
        return true;
    }
    return pad(t,
               0,
               V3(0, .009f, -.029f),
               V3(.055f, .090f, .204f),
               grey,
               .37f) &&
           pad(t,
               0,
               V3(0, .053f, -.054f),
               V3(.047f, .024f, .223f),
               black,
               .40f) &&
           pad(t,
               0,
               V3(.028f, .022f, -.047f),
               V3(.017f, .028f, .083f),
               black,
               .54f) &&
           pad(t,
               0,
               V3(0, -.076f, -.082f),
               V3(.033f, .094f, .061f),
               grey,
               .40f) &&
           pad(t,
               0,
               V3(0, .013f, -.378f),
               V3(.024f, .025f, .146f),
               black,
               .96f) &&
           pad(t,
               0,
               V3(0, .013f, -.458f),
               V3(.028f, .030f, .056f),
               grey,
               .91f) &&
           pad(t,
               0,
               V3(0, .055f, -.304f),
               V3(.046f, .053f, .032f),
               black,
               .65f) &&
           pad(t,
               0,
               V3(0, .073f, .040f),
               V3(.043f, .034f, .031f),
               black,
               .59f);
}

Material character_material (
    MeshKind kind
)
{
    static const Material materials[] = {MAT_UNIFORM,
                                         MAT_UNIFORM,
                                         MAT_WEBBING,
                                         MAT_POLYMER,
                                         MAT_SKIN,
                                         MAT_WEBBING,
                                         MAT_WEBBING,
                                         MAT_POLYMER,
                                         MAT_COATED_METAL};
    return materials[kind - MESH_CHARACTER];
}

bool character_meshes (
    Scene *scene
)
{
    bool (*const build[])(Tailor *) = {clothes,
                                       sleeves,
                                       webbing,
                                       kit,
                                       flesh,
                                       gloves,
                                       patch};
    for (MeshKind kind = MESH_CHARACTER; kind < MESH_COUNT;
         kind++)
    {
        Mesh *mesh = &scene->meshes[kind];
        if (!mesh_allocate(mesh, 4096, 22002))
        {
            return false;
        }
        if (kind < MESH_PROP_POLYMER)
        {
            mesh->skin = calloc(mesh->vertex_count,
                                sizeof *mesh->skin);
            if (!mesh->skin)
            {
                return false;
            }
        }
        Tailor tailor = {.mesh = mesh};
        character_bind(tailor.joint);
        bool ok =
            mesh->skin
                ? build[kind - MESH_CHARACTER](&tailor)
                : prop(&tailor, kind == MESH_PROP_METAL);
        if (!ok)
        {
            return false;
        }
        mesh->vertex_count = tailor.vertices;
        mesh->index_count = tailor.indices;
    }
    return true;
}

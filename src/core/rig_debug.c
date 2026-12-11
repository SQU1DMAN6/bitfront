#include "rig_debug.h"
#include "../../include/log.h"
#include "../../include/movement.h"

#include <math.h>
#include <string.h>

bool rig_debug_layers (
    const char *text, unsigned *mask
)
{
    if (strcmp(text, "all") == 0)
    {
        *mask = DEBUG_ALL;
        return true;
    }
    static const char *const names[] = {"bodies",
                                        "joints",
                                        "axes",
                                        "colliders",
                                        "com",
                                        "contacts"};
    unsigned layers = 0;
    while (*text)
    {
        size_t length = strcspn(text, ",");
        bool found = false;
        for (size_t i = 0;
             i < sizeof(names) / sizeof(names[0]);
             i++)
        {
            if (length == strlen(names[i]) &&
                strncmp(text, names[i], length) == 0)
            {
                layers |= 1u << i;
                found = true;
                break;
            }
        }
        if (!found)
        {
            return false;
        }
        text += length;
        if (*text == ',')
        {
            text++;
        }
    }
    *mask = layers;
    return layers != 0;
}

static bool shape (
    Scene *scene,
    Vec3 centre,
    Quat q,
    Vec3 scale,
    Vec3 colour
)
{
    Mat4 model =
        mat_mul(mat_translate(centre),
                mat_mul(quat_matrix(q), mat_scale(scale)));
    return scene_add(
        scene,
        (Object){
            model, colour, MESH_CUBE, MAT_DIAGNOSTIC, false}
    );
}

static bool line (
    Scene *scene, Vec3 a, Vec3 b, float width, Vec3 colour
)
{
    Vec3 difference = vsub(b, a);
    float length = vlength(difference);
    if (length < .0001f)
    {
        return true;
    }
    Quat rotation =
        quat_between(V3(0, 1, 0),
                     vscale(difference, 1 / length));
    return shape(scene,
                 vmix(a, b, .5f),
                 rotation,
                 V3(width, length, width),
                 colour);
}

static bool outline (
    Scene *scene,
    const RigSegment *segment,
    Vec3 centre,
    Quat rotation
)
{
    Vec3 axis = quat_rotate(rotation, segment->axis);
    Vec3 radial =
        vnormal(vcross(axis,
                       fabsf(axis.y) < .8f ? V3(0, 1, 0)
                                           : V3(1, 0, 0)));
    Vec3 binormal = vcross(axis, radial);
    Vec3 bottom =
        vadd(centre, vscale(axis, -segment->half_length));
    Vec3 top =
        vadd(centre, vscale(axis, segment->half_length));
    const Vec3 tint = {.26f, .94f, .85f};
    enum
    {
        SIDES = 8
    };
    for (int i = 0; i < SIDES; i++)
    {
        float angle = 2 * BF_PI * i / SIDES,
              next = 2 * BF_PI * (i + 1) / SIDES;
        Vec3 a = vscale(vadd(vscale(radial, cosf(angle)),
                             vscale(binormal, sinf(angle))),
                        segment->radius);
        Vec3 b = vscale(vadd(vscale(radial, cosf(next)),
                             vscale(binormal, sinf(next))),
                        segment->radius);
        if (!line(scene,
                  vadd(bottom, a),
                  vadd(bottom, b),
                  .006f,
                  tint) ||
            !line(scene,
                  vadd(top, a),
                  vadd(top, b),
                  .006f,
                  tint))
        {
            return false;
        }
        if (i % 2 == 0)
        {
            Vec3 rounded = vscale(a, .707f);
            Vec3 cap =
                vscale(axis, .707f * segment->radius);
            Vec3 up = vadd(top, vadd(rounded, cap));
            Vec3 down = vadd(bottom, vsub(rounded, cap));
            if (!line(scene,
                      vadd(bottom, a),
                      vadd(top, a),
                      .006f,
                      tint) ||
                !line(
                    scene, vadd(top, a), up, .006f, tint
                ) ||
                !line(scene,
                      up,
                      vadd(top,
                           vscale(axis, segment->radius)),
                      .006f,
                      tint) ||
                !line(scene,
                      vadd(bottom, a),
                      down,
                      .006f,
                      tint) ||
                !line(scene,
                      down,
                      vadd(bottom,
                           vscale(axis, -segment->radius)),
                      .006f,
                      tint))
            {
                return false;
            }
        }
    }
    return true;
}

bool rig_debug_add (
    Scene *scene,
    const Rig *a,
    const Rig *b,
    float alpha,
    unsigned mask,
    const PlayerSupport *support
)
{
    const RigSegment *segments = rig_segments();
    const Vec3 orange = {1, .51f, .19f},
               teal = {.22f, .79f, .97f};
    for (int i = 0; i < RIG_BODY_COUNT; i++)
    {
        const RigSegment *segment = &segments[i];
        Vec3 centre = vmix(a->body[i].position,
                           b->body[i].position,
                           alpha);
        Vec3 joint =
            vmix(a->body[i].joint, b->body[i].joint, alpha);
        Quat q = quat_blend(a->body[i].orientation,
                            b->body[i].orientation,
                            alpha);
        Vec3 tint =
            i == HEAD
                ? V3(1, .80f, .36f)
                : (i == LEFT_ARM || i == LEFT_FOREARM ||
                           (i >= LEFT_THIGH &&
                            i <= LEFT_FOOT)
                       ? orange
                       : teal);
        float width = segment->radius * 1.43f;
        float length = 1.58f * (segment->radius +
                                segment->half_length);
        if ((mask & DEBUG_BODIES) &&
            !shape(scene,
                   centre,
                   quat_mul(q,
                            quat_between(V3(0, 1, 0),
                                         segment->axis)),
                   V3(width, length, width),
                   tint))
        {
            return false;
        }
        if ((mask & DEBUG_JOINTS) && segment->parent >= 0)
        {
            Vec3 parent =
                vmix(a->body[segment->parent].position,
                     b->body[segment->parent].position,
                     alpha);
            if (!shape(scene,
                       joint,
                       QUAT_IDENTITY,
                       V3(.05f, .05f, .05f),
                       V3(.99f, .88f, .55f)) ||
                !line(scene,
                      parent,
                      joint,
                      .018f,
                      V3(.91f, .88f, .70f)))
            {
                return false;
            }
        }
        if ((mask & DEBUG_AXES) &&
            (!line(scene,
                   joint,
                   vadd(joint,
                        quat_rotate(q, V3(.16f, 0, 0))),
                   .01f,
                   V3(.99f, .28f, .20f)) ||
             !line(scene,
                   joint,
                   vadd(joint,
                        quat_rotate(q, V3(0, .16f, 0))),
                   .01f,
                   V3(.30f, .99f, .47f)) ||
             !line(scene,
                   joint,
                   vadd(joint,
                        quat_rotate(q, V3(0, 0, .16f))),
                   .01f,
                   V3(.47f, .56f, 1))))
        {
            return false;
        }
        if ((mask & DEBUG_COLLIDERS) &&
            !outline(scene, segment, centre, q))
        {
            return false;
        }
    }
    if ((mask & DEBUG_CENTRE) &&
        !shape(scene,
               vmix(a->centre_of_mass,
                    b->centre_of_mass,
                    alpha),
               QUAT_IDENTITY,
               V3(.086f, .086f, .086f),
               V3(1, .29f, .65f)))
    {
        return false;
    }
    if (mask & DEBUG_CONTACTS)
    {
        if (b->hand_side >= 0)
        {
            Vec3 colour = b->hand_contact
                              ? V3(1, .84f, .18f)
                              : V3(1, .32f, .54f);
            if (!line(scene,
                      b->wrist,
                      b->hand_target,
                      .011f,
                      colour) ||
                !shape(scene,
                       b->hand_target,
                       QUAT_IDENTITY,
                       V3(.084f, .034f, .084f),
                       colour))
            {
                return false;
            }
        }
        for (int i = 0; i < 2; i++)
        {
            const RigFoot *foot = &b->foot[i];
            const RigBody *body =
                &b->body[i == 0 ? LEFT_FOOT : RIGHT_FOOT];
            if (!line(scene,
                      body->joint,
                      foot->target,
                      .012f,
                      V3(.90f, .54f, 1)) ||
                !shape(scene,
                       foot->target,
                       QUAT_IDENTITY,
                       V3(.055f, .026f, .055f),
                       V3(.90f, .54f, 1)))
            {
                return false;
            }
            if (foot->touching &&
                !shape(scene,
                       vadd(foot->contact_point,
                            V3(0, .016f, 0)),
                       QUAT_IDENTITY,
                       V3(.115f, .034f, .115f),
                       V3(.32f, 1, .40f)))
            {
                return false;
            }
        }
    }
    if (mask & DEBUG_CONTACTS)
    {
        for (size_t i = 0; i < support->count; i++)
        {
            const SurfaceContact *hit =
                &support->contacts[i];
            Vec3 colour =
                support->kind == SUPPORT_CONSTRAINED
                    ? V3(1, .28f, .07f)
                    : V3(.85f, .75f, .15f);
            if (!shape(scene,
                       hit->point,
                       QUAT_IDENTITY,
                       V3(.055f, .055f, .055f),
                       colour) ||
                !line(scene,
                      hit->point,
                      vadd(hit->point,
                           vscale(hit->normal, .26f)),
                      .018f,
                      colour))
            {
                return false;
            }
        }
    }
    return true;
}

CameraView rig_debug_view (
    CameraView first,
    const Rig *rig,
    const CollisionWorld *world
)
{
    /* Try the opposite viewing side when a bank or post
     * would pull the debug camera inside the rig. */
    Vec3 pelvis = rig->body[PELVIS].joint;
    Vec3 focus = vadd(pelvis, V3(0, .14f, 0));
    Vec3 offset = V3(.87f, 1.59f, 2.70f);
    float distance = vlength(offset);
    Vec3 direction = vscale(offset, 1 / distance);
    RayHit hit;
    if (collision_ray(
            world, focus, direction, distance, &hit
        ))
    {
        distance = fmaxf(.50f, hit.distance - .20f);
        if (distance < 1.55f)
        {
            Vec3 opposite =
                V3(-direction.x, direction.y, direction.z);
            float clear = vlength(offset);
            if (collision_ray(
                    world, focus, opposite, clear, &hit
                ))
            {
                clear = fmaxf(.50f, hit.distance - .20f);
            }
            if (clear > distance + .40f)
            {
                direction = opposite;
                distance = clear;
            }
        }
    }
    Vec3 eye = vadd(focus, vscale(direction, distance));
    Vec3 forward = vscale(direction, -1);
    return (CameraView){.eye = eye,
                        .yaw =
                            atan2f(forward.x, -forward.z),
                        .pitch = asinf(forward.y),
                        .fov = first.fov};
}

#define XYZ(v) (v).x, (v).y, (v).z

void rig_debug_sample (
    const Rig *rig, const char *name
)
{
    bf_log(
        "rig",
        "%s com=%.5f,%.5f,%.5f joint_error=%.7f "
        "motor=%.3f,%.3f,%.3f "
        "head=%.5f,%.5f,%.5f run=%.4f phase=%.4f lean=%.4f",
        name,
        XYZ(rig->centre_of_mass),
        rig->joint_error,
        XYZ(rig->root_force),
        XYZ(rig->eye),
        rig->run_blend,
        rig->phase,
        rig->lean
    );
    if (rig->vault_style != VAULT_NONE)
    {
        Vec3 chest =
            quat_rotate(rig->body[UPPER_TORSO].orientation,
                        V3(0, 1, 0));
        bf_log("traversal",
               "%s style=%s lead=%d pelvis=%.5f,%.5f,%.5f "
               "chest_y=%.5f "
               "hand=%d contact=%d load=%.3f "
               "wrist=%.5f,%.5f,%.5f anchor=%.5f,%.5f,%.5f",
               name,
               vault_style_name(rig->vault_style),
               rig->lead_foot,
               XYZ(rig->body[PELVIS].position),
               chest.y,
               rig->hand_side,
               rig->hand_contact,
               rig->hand_load,
               XYZ(rig->wrist),
               XYZ(rig->hand_target));
    }
    for (int i = 0; i < RIG_BODY_COUNT; i++)
    {
        const RigBody *body = &rig->body[i];
        bf_log("rig-body",
               "%s part=%s position=%.5f,%.5f,%.5f "
               "joint=%.5f,%.5f,%.5f linear=%.4f,%.4f,%.4f "
               "angular=%.4f,%.4f,%.4f "
               "torque=%.4f,%.4f,%.4f "
               "quaternion=%.5f,%.5f,%.5f,%.5f error=%.4f",
               name,
               rig_part_name((RigPart)i),
               XYZ(body->position),
               XYZ(body->joint),
               XYZ(body->velocity),
               XYZ(body->angular_velocity),
               XYZ(body->torque),
               body->orientation.w,
               XYZ(body->orientation),
               vlength(quat_error(body->target,
                                  body->local)));
    }
    for (int i = 0; i < 2; i++)
    {
        const RigFoot *foot = &rig->foot[i];
        const RigBody *body =
            &rig->body[i == 0 ? LEFT_FOOT : RIGHT_FOOT];
        bf_log("rig-foot",
               "%s side=%s target=%.5f,%.5f,%.5f "
               "ankle=%.5f,%.5f,%.5f "
               "normal=%.4f,%.4f,%.4f planted=%d "
               "contact=%d uneven=%d slip=%.4f force=%.3f "
               "gap=%.4f sliding=%d reach_error=%.4f",
               name,
               i == 0 ? "left" : "right",
               XYZ(foot->target),
               XYZ(body->joint),
               XYZ(foot->normal),
               foot->planted,
               foot->touching,
               foot->uneven,
               foot->slip,
               foot->contact_force,
               foot->separation,
               foot->planted && foot->slip > .75f,
               foot->error);
    }
}

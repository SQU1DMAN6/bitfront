#include "movement_internal.h"

#include <math.h>

const char *support_name (
    SupportKind kind
)
{
    static const char *const names[] = {"airborne",
                                        "feet",
                                        "body",
                                        "multiple",
                                        "constrained"};
    return names[kind];
}

static size_t limb_contacts (
    const Player *p,
    const CollisionWorld *world,
    float skin,
    SurfaceContact hits[6]
)
{
    size_t count = 0;
    const RigPart parts[] = {PELVIS,
                             UPPER_TORSO,
                             LEFT_SHIN,
                             RIGHT_SHIN,
                             LEFT_FOREARM,
                             RIGHT_FOREARM};
    for (size_t j = 0; j < sizeof(parts) / sizeof(parts[0]);
         j++)
    {
        const RigBody *body = &p->rig.body[parts[j]];
        const RigSegment *shape = &rig_segments()[parts[j]];
        Vec3 axis =
            quat_rotate(body->orientation, shape->axis);
        float extent = shape->radius +
                       fabsf(axis.y) * shape->half_length +
                       skin;
        RayHit hit;
        if (collision_ray(world,
                          body->position,
                          V3(0, -1, 0),
                          extent,
                          &hit) &&
            hit.normal.y > .15f)
        {
            hits[count++] = (SurfaceContact){
                hit.point, hit.normal, hit.object};
        }
    }
    return count;
}

bool limbs_bear_weight (
    const Player *p, const CollisionWorld *world, float drop
)
{
    SurfaceContact hits[6];
    size_t count =
        limb_contacts(p, world, .006f + drop, hits);
    Vec3 com = p->rig.centre_of_mass;
    for (size_t i = 0; i < count; i++)
    {
        if (hits[i].normal.y < .60f ||
            hits[i].point.y > com.y)
        {
            continue;
        }
        Vec3 a = V3(hits[i].point.x, 0, hits[i].point.z);
        Vec3 offset = vsub(V3(com.x, 0, com.z), a);
        if (vlength(offset) < .11f)
        {
            return true;
        }
        for (size_t j = 0; j < i; j++)
        {
            if (hits[j].normal.y > .60f &&
                hits[j].point.y <= com.y)
            {
                Vec3 span = vsub(
                    V3(hits[j].point.x, 0, hits[j].point.z),
                    a
                );
                float fraction =
                    clampf(vdot(offset, span) /
                               fmaxf(.0001f,
                                     vdot(span, span)),
                           0,
                           1);
                if (vlength(
                        vsub(offset, vscale(span, fraction))
                    ) < .11f)
                {
                    return true;
                }
            }
        }
    }
    return false;
}
bool opposed_support (
    const PlayerSupport *s
)
{
    for (size_t i = 0; i < s->count; i++)
    {
        Vec3 a = s->contacts[i].normal;
        for (size_t j = 0; j < i; j++)
        {
            Vec3 b = s->contacts[j].normal;
            if (a.x * b.x + a.z * b.z < -.24f)
            {
                return true;
            }
        }
    }
    return false;
}

/* Called only when the downward sweep actually resisted
 * gravity. A wall near an independently falling player
 * supplies no support. */
void body_support (
    Player *p,
    const CollisionWorld *world,
    MoveConfig config,
    float dt
)
{
    PlayerSupport *s = &p->support;
    s->count =
        collision_manifold(world,
                           p->feet,
                           config.radius,
                           config.stance[p->posture].height,
                           s->contacts,
                           8);
    s->resisted_time += dt;
    s->normal_load = p->rig.mass * config.gravity;
    SurfaceContact limbs[6];
    size_t count = limb_contacts(p, world, .014f, limbs);
    for (size_t j = 0; j < count && s->count < 8; j++)
    {
        bool known = false;
        for (size_t i = 0; i < s->count; i++)
        {
            known |=
                s->contacts[i].object == limbs[j].object &&
                vdot(s->contacts[i].normal,
                     limbs[j].normal) > .95f;
        }
        if (!known)
        {
            s->contacts[s->count++] = limbs[j];
        }
    }
    s->kind =
        s->count > 1 ? SUPPORT_MULTIPLE : SUPPORT_BODY;
    if (s->resisted_time > .16f && opposed_support(s) &&
        vlength(p->rig.body[PELVIS].angular_velocity) < 3 &&
        hypotf(p->velocity.x, p->velocity.z) < .20f)
    {
        s->kind = SUPPORT_CONSTRAINED;
    }
}

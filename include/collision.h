#ifndef BF_COLLISION_H
#define BF_COLLISION_H

#include "scene.h"

typedef struct CollisionWorld CollisionWorld;

typedef struct
{
    Vec3 a, b, c;
} Triangle;

typedef struct
{
    Vec3 point, normal;
    float distance;
    size_t object;
} RayHit;

/* Direction is a unit vector. A ray can hit either side of
 * a triangle. */
bool ray_triangle (Vec3 origin,
                   Vec3 direction,
                   Triangle triangle,
                   float limit,
                   RayHit *hit);

/* The spatial index owns world-space copies of the scene's
 * solid triangles. */
CollisionWorld *collision_create (const Scene *scene);
void collision_destroy (CollisionWorld *world);
bool collision_ray (const CollisionWorld *world,
                    Vec3 origin,
                    Vec3 direction,
                    float limit,
                    RayHit *hit);
bool collision_ground (const CollisionWorld *world,
                       Vec3 origin,
                       float limit,
                       RayHit *hit);
/* The cylinder is open at its ends so a body can contact
 * floors and ceilings. */
bool collision_body (const CollisionWorld *world,
                     Vec3 feet,
                     float radius,
                     float height);

/* A horizontal contact normal for a blocked body position.
 */
bool collision_contact (const CollisionWorld *world,
                        Vec3 feet,
                        float radius,
                        float height,
                        Vec3 travel,
                        Vec3 *normal);
size_t collision_contacts (const CollisionWorld *world,
                           Vec3 feet,
                           float radius,
                           float height,
                           Vec3 travel,
                           Vec3 *normals,
                           size_t capacity);
typedef struct
{
    Vec3 point, normal;
    size_t object;
} SurfaceContact;

/* Geometric contact planes, including load-bearing slopes.
 */
size_t collision_manifold (const CollisionWorld *world,
                           Vec3 feet,
                           float radius,
                           float height,
                           SurfaceContact *contacts,
                           size_t capacity);

/* Tests mesh surfaces inside a cylindrical band measured
 * from feet. */
bool collision_span (const CollisionWorld *world,
                     Vec3 feet,
                     float radius,
                     float bottom,
                     float top);

/* Capsule overlap. Walkable surfaces below floor_skin are
 * allowed to provide support to a low posture. */
bool collision_capsule (const CollisionWorld *world,
                        Vec3 a,
                        Vec3 b,
                        float radius,
                        float floor_skin);

bool collision_capsule_contact (const CollisionWorld *world,
                                Vec3 a,
                                Vec3 b,
                                float radius,
                                float floor_skin,
                                Vec3 *normal);

#endif

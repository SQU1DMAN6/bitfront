#include "../../include/collision.h"
#include "../../include/log.h"

#include <float.h>
#include <math.h>
#include <stdlib.h>

typedef struct
{
    Triangle points;
    Bounds bounds;
    Vec3 centre;
    size_t object;
    bool terrain;
} Face;

typedef struct
{
    Bounds bounds;
    size_t first, count, left, right;
} Node;

struct CollisionWorld
{
    Face *faces;
    Node *nodes;
    size_t next_node;
};

static Bounds merge (
    Bounds a, Bounds b
)
{
    return bounds_include(bounds_include(a, b.min), b.max);
}

static float coordinate (
    Vec3 v, int axis
)
{
    const float coordinates[] = {v.x, v.y, v.z};
    return coordinates[axis];
}

static size_t build_node (
    CollisionWorld *w, size_t first, size_t count
)
{
    size_t index = w->next_node++;
    Node *node = &w->nodes[index];
    *node = (Node){.first = first,
                   .count = count,
                   .bounds = bounds_empty()};
    Bounds centres = bounds_empty();
    for (size_t i = first; i < first + count; i++)
    {
        node->bounds =
            merge(node->bounds, w->faces[i].bounds);
        centres =
            bounds_include(centres, w->faces[i].centre);
    }
    if (count <= 8)
    {
        return index;
    }
    Vec3 span = vsub(centres.max, centres.min);
    int axis = span.x > span.z ? 0 : 2;
    if (span.y > coordinate(span, axis))
    {
        axis = 1;
    }
    float split = .5f * (coordinate(centres.min, axis) +
                         coordinate(centres.max, axis));
    size_t partition = first;
    for (size_t i = first; i < first + count; i++)
    {
        if (coordinate(w->faces[i].centre, axis) < split)
        {
            Face swap = w->faces[i];
            w->faces[i] = w->faces[partition];
            w->faces[partition++] = swap;
        }
    }
    size_t left_count = partition - first;
    /* Bound recursion even for unusually clustered or
     * coincident geometry. */
    if (left_count < count / 8 ||
        count - left_count < count / 8 || left_count == 0 ||
        left_count == count)
    {
        left_count = count / 2;
    }
    node->count = 0;
    node->left = build_node(w, first, left_count);
    node->right = build_node(w,
                             first + left_count,
                             count - left_count);
    return index;
}

CollisionWorld *collision_create (
    const Scene *scene
)
{
    size_t count = 0;
    for (size_t i = 0; i < scene->count; i++)
    {
        if (scene->objects[i].solid)
        {
            size_t faces =
                scene->meshes[scene->objects[i].mesh]
                    .index_count /
                3;
            if (faces > SIZE_MAX - count)
            {
                return NULL;
            }
            count += faces;
        }
    }
    if (count == 0 || count > SIZE_MAX / sizeof(Face) ||
        count > SIZE_MAX / sizeof(Node) / 2)
    {
        return NULL;
    }
    CollisionWorld *w = calloc(1, sizeof(*w));
    if (w == NULL)
    {
        return NULL;
    }
    w->faces = malloc(count * sizeof(*w->faces));
    w->nodes = malloc(2 * count * sizeof(*w->nodes));
    if (w->faces == NULL || w->nodes == NULL)
    {
        collision_destroy(w);
        return NULL;
    }
    size_t face = 0;
    for (size_t i = 0; i < scene->count; i++)
    {
        const Object *object = &scene->objects[i];
        if (!object->solid)
        {
            continue;
        }
        const Mesh *mesh = &scene->meshes[object->mesh];
        for (size_t j = 0; j < mesh->index_count; j += 3)
        {
            Vec3 a = mat_point(
                object->model,
                mesh->vertices[mesh->indices[j]].position
            );
            Vec3 b = mat_point(
                object->model,
                mesh->vertices[mesh->indices[j + 1]]
                    .position
            );
            Vec3 c = mat_point(
                object->model,
                mesh->vertices[mesh->indices[j + 2]]
                    .position
            );
            Bounds bounds = bounds_include(
                bounds_include(
                    bounds_include(bounds_empty(), a), b
                ),
                c
            );
            w->faces[face++] = (Face){
                {a, b, c},
                bounds,
                vscale(vadd(vadd(a, b), c), 1.0f / 3),
                i,
                object->mesh == MESH_TERRAIN};
        }
    }
    build_node(w, 0, count);
    bf_log("resource",
           "Collision index triangles=%zu nodes=%zu",
           count,
           w->next_node);
    return w;
}

void collision_destroy (
    CollisionWorld *w
)
{
    if (w != NULL)
    {
        free(w->faces);
        free(w->nodes);
        free(w);
    }
}

typedef struct
{
    Vec3 origin, direction;
    RayHit best;
    bool ground, found;
} RayQuery;

static bool ray_bounds (
    const RayQuery *query, Bounds bounds
)
{
    float entry = 0, exit = query->best.distance;
    for (int axis = 0; axis < 3; axis++)
    {
        float start = coordinate(query->origin, axis),
              direction =
                  coordinate(query->direction, axis);
        float low = coordinate(bounds.min, axis) - 1e-5f,
              high = coordinate(bounds.max, axis) + 1e-5f;
        if (fabsf(direction) < FLT_EPSILON)
        {
            if (start < low || start > high)
            {
                return false;
            }
        }
        else
        {
            float a = (low - start) / direction,
                  b = (high - start) / direction;
            entry = fmaxf(entry, fminf(a, b));
            exit = fminf(exit, fmaxf(a, b));
            if (entry > exit)
            {
                return false;
            }
        }
    }
    return true;
}

static void ray_node (
    const CollisionWorld *w, size_t index, RayQuery *query
)
{
    const Node *node = &w->nodes[index];
    if (!ray_bounds(query, node->bounds))
    {
        return;
    }
    if (!node->count)
    {
        ray_node(w, node->left, query);
        ray_node(w, node->right, query);
        return;
    }
    for (size_t i = node->first;
         i < node->first + node->count;
         i++)
    {
        const Face *face = &w->faces[i];
        RayHit hit;
        if (ray_triangle(query->origin,
                         query->direction,
                         face->points,
                         query->best.distance,
                         &hit) &&
            (!query->ground || hit.normal.y >= .64f))
        {
            hit.object = face->object;
            query->best = hit;
            query->found = true;
        }
    }
}

bool collision_ray (
    const CollisionWorld *w,
    Vec3 origin,
    Vec3 direction,
    float limit,
    RayHit *hit
)
{
    RayQuery query = {.origin = origin,
                      .direction = direction,
                      .best = {.distance = limit}};
    ray_node(w, 0, &query);
    if (query.found)
    {
        *hit = query.best;
    }
    return query.found;
}

bool collision_ground (
    const CollisionWorld *w,
    Vec3 origin,
    float limit,
    RayHit *hit
)
{
    RayQuery query = {.origin = origin,
                      .direction = V3(0, -1, 0),
                      .best = {.distance = limit},
                      .ground = true};
    ray_node(w, 0, &query);
    if (query.found)
    {
        *hit = query.best;
    }
    return query.found;
}

static size_t clip_plane (
    const Vec3 *input,
    size_t count,
    Vec3 *output,
    float y,
    bool above
)
{
    size_t written = 0;
    for (size_t i = 0; i < count; i++)
    {
        Vec3 a = input[i], b = input[(i + 1) % count];
        bool inside_a = above ? a.y >= y : a.y <= y;
        bool inside_b = above ? b.y >= y : b.y <= y;
        if (inside_a)
        {
            output[written++] = a;
        }
        if (inside_a != inside_b)
        {
            output[written++] =
                vmix(a, b, (y - a.y) / (b.y - a.y));
        }
    }
    return written;
}

typedef struct
{
    Vec3 centre, travel, normal;
    Bounds bounds;
    float radius, depth;
    Vec3 normals[8];
    float depths[8];
    size_t normal_count;
    SurfaceContact *manifold;
    size_t capacity;
    bool find_normal;
} BodyQuery;

static bool face_body (
    const Face *face, BodyQuery *query
)
{
    Vec3 vertices[] = {
        face->points.a, face->points.b, face->points.c};
    Vec3 bottom[6], top[6];
    size_t count = clip_plane(
        vertices, 3, bottom, query->bounds.min.y, true
    );
    count = clip_plane(
        bottom, count, top, query->bounds.max.y, false
    );
    if (count == 0)
    {
        return false;
    }

    bool positive = false, negative = false;
    float r2 = query->radius * query->radius;
    float closest = INFINITY;
    Vec3 nearest = V3(0, 0, 0), point = top[0];
    for (size_t i = 0; i < count; i++)
    {
        Vec3 a = vsub(top[i], query->centre);
        Vec3 b = vsub(top[(i + 1) % count], query->centre);
        float x = b.x - a.x, z = b.z - a.z;
        float length = x * x + z * z;
        float t =
            length > 1e-10f
                ? clampf(-(a.x * x + a.z * z) / length,
                         0,
                         1)
                : 0;
        float px = a.x + t * x, pz = a.z + t * z;
        float distance = px * px + pz * pz;
        if (!query->find_normal && distance < r2)
        {
            return true;
        }
        if (distance < closest)
        {
            closest = distance;
            nearest = V3(-px, 0, -pz);
            point = vmix(top[i], top[(i + 1) % count], t);
        }
        float side = a.x * b.z - a.z * b.x;
        positive |= side > 1e-7f;
        negative |= side < -1e-7f;
    }
    bool inside = positive != negative;
    if (!inside && closest >= r2)
    {
        return false;
    }
    if (query->find_normal)
    {
        float distance = sqrtf(closest);
        float depth = inside ? query->radius + distance
                             : query->radius - distance;
        Vec3 normal = nearest;
        Vec3 plane = vnormal(
            vcross(vsub(face->points.b, face->points.a),
                   vsub(face->points.c, face->points.a))
        );
        if (query->manifold != NULL)
        {
            Vec3 centre = query->centre;
            centre.y = clampf(point.y,
                              query->bounds.min.y,
                              query->bounds.max.y);
            if (vdot(plane, vsub(centre, point)) < -.0001f)
            {
                plane = vscale(plane, -1);
            }
            /* At the outer rim of a roof or ledge the
             * contact is lateral, even for its horizontal
             * top and underside. */
            if (fabsf(plane.y) > .96f &&
                distance > query->radius - .018f)
            {
                plane = vnormal(nearest);
            }
            for (size_t i = 0; i < query->normal_count; i++)
            {
                SurfaceContact *existing =
                    &query->manifold[i];
                if (existing->object == face->object &&
                    vdot(existing->normal, plane) > .95f)
                {
                    return true;
                }
            }
            if (query->normal_count < query->capacity)
            {
                query->manifold[query->normal_count++] =
                    (SurfaceContact){
                        point, plane, face->object};
            }
            return true;
        }
        if (face->terrain && fabsf(plane.y) < .78f)
        {
            /* An internal terrain triangle edge is not a
             * separate obstacle. Use the slope face normal.
             */
            normal = V3(plane.x, 0, plane.z);
            if (vdot(normal, nearest) < 0)
            {
                normal = vscale(normal, -1);
            }
        }
        else if (inside || distance < 1e-5f)
        {
            normal = V3(plane.x, 0, plane.z);
            if (vdot(normal, query->travel) > 0)
            {
                normal = vscale(normal, -1);
            }
        }
        normal = vnormal(normal);
        if (vdot(normal, query->travel) < -1e-7f &&
            depth > 0)
        {
            size_t match = query->normal_count;
            for (size_t i = 0; i < query->normal_count; i++)
            {
                if (vdot(normal, query->normals[i]) > .96f)
                {
                    match = i;
                    break;
                }
            }
            if (match < query->normal_count)
            {
                query->depths[match] =
                    fmaxf(query->depths[match], depth);
            }
            else if (query->normal_count <
                     sizeof(query->normals) /
                         sizeof(query->normals[0]))
            {
                query->normals[query->normal_count] =
                    normal;
                query->depths[query->normal_count] = depth;
                query->normal_count++;
            }
            if (depth > query->depth)
            {
                query->normal = normal;
                query->depth = depth;
            }
        }
    }
    return true;
}

static bool body_node (
    const CollisionWorld *w, size_t index, BodyQuery *query
)
{
    const Node *node = &w->nodes[index];
    if (!bounds_overlap(node->bounds, query->bounds))
    {
        return false;
    }
    if (!node->count)
    {
        bool left = body_node(w, node->left, query);
        if (left && !query->find_normal)
        {
            return true;
        }
        bool right = body_node(w, node->right, query);
        return left || right;
    }
    bool hit = false;
    for (size_t i = node->first;
         i < node->first + node->count;
         i++)
    {
        const Face *face = &w->faces[i];
        if (bounds_overlap(face->bounds, query->bounds) &&
            face_body(face, query))
        {
            if (!query->find_normal)
            {
                return true;
            }
            hit = true;
        }
    }
    return hit;
}

static BodyQuery body_query (
    Vec3 feet, float radius, float bottom, float top
)
{
    return (BodyQuery){
        .centre = feet,
        .radius = radius,
        .bounds = {vadd(feet, V3(-radius, bottom, -radius)),
                   vadd(feet, V3(radius, top, radius))}};
}

bool collision_span (
    const CollisionWorld *w,
    Vec3 feet,
    float radius,
    float bottom,
    float top
)
{
    BodyQuery query = body_query(feet, radius, bottom, top);
    return body_node(w, 0, &query);
}

bool collision_body (
    const CollisionWorld *w,
    Vec3 feet,
    float radius,
    float height
)
{
    const float sole = .045f;
    return collision_span(
        w, feet, radius, sole, height - .006f
    );
}

bool collision_contact (
    const CollisionWorld *w,
    Vec3 feet,
    float radius,
    float height,
    Vec3 travel,
    Vec3 *normal
)
{
    BodyQuery query =
        body_query(feet, radius, .045f, height - .006f);
    query.find_normal = true;
    query.travel = travel;
    body_node(w, 0, &query);
    *normal = query.normal;
    return query.depth > 0;
}

size_t collision_contacts (
    const CollisionWorld *w,
    Vec3 feet,
    float radius,
    float height,
    Vec3 travel,
    Vec3 *normals,
    size_t capacity
)
{
    BodyQuery query =
        body_query(feet, radius, .045f, height - .006f);
    query.find_normal = true;
    query.travel = travel;
    body_node(w, 0, &query);
    size_t count = query.normal_count < capacity
                       ? query.normal_count
                       : capacity;
    for (size_t i = 0; i < count; i++)
    {
        normals[i] = query.normals[i];
    }
    return count;
}

size_t collision_manifold (
    const CollisionWorld *w,
    Vec3 feet,
    float radius,
    float height,
    SurfaceContact *contacts,
    size_t capacity
)
{
    BodyQuery query = body_query(
        feet, radius + .007f, .035f, height - .006f
    );
    query.find_normal = true;
    query.manifold = contacts;
    query.capacity = capacity;
    if (capacity && contacts)
    {
        body_node(w, 0, &query);
    }
    return query.normal_count;
}

static float distance_squared (
    Vec3 a, Vec3 b
)
{
    Vec3 delta = vsub(a, b);
    return vdot(delta, delta);
}

static float point_edge_distance (
    Vec3 point, Vec3 a, Vec3 b
)
{
    Vec3 edge = vsub(b, a);
    float t = clampf(vdot(vsub(point, a), edge) /
                         fmaxf(vdot(edge, edge), 1e-12f),
                     0,
                     1);
    return distance_squared(point,
                            vadd(a, vscale(edge, t)));
}

static float edge_distance (
    Vec3 a, Vec3 b, Vec3 c, Vec3 d
)
{
    Vec3 u = vsub(b, a), v = vsub(d, c), w = vsub(a, c);
    float uu = vdot(u, u), uv = vdot(u, v), vv = vdot(v, v);
    float uw = vdot(u, w), vw = vdot(v, w);
    float denominator = uu * vv - uv * uv;
    if (denominator > 1e-12f)
    {
        float s = (uv * vw - vv * uw) / denominator;
        float t = (uu * vw - uv * uw) / denominator;
        if (s >= 0 && s <= 1 && t >= 0 && t <= 1)
        {
            return distance_squared(vadd(a, vscale(u, s)),
                                    vadd(c, vscale(v, t)));
        }
    }
    return fminf(fminf(point_edge_distance(a, c, d),
                       point_edge_distance(b, c, d)),
                 fminf(point_edge_distance(c, a, b),
                       point_edge_distance(d, a, b)));
}

static bool near_triangle_plane (
    Vec3 point, Triangle tri, Vec3 normal, float radius
)
{
    float gap = vdot(vsub(point, tri.a), normal);
    if (fabsf(gap) >= radius)
    {
        return false;
    }
    const Vec3 corners[] = {tri.a, tri.b, tri.c};
    for (unsigned i = 0; i < 3; i++)
    {
        Vec3 start = corners[i];
        Vec3 edge = vsub(corners[(i + 1) % 3], start);
        if (vdot(vcross(edge, vsub(point, start)), normal) <
            0)
        {
            return false;
        }
    }
    return true;
}

typedef struct
{
    Vec3 a, b, direction;
    float radius, length, floor_skin;
    Vec3 *normal;
    Bounds bounds;
} CapsuleQuery;

static bool capsule_triangle (
    const CapsuleQuery *q, Triangle tri, Vec3 normal
)
{
    RayHit crossing;
    float squared = q->radius * q->radius;
    return (q->length > 1e-6f && ray_triangle(q->a,
                                              q->direction,
                                              tri,
                                              q->length,
                                              &crossing)) ||
           near_triangle_plane(
               q->a, tri, normal, q->radius
           ) ||
           near_triangle_plane(
               q->b, tri, normal, q->radius
           ) ||
           edge_distance(q->a, q->b, tri.a, tri.b) <
               squared ||
           edge_distance(q->a, q->b, tri.b, tri.c) <
               squared ||
           edge_distance(q->a, q->b, tri.c, tri.a) <
               squared;
}

static void capsule_normal (
    const CapsuleQuery *q, Vec3 point, Vec3 normal
)
{
    if (q->normal != NULL)
    {
        Vec3 centre = vmix(q->a, q->b, .5f);
        *q->normal = vdot(vsub(centre, point), normal) < 0
                         ? vscale(normal, -1)
                         : normal;
    }
}

static bool capsule_node (
    const CollisionWorld *world,
    size_t index,
    const CapsuleQuery *q
)
{
    const Node *node = &world->nodes[index];
    if (!bounds_overlap(node->bounds, q->bounds))
    {
        return false;
    }
    if (!node->count)
    {
        return capsule_node(world, node->left, q) ||
               capsule_node(world, node->right, q);
    }
    for (size_t i = node->first;
         i < node->first + node->count;
         i++)
    {
        const Face *face = &world->faces[i];
        if (!bounds_overlap(face->bounds, q->bounds))
        {
            continue;
        }
        Triangle tri = face->points;
        Vec3 normal = vnormal(vcross(vsub(tri.b, tri.a),
                                     vsub(tri.c, tri.a)));
        if (normal.y >= .64f &&
            face->bounds.min.y < q->floor_skin)
        {
            Vec3 corners[] = {tri.a, tri.b, tri.c},
                 above[6];
            size_t count = clip_plane(
                corners, 3, above, q->floor_skin, true
            );
            for (size_t j = 2; j < count; j++)
            {
                if (capsule_triangle(q,
                                     (Triangle){
                                         above[0],
                                         above[j - 1],
                                         above[j]},
                                     normal))
                {
                    capsule_normal(q, tri.a, normal);
                    return true;
                }
            }
        }
        else if (capsule_triangle(q, tri, normal))
        {
            capsule_normal(q, tri.a, normal);
            return true;
        }
    }
    return false;
}

bool collision_capsule_contact (
    const CollisionWorld *world,
    Vec3 a,
    Vec3 b,
    float radius,
    float floor_skin,
    Vec3 *normal
)
{
    Bounds bounds =
        bounds_include(bounds_include(bounds_empty(), a),
                       b);
    Vec3 pad = V3(radius, radius, radius);
    Vec3 axis = vsub(b, a);
    CapsuleQuery query = {
        .a = a,
        .b = b,
        .direction = vnormal(axis),
        .length = vlength(axis),
        .radius = radius,
        .floor_skin = floor_skin,
        .normal = normal,
        .bounds = {vsub(bounds.min, pad),
                   vadd(bounds.max, pad)}};
    return capsule_node(world, 0, &query);
}

bool collision_capsule (
    const CollisionWorld *world,
    Vec3 a,
    Vec3 b,
    float radius,
    float floor_skin
)
{
    return collision_capsule_contact(
        world, a, b, radius, floor_skin, NULL
    );
}

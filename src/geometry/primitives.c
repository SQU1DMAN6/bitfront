#include "../../include/mesh.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

bool mesh_allocate (
    Mesh *mesh, size_t vertices, size_t indices
)
{
    if (vertices == 0 || vertices > UINT32_MAX ||
        vertices > SIZE_MAX / sizeof(Vertex) ||
        indices == 0 ||
        indices > SIZE_MAX / sizeof(uint32_t) ||
        indices % 3 != 0)
    {
        return false;
    }
    *mesh =
        (Mesh){.vertices = calloc(vertices, sizeof(Vertex)),
               .indices = calloc(indices, sizeof(uint32_t)),
               .vertex_count = vertices,
               .index_count = indices};
    if (mesh->vertices == NULL || mesh->indices == NULL)
    {
        mesh_destroy(mesh);
        return false;
    }
    return true;
}

bool mesh_copy (
    Mesh *mesh,
    const Vertex *vertices,
    size_t vertex_count,
    const uint32_t *indices,
    size_t index_count
)
{
    for (size_t i = 0; i < index_count; i++)
    {
        if (indices[i] >= vertex_count)
        {
            return false;
        }
    }
    if (!mesh_allocate(mesh, vertex_count, index_count))
    {
        return false;
    }
    memcpy(mesh->vertices,
           vertices,
           vertex_count * sizeof(*vertices));
    memcpy(mesh->indices,
           indices,
           index_count * sizeof(*indices));
    return true;
}

void mesh_destroy (
    Mesh *mesh
)
{
    free(mesh->vertices);
    free(mesh->indices);
    free(mesh->skin);
    *mesh = (Mesh){0};
}

static Vertex vertex (
    Vec3 p, Vec3 n, float u, float v, Vec3 tint
)
{
    return (Vertex){.position = p,
                    .normal = n,
                    .u = u,
                    .v = v,
                    .tint = tint};
}

static void quad (
    Mesh *mesh, unsigned face, const Vec3 p[4], Vec3 tint
)
{
    Vec3 n =
        vnormal(vcross(vsub(p[1], p[0]), vsub(p[2], p[0])));
    unsigned first = face * 4;
    for (unsigned i = 0; i < 4; i++)
    {
        mesh->vertices[first + i] =
            vertex(p[i], n, i == 1 || i == 2, i >= 2, tint);
    }
    const unsigned corners[] = {0, 1, 2, 0, 2, 3};
    for (unsigned i = 0; i < 6; i++)
    {
        mesh->indices[face * 6 + i] = first + corners[i];
    }
}

void mesh_box_face (
    Mesh *mesh, unsigned face, Vec3 half, Vec3 tint
)
{
    static const Vec3 corners[6][4] = {
        {{1, -1, 1}, {1, -1, -1}, {1, 1, -1}, {1, 1, 1}},
        {{-1, -1, -1},
         {-1, -1, 1},
         {-1, 1, 1},
         {-1, 1, -1}},
        {{-1, 1, 1}, {1, 1, 1}, {1, 1, -1}, {-1, 1, -1}},
        {{-1, -1, -1},
         {1, -1, -1},
         {1, -1, 1},
         {-1, -1, 1}},
        {{-1, -1, 1}, {1, -1, 1}, {1, 1, 1}, {-1, 1, 1}},
        {{1, -1, -1},
         {-1, -1, -1},
         {-1, 1, -1},
         {1, 1, -1}}};
    Vec3 p[4];
    for (int i = 0; i < 4; i++)
    {
        Vec3 c = corners[face][i];
        p[i] = V3(c.x * half.x, c.y * half.y, c.z * half.z);
    }
    quad(mesh, face, p, tint);
}

bool mesh_cube (
    Mesh *mesh, Vec3 size
)
{
    if (!mesh_allocate(mesh, 24, 36))
    {
        return false;
    }
    for (unsigned face = 0; face < 6; face++)
    {
        mesh_box_face(
            mesh, face, vscale(size, .5f), V3(1, 1, 1)
        );
    }
    return true;
}

bool mesh_plane (
    Mesh *mesh
)
{
    if (!mesh_allocate(mesh, 4, 6))
    {
        return false;
    }
    quad(mesh,
         0,
         (Vec3[]){{-.5f, 0, .5f},
                  {.5f, 0, .5f},
                  {.5f, 0, -.5f},
                  {-.5f, 0, -.5f}},
         V3(1, 1, 1));
    return true;
}

bool mesh_prism (
    Mesh *mesh
)
{
    if (!mesh_allocate(mesh, 18, 24))
    {
        return false;
    }
    const Vec3 a = {-.5f, 0, .5f}, b = {.5f, 0, .5f},
               c = {0, 1, .5f};
    const Vec3 d = {-.5f, 0, -.5f}, e = {.5f, 0, -.5f},
               f = {0, 1, -.5f};
    const Vec3 white = {1, 1, 1};
    quad(mesh, 0, (Vec3[]){d, e, b, a}, white);
    quad(mesh, 1, (Vec3[]){b, e, f, c}, white);
    quad(mesh, 2, (Vec3[]){d, a, c, f}, white);
    Vec3 ends[] = {a, b, c, e, d, f};
    for (unsigned i = 0; i < 6; i++)
    {
        mesh->vertices[12 + i] =
            vertex(ends[i],
                   V3(0, 0, i < 3 ? 1 : -1),
                   i % 3 == 1,
                   i % 3 == 2,
                   white);
        mesh->indices[18 + i] = 12 + i;
    }
    return true;
}

bool mesh_bag (
    Mesh *mesh
)
{
    /* A bevel around each end keeps the stack recognisable
     * in silhouette. */
    if (!mesh_allocate(mesh, 24, 132))
    {
        return false;
    }
    const float x[] = {-.5f, -.34f, .34f, .5f};
    const float radius[] = {.60f, 1, 1, .60f};
    size_t index = 0;
    for (unsigned ring = 0; ring < 4; ring++)
    {
        for (unsigned side = 0; side < 6; side++)
        {
            float angle = (float)side * BF_PI / 3;
            float y = cosf(angle), z = sinf(angle);
            Vec3 normal = vnormal(V3(
                ring == 0 ? -.85f : (ring == 3 ? .85f : 0),
                y,
                z
            ));
            mesh->vertices[ring * 6 + side] =
                vertex(V3(x[ring],
                          y * .5f * radius[ring],
                          z * .57735f * radius[ring]),
                       normal,
                       (float)ring / 3,
                       (float)side / 6,
                       V3(1, 1, 1));
            if (ring < 3)
            {
                unsigned a = ring * 6 + side,
                         b = ring * 6 + (side + 1) % 6;
                const uint32_t strip[] = {
                    a, b, b + 6, a, b + 6, a + 6};
                memcpy(mesh->indices + index,
                       strip,
                       sizeof(strip));
                index += 6;
            }
        }
    }
    for (unsigned i = 1; i < 5; i++)
    {
        const uint32_t caps[] = {
            0, i + 1, i, 18, 18 + i, 19 + i};
        memcpy(mesh->indices + index, caps, sizeof(caps));
        index += 6;
    }
    return true;
}

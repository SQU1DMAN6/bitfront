#include "../../include/mesh.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct
{
    Vec3 tangent, bitangent;
    float area;
} Basis;

bool mesh_tangents (
    const Mesh *mesh, Vertex *vertices
)
{
    Basis(*charts)[2] =
        calloc(mesh->vertex_count, sizeof(*charts));
    if (charts == NULL)
    {
        return false;
    }
    memcpy(vertices,
           mesh->vertices,
           mesh->vertex_count * sizeof(*vertices));
    for (size_t i = 0; i + 2 < mesh->index_count; i += 3)
    {
        const uint32_t *indices = mesh->indices + i;
        const Vertex a = vertices[indices[0]],
                     b = vertices[indices[1]],
                     c = vertices[indices[2]];
        Vec3 e = vsub(b.position, a.position),
             f = vsub(c.position, a.position);
        float u = b.u - a.u, v = b.v - a.v, s = c.u - a.u,
              t = c.v - a.v;
        float determinant = u * t - s * v;
        float area = vlength(vcross(e, f));
        if (fabsf(determinant) < 1e-8f || area < 1e-8f)
        {
            continue;
        }
        Vec3 tangent =
            vscale(vsub(vscale(e, t), vscale(f, v)),
                   area / determinant);
        Vec3 bitangent =
            vscale(vsub(vscale(f, u), vscale(e, s)),
                   area / determinant);
        for (int corner = 0; corner < 3; corner++)
        {
            Basis *basis =
                &charts[indices[corner]][determinant < 0];
            basis->tangent = vadd(basis->tangent, tangent);
            basis->bitangent =
                vadd(basis->bitangent, bitangent);
            basis->area += area;
        }
    }
    bool tinted = false;
    for (size_t i = 0; i < mesh->vertex_count; i++)
    {
        tinted |=
            vdot(vertices[i].tint, vertices[i].tint) > 0;
    }
    for (size_t i = 0; i < mesh->vertex_count; i++)
    {
        Vertex *vertex = &vertices[i];
        if (!tinted)
        {
            vertex->tint = V3(1, 1, 1);
        }
        Basis basis = charts[i][charts[i][1].area >
                                charts[i][0].area];
        Vec3 n = vnormal(vertex->normal);
        Vec3 t = vsub(basis.tangent,
                      vscale(n, vdot(n, basis.tangent)));
        if (vdot(t, t) < 1e-10f)
        {
            t = vcross(fabsf(n.y) < .9f ? V3(0, 1, 0)
                                        : V3(1, 0, 0),
                       n);
        }
        vertex->tangent = vnormal(t);
        vertex->handedness =
            vdot(vcross(n, t), basis.bitangent) < 0 ? -1
                                                    : 1;
    }
    free(charts);
    return true;
}

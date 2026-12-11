#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) in vec3 tint;
layout(location=4) in vec4 tangent;
out vec4 surface_tangent;
uniform mat4 model, view_projection, light_projection;
uniform int material;
out vec3 world, surface_normal, vertex_tint, local, light_clip;
out vec2 texture_uv, grain_uv;
void main()
{
    if (material == -1) {
        vec2 corner = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
        local = vec3(corner * 2.0 - 1.0, 0);
        gl_Position = vec4(local.xy, 1.0, 1.0);
        return;
    }
    world = (model * vec4(position,1.0)).xyz;
    surface_normal = transpose(inverse(mat3(model))) * normal;
    mat3 transform = mat3(model);
    surface_tangent = vec4(transform * tangent.xyz,
                           tangent.w * sign(determinant(transform)));
    texture_uv = uv;
    vertex_tint = tint;
    local = position;
    light_clip = (light_projection * vec4(world, 1.0)).xyz;
    if (material == 2) {
        vec3 size = vec3(length(model[0].xyz), length(model[1].xyz), length(model[2].xyz));
        vec3 metres = position * size;
        if (size.y > size.x && size.y > size.z) {
            grain_uv = vec2(abs(normal.x) > .5 ? metres.z : metres.x, metres.y);
        } else if (size.z > size.x) {
            grain_uv = vec2(abs(normal.x) > .5 ? metres.y : metres.x, metres.z);
        } else {
            grain_uv = vec2(abs(normal.y) > .5 ? metres.z : metres.y, metres.x);
        }
        if (dot(abs(normal), step(max(size.x, max(size.y, size.z)), size)) > .5) {
            grain_uv = uv * vec2(.37, .32);
        }
        vec3 centre = model[3].xyz;
        grain_uv += fract(vec2(dot(centre, vec3(.19, .57, .43)),
                               dot(centre, vec3(.31, .13, .28))));
    }
    gl_Position = view_projection * vec4(world,1.0);
}

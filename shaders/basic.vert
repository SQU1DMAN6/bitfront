#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) in vec3 tint;
layout(location=4) in vec4 tangent;
layout(location=5) in uvec2 joint_index;
layout(location=6) in float joint_blend;
layout(location=7) in mat4 instance_model;
layout(location=11) in vec3 instance_colour;
out vec4 surface_tangent;
flat out vec3 draw_colour;
uniform bool instanced;
uniform vec3 base_colour;
uniform bool skinned;
uniform mat4 bones[16];
uniform mat4 model, view_projection, light_projection;
uniform mat3 normal_model;
uniform float model_handedness;
uniform int material;
uniform vec3 eye;
uniform vec2 scatter_fade;
uniform sampler3D ambient_field;
uniform bool indirect_enabled, vertex_indirect;
uniform vec3 field_origin, field_inverse_extent;
out vec3 world, surface_normal, vertex_tint, local, light_clip;
out vec2 texture_uv, grain_uv;
out float timber_end;
out vec2 interpolated_probe;
void main()
{
    if (material == -1) {
        vec2 corner = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
        local = vec3(corner * 2.0 - 1.0, 0);
        gl_Position = vec4(local.xy, 1.0, 1.0);
        return;
    }
    vec3 displaced = position;
    vec3 deformed_normal = normal, deformed_tangent = tangent.xyz;
    if (skinned) {
        mat4 a = bones[joint_index.x], b = bones[joint_index.y];
        displaced = mix(a*vec4(position,1.),b*vec4(position,1.),joint_blend).xyz;
        deformed_normal = mix(mat3(a)*normal,mat3(b)*normal,joint_blend);
        deformed_tangent = mix(mat3(a)*tangent.xyz,mat3(b)*tangent.xyz,joint_blend);
    }
    mat4 m = instanced ? instance_model : model;
    draw_colour = instanced ? instance_colour : base_colour;
    world = (m * vec4(displaced,1.0)).xyz;
    if (scatter_fade.y > 0.0) {
        float end=scatter_fade.y-(material==4 ? scatter_fade.x*uv.x : 0.);
        world.y -= (uv.y + .015) *
                   smoothstep(.72*end, end, length(world.xz - eye.xz));
    }
    mat3 transform = mat3(m);
    if (instanced) {
        vec3 inverse_squared = 1. / vec3(dot(transform[0],transform[0]),
                                         dot(transform[1],transform[1]),
                                         dot(transform[2],transform[2]));
        surface_normal = transform * (inverse_squared * deformed_normal);
    } else {
        surface_normal = normal_model * deformed_normal;
    }
    if (indirect_enabled && vertex_indirect) {
        vec3 p=(world+normalize(surface_normal)*.31-field_origin)*field_inverse_extent;
        vec3 edge=min(p,1.-p);
        float coverage=smoothstep(0.,.064,min(edge.x,min(edge.y,edge.z)));
        interpolated_probe=mix(vec2(1.,.37),textureLod(ambient_field,p,0.).rg,coverage);
    }
    surface_tangent = vec4(transform * deformed_tangent,
                           tangent.w * (instanced ? 1. : model_handedness));
    texture_uv = uv;
    vertex_tint = tint;
    local = position;
    light_clip = (light_projection * vec4(world, 1.0)).xyz;
    timber_end = 0.0;
    if (material == 2 || material == 3) {
        vec3 size = vec3(length(m[0].xyz), length(m[1].xyz), length(m[2].xyz));
        vec3 metres = position * size;
        if (material == 2 && scatter_fade.y > 0.0) {
            grain_uv = vec2(world.x*.27+world.z*.31, uv.x*.31+world.y*.21);
        } else
        if (material == 3) {
            grain_uv = uv * vec2(size.x, 2.8 * max(size.y,size.z));
        } else if (size.y > size.x && size.y > size.z) {
            grain_uv = vec2(abs(normal.x) > .5 ? metres.z : metres.x, metres.y);
        } else if (size.z > size.x) {
            grain_uv = vec2(abs(normal.x) > .5 ? metres.y : metres.x, metres.z);
        } else {
            grain_uv = vec2(abs(normal.y) > .5 ? metres.z : metres.y, metres.x);
        }
        if (material == 2 && scatter_fade.y == 0.0) {
            timber_end = smoothstep(.35,.8,dot(abs(normal),step(max(size.x,max(size.y,size.z)),size)));
            grain_uv = mix(grain_uv, uv * vec2(.37,.32), timber_end);
        }
        vec3 centre = m[3].xyz;
        grain_uv += fract(vec2(dot(centre, vec3(.19, .57, .43)),
                               dot(centre, vec3(.31, .13, .28))));
    }
    gl_Position = view_projection * vec4(world,1.0);
}

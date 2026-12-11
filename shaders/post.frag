#version 330 core
in vec2 uv;
out vec4 pixel;
uniform sampler2D hdr, depth_map, shadow_map;
uniform int render_view;
uniform bool ao_enabled;
uniform float exposure, ao_radius, ao_strength;
uniform vec2 projection_scale;

float view_depth(float z)
{
    return .055 * 160.0 / (160.0 - z * (160.0 - .055));
}

float occlusion(float z, vec2 reciprocal_gradient)
{
    float detected = 0.0;
    vec2 scale = min(ao_radius * projection_scale / max(z,.1) * .5, vec2(.09));
    for (int i=0; i<8; i++) {
        float angle = float(i) * .785398163;
        float radius = i % 2 == 0 ? .57 : 1.0;
        vec2 at = uv + vec2(cos(angle),sin(angle))*scale*radius;
        float expected = 1.0 / max(1.0/z + dot(reciprocal_gradient, at-uv), .00625);
        float difference = expected-view_depth(texture(depth_map,at).r);
        detected += smoothstep(.025,.10,difference) *
                    (1.0-smoothstep(ao_radius*.45,ao_radius,difference));
    }
    return detected * .125;
}

vec3 display_colour(vec3 c)
{
    return mix(c*12.92, 1.055*pow(c,vec3(1.0/2.4))-.055, step(vec3(.0031308),c));
}

void main()
{
    vec4 sample_hdr=texture(hdr,uv);
    vec3 result = sample_hdr.rgb;
    if (render_view == 6) {
        result = vec3(texture(shadow_map,uv).r);
    } else if (render_view == 5) {
        result = vec3(1.0-log2(1.0+view_depth(texture(depth_map,uv).r))/log2(161.0));
    } else if (render_view == 0 || render_view == 7) {
        float factor = 0.0;
        if (ao_enabled || render_view == 7) {
            float depth = texture(depth_map,uv).r;
            float z = view_depth(depth);
            vec2 gradient = vec2(dFdx(1.0/z),dFdy(1.0/z)) * vec2(textureSize(depth_map,0));
            if (depth < .999999) {
                factor = occlusion(z, gradient);
            }
        }
        if (render_view == 7) {
            result = vec3(1.0-factor);
        } else {
            vec3 x = max(result * (1.0 - min(.6,factor * ao_strength) * sample_hdr.a) * exposure, vec3(0));
            result = clamp((x*(2.51*x+.03))/(x*(2.43*x+.59)+.14),0.0,1.0);
        }
    }
    pixel = vec4(render_view == 0 || render_view == 1
                 ? display_colour(clamp(result,0.0,1.0)) : result,1.0);
}

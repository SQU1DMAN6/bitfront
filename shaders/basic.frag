#version 330 core
in vec3 world, surface_normal, vertex_tint, local, light_clip;
in vec2 texture_uv, grain_uv;
uniform int material;
uniform vec3 eye, base_colour, view_forward, view_right, view_up;
uniform vec2 sky_scale;
uniform bool diagnostic;
out vec4 pixel;
uniform vec3 sun;
uniform sampler2DArray material_atlas;
uniform sampler2DShadow sun_depth;
const vec3 haze = vec3(0.73,0.77,0.76);

float hash(vec3 p)
{
    p = fract(p * 0.1031);
    p += dot(p,p.yzx+33.33);
    return fract((p.x+p.y)*p.z);
}

float noise(vec3 p)
{
    vec3 i=floor(p), t=fract(p);
    t=t*t*(3.0-2.0*t);
    return mix(mix(mix(hash(i),hash(i+vec3(1,0,0)),t.x),
                   mix(hash(i+vec3(0,1,0)),hash(i+vec3(1,1,0)),t.x),t.y),
               mix(mix(hash(i+vec3(0,0,1)),hash(i+vec3(1,0,1)),t.x),
                   mix(hash(i+vec3(0,1,1)),hash(i+vec3(1,1,1)),t.x),t.y),t.z);
}

vec2 surface_detail(vec3 n, float layer, float scale)
{
    vec3 p = world * scale;
    vec3 weight = abs(n);
    weight *= weight;
    weight /= dot(weight, vec3(1.0));
    return texture(material_atlas, vec3(p.zy, layer)).rg * weight.x +
           texture(material_atlas, vec3(p.xz, layer)).rg * weight.y +
           texture(material_atlas, vec3(p.xy, layer)).rg * weight.z;
}

vec3 relief_normal(vec3 n, float height)
{
    vec3 x = dFdx(world), y = dFdy(world);
    vec3 r = cross(y, n), s = cross(n, x);
    float denominator = dot(x, r);
    float magnitude = max(abs(denominator), 1e-8);
    vec3 gradient = (r * dFdx(height) + s * dFdy(height)) * sign(denominator) / magnitude;
    return normalize(n - gradient / max(1.0, length(gradient) * 1.5));
}

float sunlight(vec3 n)
{
    vec3 uvz = light_clip * .5 + .5;
    float texel = 1.0 / float(textureSize(sun_depth, 0).x);
    uvz.z -= mix(.00027, .00009, max(dot(n, sun), 0.0));
    vec2 delta = vec2(texel * .86, texel * 1.22);
    return .25 * (texture(sun_depth, uvz + vec3(delta, 0.0)) +
                  texture(sun_depth, uvz - vec3(delta, 0.0)) +
                  texture(sun_depth, uvz + vec3(-delta.y, delta.x, 0.0)) +
                  texture(sun_depth, uvz + vec3(delta.y, -delta.x, 0.0)));
}

void main()
{
    if (material == -1) {
        if (diagnostic) {
            float halo=exp(-dot(local.xy,local.xy)*1.3);
            pixel=vec4(mix(vec3(.028,.045,.064),vec3(.12,.19,.23),halo),1);
            return;
        }
        vec3 dir=normalize(view_forward+view_right*local.x*sky_scale.x+
                           view_up*local.y*sky_scale.y);
        vec3 sky=mix(haze,vec3(.36,.55,.68),smoothstep(-.04,.65,dir.y));
        float glow=pow(max(dot(dir,sun),0.0),24.0);
        float disc=smoothstep(.9995,.9998,dot(dir,sun));
        vec3 cloud_pos=vec3(dir.xz/max(dir.y+.20,.10)*2.1,1.4);
        float cloud=noise(cloud_pos)*.68+noise(cloud_pos*2.3)*.32;
        sky=mix(sky,vec3(.89,.89,.83),smoothstep(.53,.78,cloud)*
                 smoothstep(-.02,.25,dir.y)*.73);
        pixel=vec4(sky+vec3(.16,.12,.064)*glow+vec3(.35,.30,.19)*disc,1);
        return;
    }
    vec3 n = normalize(surface_normal);
    vec3 colour = base_colour * vertex_tint;
    if (material == 0) {
        vec2 edge = min(texture_uv, 1.0 - texture_uv);
        colour *= mix(.72, 1.0, smoothstep(.006, .026, min(edge.x, edge.y)));
        pixel = vec4(colour * (vec3(.89,.96,1.06)*(.58+.11*n.y) +
                     vec3(1.0,.87,.65)*max(dot(n, sun), 0.0)*.51), 1.0);
        return;
    }

    vec2 detail;
    float roughness = .87;
    float relief = .013;
    if (material == 1) {
        detail = surface_detail(n, 0.0, .61);
        float bank = smoothstep(.35, .93, n.y);
        float mottling = noise(world * 1.14);
        vec3 soil = mix(vec3(.32,.253,.196), vec3(.48,.378,.277), mottling);
        colour = mix(soil, colour * (.86 + .28*mottling), bank);
        relief = mix(.018, .010, bank);
    } else if (material == 2) {
        detail = texture(material_atlas, vec3(grain_uv * vec2(1.9, .66) + vec2(.13, .41), 1.0)).rg;
        colour = mix(colour * .86, vec3(.42,.35,.267), .26 * detail.r);
        roughness = .74;
        relief = .006;
    } else if (material == 3) {
        detail = surface_detail(n, 2.0, .96);
        float edge = smoothstep(.42, .50, abs(local.x));
        colour *= 1.0 - .13*edge;
        relief = .0024;
    } else {
        detail = surface_detail(n, float(material - 1), .8);
        relief = .008;
    }

    colour *= mix(.71, 1.29, detail.r);
    vec3 bump = relief_normal(n, detail.g * relief);
    float shadow = sunlight(n);
    float diffuse = max(dot(bump, sun), 0.0);
    float sky = .29 + .28 * (bump.y * .5 + .5);
    float cavity = mix(.79, 1.0, smoothstep(.18, .64, detail.g));
    vec3 view = normalize(eye - world);
    vec3 half_vector = normalize(view + sun);
    float specular = pow(max(dot(bump, half_vector), 0.0), mix(42.0, 13.0, roughness));
    specular *= diffuse * shadow * (1.0 - roughness) * .065;
    vec3 irradiance = vec3(.79,.89,1.05) * sky * cavity +
                      vec3(1.13,.96,.78) * diffuse * shadow * .87;
    vec3 lit = sqrt(max(colour * colour * irradiance + vec3(specular), vec3(0.0)));
    float fog = 1.0 - exp(-pow(length(world - eye) * .025, 1.52));
    lit = mix(lit, haze, fog * .88);
    pixel = vec4(lit, 1.0);
}

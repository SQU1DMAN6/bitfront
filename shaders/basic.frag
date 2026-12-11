#version 330 core
in vec3 world, surface_normal, vertex_tint, local, light_clip;
in vec2 texture_uv, grain_uv;
uniform int material;
uniform vec3 eye, base_colour, view_forward, view_right, view_up;
uniform vec2 sky_scale;
uniform bool diagnostic;
out vec4 pixel;
uniform vec3 sun, sun_colour;
uniform float sun_power, ambient_power, shadow_bias;
uniform int render_view;
uniform vec4 surfaces[8];
uniform sampler2D concrete_normal, albedo_map, normal_map, rough_map, metal_map, ao_map, height_map;
uniform int map_mask;
in vec4 surface_tangent;
uniform sampler2DArray material_atlas;
uniform sampler2DShadow sun_depth;
uniform vec3 haze;
uniform float fog_density, cloud_cover, shadow_filter;
const float pi = 3.14159265359;

vec3 linear_colour(vec3 colour)
{
    return mix(colour / 12.92, pow((colour + .055) / 1.055, vec3(2.4)),
               step(vec3(.04045), colour));
}

vec3 hemisphere(vec3 n)
{
    return mix(vec3(.29,.21,.16), vec3(.76,.88,1.08), n.y * .5 + .5);
}

vec3 fresnel(float theta, vec3 f0)
{
    return f0 + (1.0 - f0) * pow(1.0 - theta, 5.0);
}

float smith(float cosine, float alpha2)
{
    return 2.0 * cosine / max(cosine + sqrt(alpha2 + (1.0-alpha2)*cosine*cosine), .0001);
}

vec3 normal_sample(sampler2D map, vec2 uv, vec3 n)
{
    vec3 t = normalize(surface_tangent.xyz - n * dot(n, surface_tangent.xyz));
    vec3 b = cross(n, t) * surface_tangent.w;
    return normalize(mat3(t, b, n) * (texture(map, uv).xyz * 2.0 - 1.0));
}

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
    if (any(lessThan(uvz, vec3(0))) || any(greaterThan(uvz, vec3(1)))) {
        return 1.0;
    }
    uvz.z -= shadow_bias * mix(1.5, .5, max(dot(n, sun), 0.0));
    vec2 delta = texel * shadow_filter * vec2(.86, 1.22);
    return .25 * (texture(sun_depth, uvz + vec3(delta, 0.0)) +
                  texture(sun_depth, uvz - vec3(delta, 0.0)) +
                  texture(sun_depth, uvz + vec3(-delta.y, delta.x, 0.0)) +
                  texture(sun_depth, uvz + vec3(delta.y, -delta.x, 0.0)));
}

void main()
{
    if (material == -1) {
        if (render_view != 0) {
            pixel = vec4(vec3(.035), 0);
            return;
        }
        if (diagnostic) {
            float halo=exp(-dot(local.xy,local.xy)*1.3);
            pixel=vec4(mix(vec3(.018,.033,.052),vec3(.073,.133,.18),halo),0);
            return;
        }
        vec3 dir=normalize(view_forward+view_right*local.x*sky_scale.x+
                           view_up*local.y*sky_scale.y);
        vec3 sky=mix(haze,mix(vec3(.13,.29,.52),vec3(.27,.33,.39),cloud_cover),
                     smoothstep(-.06,.72,dir.y));
        float solar = max(dot(dir,sun),0.0);
        vec3 p=vec3(dir.xz/max(dir.y+.16,.09)*1.5,1.4);
        float clouds=noise(p)*.62+noise(p*2.52)*.27+noise(p*5.7)*.11;
        float layer=smoothstep(.62-cloud_cover*.46,.78-cloud_cover*.35,clouds);
        sky=mix(sky,mix(vec3(.34,.37,.39),vec3(.63,.65,.65),clouds),layer*smoothstep(-.06,.18,dir.y));
        pixel=vec4(sky+sun_colour*(1.-cloud_cover)*(.12*pow(solar,20.)+
                          (1.-layer)*2.1*smoothstep(.99955,.99985,solar)),0);
        return;
    }

    vec3 n = normalize(surface_normal);
    vec3 tint = base_colour * vertex_tint;
    vec4 surface = surfaces[material];
    vec2 detail = vec2(.5);
    float roughness = surface.x, metallic = surface.y, ao = surface.z;
    // World-space macro variation crosses UV seams and neighbouring props.
    vec2 plane = abs(n.y) > .55 ? world.xz : (abs(n.x) > abs(n.z) ? world.zy : world.xy);
    vec2 broad = texture(material_atlas,vec3(plane*.043+vec2(.17,.39),0),2.2).rg;
    float stain = smoothstep(.34,.67,broad.r);
    float relief = surface.w;
    if (material == 0) {
        vec2 edge = min(texture_uv, 1.0 - texture_uv);
        tint *= mix(.72, 1.0, smoothstep(.006, .026, min(edge.x, edge.y)));
    } else if (material == 1 || material == 6) {
        vec2 soil_uv=plane*mat2(.83,.55,-.55,.83);
        detail=texture(material_atlas,vec3(soil_uv*.59+broad*.085,0)).rg;
        float granules=smoothstep(.39,.67,detail.r);
        float wet=material==6 ? smoothstep(.27,.80,stain*.68+detail.g*.32)*smoothstep(.71,.97,n.y)*(1.-smoothstep(.18,1.2,world.y))
                              : .14*stain*max(n.y,0.);
        tint=mix(tint*vec3(.87,.82,.76),tint*vec3(1.12,1.06,.96),granules);
        tint=mix(tint,tint*vec3(.58,.60,.61),wet);
        roughness=mix(.96-.10*granules,.29+.14*detail.r,wet);
        relief *= mix(1.16,.22,wet);
        ao *= mix(.86,1.,detail.g);
    } else if (material == 2) {
        detail=texture(material_atlas,vec3(grain_uv*vec2(1.05,.55)+broad*.021,1)).rg;
        float fibres=smoothstep(.24,.79,detail.r);
        float bleached=smoothstep(.30,.68,broad.r*.57+fibres*.43);
        tint=mix(tint*vec3(.75,.74,.76),vec3(.48,.427,.348),bleached);
        tint *= mix(.77,1.08,fibres);
        roughness=clamp(surface.x+.14*bleached-.12*detail.g,0.,1.);
    } else if (material == 3) {
        detail=surface_detail(n,2,.74);
        float end=smoothstep(.32,.49,abs(local.x));
        float fold=.5+.5*sin(32.*local.x+8.*local.z+5.*broad.r);
        tint *= mix(.79,1.08,stain) * (1.-end*.16*fold);
        roughness=surface.x-.12*stain+.04*fold;
        detail.g+=.26*end*fold;
    } else if (material == 4) {
        detail=texture(material_atlas,vec3(plane*.79,3)).rg;
        tint=mix(tint*vec3(.71,.81,.66),tint*vec3(1.22,1.07,.76),stain);
        roughness=surface.x-.08*detail.r;
    } else if (material == 5) {
        detail=texture(material_atlas,vec3(plane*.91,4)).rg;
        float runoff=smoothstep(.35,.66,texture(material_atlas,vec3(plane*vec2(.22,.073),0)).r);
        float damp=stain*(.62+.38*runoff*(1.-max(n.y,0.)));
        tint=mix(tint*vec3(.92,.92,.87),tint*vec3(.62,.60,.52),damp);
        roughness=surface.x-.14*damp;
    } else {
        detail=texture(material_atlas,vec3(plane*1.34,4)).rg;
        vec3 border = smoothstep(vec3(.43),vec3(.5),abs(local));
        float rim = max(min(border.x,border.y),max(min(border.x,border.z),min(border.y,border.z)));
        float oxide = smoothstep(.36,.64,broad.r*.70 + detail.r*.30 - rim*.16);
        metallic=surface.y*(1.-oxide);
        tint=mix(tint*vec3(.80,.81,.83),mix(vec3(.20,.135,.086),vec3(.42,.237,.124),detail.r),oxide);
        roughness=mix(.34+.18*detail.g,.78+.16*detail.r,oxide);
        relief *= oxide;
    }

    vec3 base = linear_colour(clamp(tint * mix(.76,1.24,detail.r), 0.0, 1.0));
    vec3 bump = relief_normal(n, detail.g * relief);
    if (material == 5) {
        bump = normal_sample(concrete_normal, texture_uv * 1.45, bump);
    } else if (material == 7) {
        if ((map_mask & 1) != 0) { base = texture(albedo_map, texture_uv).rgb; }
        if ((map_mask & 2) != 0) { bump = normal_sample(normal_map, texture_uv, bump); }
        if ((map_mask & 4) != 0) { roughness = texture(rough_map, texture_uv).r; }
        if ((map_mask & 8) != 0) { metallic = texture(metal_map, texture_uv).r; }
        if ((map_mask & 16) != 0) { ao = texture(ao_map, texture_uv).r; }
        if ((map_mask & 32) != 0) {
            bump = relief_normal(bump, texture(height_map, texture_uv).r * .006);
        }
    }
    roughness = clamp(roughness, .065, 1.0);
    if (render_view == 1) { pixel = vec4(base, 0); return; }
    if (render_view == 2) { pixel = vec4(bump * .5 + .5, 0); return; }
    if (render_view == 3) { pixel = vec4(vec3(roughness), 0); return; }
    if (render_view == 4) { pixel = vec4(vec3(metallic), 0); return; }

    vec3 v = normalize(eye - world);
    vec3 h = normalize(v + sun);
    float nv = max(dot(bump,v), .0001), nl = max(dot(bump,sun), 0.0);
    float nh = max(dot(bump,h), 0.0), vh = max(dot(v,h), 0.0);
    vec3 f0 = mix(vec3(.04), base, metallic);
    vec3 f = fresnel(vh, f0);
    float a2 = pow(roughness, 4.0);
    float d = nh*nh*(a2-1.0)+1.0;
    float ggx = a2 / max(pi*d*d, .000001);
    float visibility = smith(nv,a2) * smith(nl,a2);
    vec3 specular = f * (ggx*visibility / max(4.0*nv*nl,.0001));
    vec3 diffuse = (1.0-f)*(1.0-metallic)*base / pi;
    float shadow = material == 0 ? 1.0 : sunlight(n);
    vec3 direct = (diffuse+specular)*sun_colour*(sun_power*nl*shadow);
    vec3 reflectance = (f0 + (max(vec3(1.0-roughness),f0)-f0)*pow(1.0-nv,5.0)) * mix(.68,.22,roughness);
    vec3 reflection = reflect(-v,bump);
    vec3 indirect = ambient_power * ao *
        (base*(1.0-metallic)*hemisphere(bump) +
         reflectance*hemisphere(mix(reflection, bump, roughness*.7)));
    float fog = material == 0 ? 0.0 : 1.0-exp(-length(world-eye)*fog_density);
    vec3 lit = mix(direct+indirect,haze,fog);
    float ambient_fraction = clamp((1.-fog)*dot(indirect,vec3(.2126,.7152,.0722)) /
                                   max(dot(lit,vec3(.2126,.7152,.0722)),.001), 0.0,1.0);
    pixel = vec4(lit, ambient_fraction);
}

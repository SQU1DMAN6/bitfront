#version 330 core
in vec3 world, surface_normal, vertex_tint, local, light_clip;
in vec2 texture_uv, grain_uv;
in float timber_end;
in vec2 interpolated_probe;
uniform int material;
uniform vec3 eye, view_forward, view_right, view_up;
flat in vec3 draw_colour;
uniform vec2 sky_scale;
uniform bool diagnostic, earth_cut, contact_active;
uniform vec3 character_contact[3];
out vec4 pixel;
uniform vec3 sun, sun_colour;
uniform float sun_power, ambient_power, shadow_bias;
uniform int render_view;
uniform vec4 surfaces[13];
uniform sampler2D concrete_normal, albedo_map, normal_map, rough_map, metal_map, ao_map, height_map;
uniform int map_mask;
in vec4 surface_tangent;
uniform sampler2DArray material_atlas;
uniform sampler2DShadow sun_depth;
uniform vec3 haze;
uniform float fog_density, cloud_cover, shadow_filter, local_shadow_distance;
uniform sampler3D ambient_field;
uniform bool indirect_enabled, vertex_indirect;
uniform vec3 field_origin, field_inverse_extent;
const float pi = 3.14159265359;

vec3 linear_colour(vec3 colour)
{
    return mix(colour / 12.92, pow((colour + .055) / 1.055, vec3(2.4)),
               step(vec3(.04045), colour));
}

vec3 clear_air(float elevation)
{
    return mix(haze,mix(vec3(.13,.29,.52),vec3(.27,.33,.39),cloud_cover),
               smoothstep(-.06,.72,elevation));
}

vec3 hemisphere(vec3 n)
{
    float sky = smoothstep(-.43,.93,n.y);
    return mix(vec3(.26,.22,.18), mix(vec3(.70,.83,1.04),vec3(.79,.87,.96),cloud_cover),sky);
}

vec2 coverage_and_return(vec3 geometry_normal)
{
    if (!indirect_enabled) {
        return vec2(1.,0.);
    }
    vec2 field = interpolated_probe;
    if (!vertex_indirect) {
        vec3 p = (world + geometry_normal*.31 - field_origin)*field_inverse_extent;
        vec3 edge = min(p, 1.0-p);
        float coverage = smoothstep(0.,.064,min(edge.x,min(edge.y,edge.z)));
        field = mix(vec2(1.,.37),texture(ambient_field,p).rg,coverage);
    }
    return vec2(mix(.22,1.,field.r), field.g * mix(.65,1.,field.r));
}

float fifth(float v)
{
    float squared=v*v;
    return squared*squared*v;
}

vec3 fresnel(float theta, vec3 f0)
{
    return f0 + (1.0 - f0) * fifth(1.0-theta);
}

float smith_denominator(float cosine, float alpha2)
{
    return cosine + sqrt(alpha2 + (1.0-alpha2)*cosine*cosine);
}

vec3 normal_sample(sampler2D map, vec2 uv, vec3 n)
{
    vec3 t = normalize(surface_tangent.xyz - n * dot(n, surface_tangent.xyz));
    vec3 b = cross(n, t) * surface_tangent.w;
    return normalize(mat3(t, b, n) * (texture(map, uv).xyz * 2.0 - 1.0));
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

vec2 earth_grains(vec3 n, vec2 broad)
{
    // The same metre scale follows the face of the cut, even
    // where a horizontal projection is nearly edge-on.
    vec3 p = world * vec3(.53,.53,.53);
    vec3 dx = dFdx(p), dy = dFdy(p);
    vec3 w = max(abs(n)-.22,0.);
    w *= w;
    w *= w;
    w /= dot(w,vec3(1.));
    mat2 rotation = mat2(.85,.527,-.527,.85);
    vec2 warp = broad * vec2(.072,-.114);
    vec2 grains = vec2(0.);
    if (w.x > .001) {
        grains += w.x * textureGrad(material_atlas,vec3(rotation*p.zy+warp+vec2(.39,.13),4),
                                    rotation*dx.zy,rotation*dy.zy).rg;
    }
    if (w.y > .001) {
        vec2 soil = textureGrad(material_atlas,vec3(rotation*p.xz-warp+vec2(.20,.63),0),
                                rotation*dx.xz,rotation*dy.xz).rg;
        vec2 rubble = textureGrad(material_atlas,vec3(p.zx*.81+warp+vec2(.58,.31),4),
                                  dx.zx*.81,dy.zx*.81).rg;
        grains += w.y * mix(soil,rubble,.43+.27*broad.g);
    }
    if (w.z > .001) {
        grains += w.z * textureGrad(material_atlas,vec3(rotation*p.xy-warp+vec2(.72,.26),4),
                                    rotation*dx.xy,rotation*dy.xy).rg;
    }
    return grains;
}

float sunlight(vec3 n, float view_distance)
{
    float nearby = local_shadow_distance <= 0. ? 1. :
                   1. - smoothstep(.72*local_shadow_distance,
                                   local_shadow_distance, length(world.xz-eye.xz));
    if (nearby <= 0.) return 1.;
    vec3 uvz = light_clip * .5 + .5;
    float texel = 1.0 / float(textureSize(sun_depth, 0).x);
    if (any(lessThan(uvz, vec3(0))) || any(greaterThan(uvz, vec3(1)))) {
        return 1.0;
    }
    uvz.z -= shadow_bias * mix(1.45, .33, max(dot(n, sun), 0.0));
    vec2 delta = texel * shadow_filter * vec2(.86, 1.22);
    if (material == 4) {
        return mix(1.,texture(sun_depth,uvz),nearby);
    }
    vec3 edge = min(uvz,1.0-uvz);
    float margin = smoothstep(0.,.021,min(edge.x,min(edge.y,edge.z)));
    if (local_shadow_distance > 0. && view_distance >= 22.) {
        return mix(1.,texture(sun_depth,uvz),nearby*margin);
    }
    float pcf = .25 * (texture(sun_depth, uvz + vec3(delta, 0.0)) +
                  texture(sun_depth, uvz - vec3(delta, 0.0)) +
                  texture(sun_depth, uvz + vec3(-delta.y, delta.x, 0.0)) +
                  texture(sun_depth, uvz + vec3(delta.y, -delta.x, 0.0)));
    if (local_shadow_distance > 0. && view_distance > 17.) {
        pcf = mix(pcf,texture(sun_depth,uvz),smoothstep(17.,22.,view_distance));
    }
    return mix(1.,pcf,nearby*margin);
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
        vec3 sky=clear_air(dir.y);
        float solar = max(dot(dir,sun),0.0);
        vec2 p=dir.xz/max(dir.y+.17,.13);
        float major=texture(material_atlas,vec3(p*.099+vec2(.43,.69),0),.75).r;
        float wisps=texture(material_atlas,vec3(mat2(.70,.71,-.71,.70)*p*.27+vec2(.23,.18),4),.6).r;
        float clouds=clamp((.77*major+.23*wisps-.5)*1.56+.5,0.,1.);
        float layer=smoothstep(.62-cloud_cover*.46,.78-cloud_cover*.35,clouds);
        sky=mix(sky,mix(vec3(.34,.37,.39),vec3(.63,.65,.65),clouds),layer*smoothstep(-.06,.18,dir.y));
        float bloom=fifth(solar);
        bloom*=bloom;
        pixel=vec4(sky+sun_colour*(1.-cloud_cover)*(.12*bloom*bloom+
                          (1.-layer)*2.1*smoothstep(.99955,.99985,solar)),0);
        return;
    }

    vec3 n = normalize(surface_normal);
    vec3 tint = draw_colour * vertex_tint;
    vec4 surface = surfaces[material];
    vec2 detail = vec2(.5);
    float roughness = surface.x, metallic = surface.y, ao = surface.z;
    // World-space macro variation crosses UV seams and neighbouring props.
    vec2 plane = abs(n.y) > .55 ? world.xz : (abs(n.x) > abs(n.z) ? world.zy : world.xy);
    // The height-field projection avoids axis switches on steep banks and ruts.
    if (material == 1 || material == 6) {
        plane = world.xz + world.y * vec2(.26,.63);
    }
    vec2 broad = texture(material_atlas,vec3(plane*.054+vec2(.17,.39),0),1.65).rg;
    float stain = smoothstep(.32,.69,broad.r);
    float relief = surface.w;
    float relief_detail = .5;
    if (material == 0) {
        vec2 edge = min(texture_uv, 1.0 - texture_uv);
        tint *= mix(.72, 1.0, smoothstep(.006, .026, min(edge.x, edge.y)));
    } else if (earth_cut) {
        detail = earth_grains(n,broad);
        float exposed = 1.-smoothstep(.42,.93,n.y);
        float loose = smoothstep(.36,.69,detail.r);
        float aggregate = smoothstep(.50,.69,.53*detail.g+.47*detail.r);
        // Pale deposits emerge at interrupted seams, with
        // darker fines and smaller grains inside each patch.
        float height = world.y + .032*world.x - .044*world.z + .45*(broad.g-.5);
        float seam = (1.-smoothstep(.047,.25,abs(height+.92+.19*(detail.r-.5)))) *
                     smoothstep(.29,.59,broad.r) * exposed;
        float floor_compaction = (1.-exposed)*smoothstep(.63,1.7,-world.y);
        vec3 grain_colour = mix(vec3(.86,.83,.78),vec3(1.14,1.10,1.04),loose);
        tint *= mix(grain_colour,vec3(1.),.38*floor_compaction);
        tint = mix(tint,tint*vec3(1.29,1.34,1.43),
                   (.68*seam+.30*exposed)*aggregate);
        tint *= mix(.92,1.05,stain+.04*aggregate);
        roughness = .96 - .10*floor_compaction - .105*aggregate + .035*seam;
        relief *= mix(1.33,2.2,exposed)*(1.-.46*floor_compaction);
        relief_detail = mix(detail.g,detail.r,.22);
    } else if (material == 1 || material == 6) {
        vec2 soil_uv=plane*mat2(.83,.55,-.55,.83);
        detail=texture(material_atlas,vec3(soil_uv*.53+broad*.12,0)).rg;
        float grains=smoothstep(.32,.73,detail.r);
        float compacted=smoothstep(.35,.68,stain*.67+detail.r*.33);
        float wet=material==6 || local_shadow_distance > 0. ? smoothstep(.37,.77,stain*.71+detail.g*.29)*
                                 smoothstep(.72,.98,n.y)*(1.-smoothstep(.03,.88,world.y))
                              : .12*stain*max(n.y,0.);
        if (local_shadow_distance > 0.) {
            float rut = smoothstep(.03,.42,abs(abs(world.x+6.)-.61));
            float trench_floor = (1.-smoothstep(-1.52,-1.14,world.y))*smoothstep(.54,.88,n.y);
            wet *= max(.28+.53*trench_floor, .61*(1.-rut));
            vec2 fine = texture(material_atlas,vec3(plane*1.66,4)).rg;
            detail = mix(detail,fine,.34);
            tint *= mix(vec3(.83,.89,.95),vec3(1.08,1.07,1.02),fine.r);
        }
        tint*=mix(vec3(.83,.77,.70),vec3(1.13,1.07,1.01),grains);
        tint*=mix(vec3(1.08,1.04,.98),vec3(.85,.84,.82),compacted);
        tint*=mix(vec3(1),vec3(.70,.71,.72),wet);
        roughness=mix(.97-.11*compacted-.047*grains,.30+.16*detail.r,wet);
        relief*=mix(1.0,.23,max(wet,.72*compacted));
        relief_detail=detail.g;
    } else if (material == 2) {
        detail=texture(material_atlas,vec3(grain_uv*vec2(.93,.63)+broad*.021,1)).rg;
        float fibres=smoothstep(.23,.80,detail.r);
        float exposed=mix(.45,1.,smoothstep(-.15,.77,n.y));
        float silver=exposed*smoothstep(.26,.70,broad.r*.66+fibres*.34);
        float dirt=(1.0-exposed)*stain;
        tint=mix(tint*vec3(.82,.78,.72),vec3(.50,.458,.390),silver);
        tint*=mix(.72,1.13,fibres)*(1.-.14*dirt);
        roughness=surface.x+.14*silver-.14*detail.g+.08*timber_end+.10*dirt;
        relief_detail=detail.g;
    } else if (material == 3) {
        detail=texture(material_atlas,vec3(grain_uv,2)).rg;
        float end=smoothstep(.28,.49,abs(local.x));
        float fold=.5+.5*sin(28.*local.x+8.*local.z+5.*broad.r);
        float dirt=smoothstep(-.08,.42,-local.y)*mix(.28,.68,stain);
        tint*=mix(vec3(.85,.90,.89),vec3(1.08,1.06,.99),stain)*(1.-end*.17*fold);
        tint=mix(tint,tint*vec3(.67,.60,.48),dirt);
        roughness=surface.x-.071*detail.r+.067*dirt+.039*fold;
        relief_detail=detail.g+.23*end*fold;
    } else if (material == 4) {
        detail=texture(material_atlas,vec3(world.xz*.38,3)).rg;
        tint*=mix(vec3(.76,.83,.76),vec3(1.15,1.09,.83),stain);
        roughness=surface.x-.05*detail.r;
        relief_detail=detail.g;
    } else if (material == 5) {
        detail=texture(material_atlas,vec3(plane*.71,4)).rg;
        float runoff=smoothstep(.31,.69,texture(material_atlas,vec3(plane*vec2(.24,.055),0)).r);
        float streak=(1.-max(n.y,0.))*runoff;
        float damp=stain*(.52+.48*streak);
        tint*=mix(vec3(.94,.93,.89),vec3(.70,.67,.58),damp);
        roughness=surface.x-.17*damp+.07*detail.r;
        relief_detail=detail.g;
    } else if (material >= 8) {
        vec2 fabric=texture_uv*vec2(9.,14.);
        if (material == 8 || material == 9) {
            detail=texture(material_atlas,vec3(fabric,2)).rg;
        } else {
            float contrast=material == 11 ? .24 : .57;
            detail=mix(vec2(.5),texture(material_atlas,vec3(fabric*.65,4)).rg,contrast);
        }
        if (material == 8) {
            vec2 p=texture_uv*vec2(2.,2.55);
            float macro=texture(material_atlas,vec3(p,0)).r;
            float shape=texture(material_atlas,vec3(p*2.2,4)).g;
            float mask=macro*.73+shape*.27;
            vec3 field=mix(vec3(.35,.35,.23),vec3(.55,.50,.35),smoothstep(.41,.46,mask));
            field=mix(field,vec3(.24,.26,.18),smoothstep(.58,.61,mask));
            field=mix(field,vec3(.64,.57,.41),smoothstep(.68,.72,mask));
            tint*=field;
        }
        if (material == 12) {
            float wear=smoothstep(.51,.75,detail.g);
            tint=mix(tint,tint*vec3(1.45,1.48,1.5),wear*.48);
            roughness=mix(roughness,.33,wear);
        }
        relief_detail=detail.g;
    } else {
        detail=texture(material_atlas,vec3(plane*1.17,4)).rg;
        vec3 border = smoothstep(vec3(.43),vec3(.5),abs(local));
        float rim = max(min(border.x,border.y),max(min(border.x,border.z),min(border.y,border.z)));
        float oxide=smoothstep(.36,.64,broad.r*.78+detail.r*.22-rim*.14);
        metallic=surface.y*(1.-oxide);
        tint=mix(tint*vec3(.78,.80,.82),mix(vec3(.188,.119,.080),vec3(.41,.235,.126),detail.r),oxide);
        roughness=mix(.34+.15*detail.g,.78+.16*detail.r,oxide);
        relief*=oxide;
        relief_detail=detail.g;
    }

    vec3 base = linear_colour(clamp(tint * mix(.84,1.16,detail.r), 0.0, 1.0));
    vec3 bump = material == 4 ? n : relief_normal(n, relief_detail * relief);
    if (material == 5) {
        bump = normal_sample(concrete_normal, texture_uv * 2.15, bump);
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
    if (render_view == 9) { pixel = vec4(stain, detail.r, clamp(relief_detail,0.,1.), 0); return; }

    vec3 sight = eye - world;
    float view_distance = length(sight);
    vec3 v = sight / max(view_distance,.0001);
    vec2 transport = material == 0 ? vec2(1.,0.) : coverage_and_return(n);
    vec3 ambient = hemisphere(bump)*transport.x +
                   vec3(.105,.074,.047)*transport.y*(.70-.27*bump.y);
    float nl = max(dot(bump,sun), 0.0);
    float shadow = material == 0 ? 1.0 : sunlight(n,view_distance);
    vec3 direct, indirect;
    if (material == 4) {
        // Matte, broad vegetation light response, with a small
        // transmission term through the thin blade.
        float back = max(-dot(n,sun),0.0);
        direct = base * (.95*nl + .17*back) * sun_colour * (sun_power * shadow / pi);
        indirect = ambient_power * ao * (base + vec3(.008)) * ambient;
    } else {
        vec3 h = normalize(v + sun);
        float nv = max(dot(bump,v), .0001);
        float nh = max(dot(bump,h), 0.0), vh = max(dot(v,h), 0.0);
        vec3 f0 = mix(vec3(.04), base, metallic);
        vec3 f = fresnel(vh, f0);
        float a2 = roughness*roughness;
        a2 *= a2;
        float d = nh*nh*(a2-1.0)+1.0;
        float ggx = a2 / max(pi*d*d, .000001);
        float visibility = smith_denominator(nv,a2)*smith_denominator(nl,a2);
        vec3 specular = f * (ggx / max(visibility,.0001));
        vec3 diffuse = (1.0-f)*(1.0-metallic)*base / pi;
        direct = (diffuse+specular)*sun_colour*(sun_power*nl*shadow);
        vec3 reflectance = (f0 + (max(vec3(1.0-roughness),f0)-f0)*fifth(1.0-nv)) * mix(.68,.22,roughness);
        vec3 reflection = reflect(-v,bump);
        vec3 glossy_sky = hemisphere(mix(reflection,bump,roughness*.7)) * transport.x;
        indirect = ambient_power * ao * (base*(1.0-metallic)*ambient + reflectance*glossy_sky);
    }
    if (render_view == 8) { pixel = vec4(indirect, 0); return; }
    float air_height = mix(1.10,.66,smoothstep(-1.8,9.,(eye.y+world.y)*.5));
    if (contact_active && (material == 1 || material == 2 || material == 5) &&
        n.y > .50 && distance(world.xz,character_contact[2].xz)<.91) {
        float contact = 0.;
        for(int i=0;i<3;i++) {
            vec3 point=character_contact[i];
            float radius=(i==2?.48:.27)+.14*point.y;
            float footprint=length(world.xz-point.xz)/radius;
            float strength=(1.-smoothstep(.07,i==2?.65:.32,point.y))*.46;
            contact=max(contact,strength*(1.-smoothstep(.12,1.,footprint)));
        }
        direct*=1.-contact*.76;
        indirect*=1.-contact;
    }
    float fog = material == 0 ? 0.0 : 1.0-exp(-view_distance*fog_density*air_height*(local_shadow_distance > 0. ? .63 : 1.));
    vec3 lit = mix(direct+indirect,clear_air(-v.y),fog);
    float ambient_fraction = clamp((1.-fog)*dot(indirect,vec3(.2126,.7152,.0722)) /
                                   max(dot(lit,vec3(.2126,.7152,.0722)),.001), 0.0,1.0);
    pixel = vec4(lit, ambient_fraction);
}

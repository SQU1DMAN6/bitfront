#version 330 core
in vec2 uv;
out vec4 pixel;
uniform sampler2D hdr, depth_map, shadow_map;
uniform int render_view;
uniform bool ao_enabled;
uniform float exposure, ao_radius, ao_strength;
uniform vec2 projection_scale;
uniform bool camera_enabled;
uniform vec4 optical_response;
uniform vec3 shutter_turn, shutter_travel;

float view_depth(float z)
{
    return .055 * 160.0 / (160.0 - z * (160.0 - .055));
}

float occlusion(vec2 centre, float z, vec2 reciprocal_gradient)
{
    const vec2 taps[6] = vec2[6](vec2(.35,.08),vec2(-.24,.27),vec2(-.11,-.35),
                                vec2(.22,.92),vec2(-.91,-.26),vec2(.69,-.66));
    float detected = 0.;
    vec2 scale = min(ao_radius*projection_scale/max(z,.14)*.5,vec2(.072));
    // A silhouette can span a 2x2 derivative quad. Limit
    // extrapolation when that quad crosses depth layers.
    vec2 slope = clamp(reciprocal_gradient*scale*z,vec2(-.46),vec2(.46));
    vec2 to_metres=scale*2./projection_scale;
    float inverse_radius2=1./(ao_radius*ao_radius);
    for (int i=0; i<6; i++) {
        vec2 at = centre+taps[i]*scale;
        float sample_z = view_depth(texture(depth_map,at).r);
        float gap = z-sample_z*(1.+dot(slope,taps[i]));
        float eye_gap = z-sample_z;
        vec2 offset = taps[i]*sample_z*to_metres;
        float range2 = (dot(offset,offset)+eye_gap*eye_gap)*inverse_radius2;
        detected += smoothstep(.009,.064,gap)*(1.-smoothstep(.28,1.,range2));
    }
    return detected * .188;
}

vec3 display_colour(vec3 c)
{
    return mix(c*12.92, 1.055*pow(c,vec3(1.0/2.4))-.055, step(vec3(.0031308),c));
}

float film_grain(vec2 cell)
{
    vec3 p = fract(vec3(cell.xyx)*.1031);
    p += dot(p,p.yzx+33.33);
    return fract((p.x+p.y)*p.z)-.5;
}

void main()
{
    vec2 source=uv, aperture=uv*2.-1.;
    float radial2=0.;
    if (camera_enabled) {
        float aspect=projection_scale.y/projection_scale.x;
        vec2 lens=aperture*vec2(aspect,1.);
        radial2=dot(lens,lens)/(aspect*aspect+1.);
        source=.5+.5*aperture*(1.-max(optical_response.x,0.)+optical_response.x*radial2);
    }
    vec4 sample_hdr=texture(hdr,source);
    vec3 result = sample_hdr.rgb;
    if (camera_enabled) {
        if (dot(abs(shutter_turn)+abs(shutter_travel),vec3(1.)) > 1e-6) {
            float z=view_depth(texture(depth_map,source).r);
            vec2 rotation=shutter_turn.xy+shutter_turn.z*vec2(aperture.y,-aperture.x);
            vec2 travel=(shutter_travel.xy-aperture*shutter_travel.z/projection_scale)/max(.4,z);
            vec2 smear=.5*(rotation+travel)*projection_scale;
            smear*=min(1.,.009/max(length(smear),1e-5));
            result=.54*result+.29*texture(hdr,source+.5*smear).rgb+
                   .17*texture(hdr,source+smear).rgb;
        }
        if (optical_response.w > 0.) {
            vec2 offset=.5*aperture*radial2*optical_response.w;
            result.r=.55*result.r+.45*texture(hdr,source+offset).r;
            result.b=.55*result.b+.45*texture(hdr,source-offset).b;
        }
    }
    if (render_view == 6) {
        result = vec3(texture(shadow_map,uv).r);
    } else if (render_view == 5) {
        result = vec3(1.0-log2(1.0+view_depth(texture(depth_map,uv).r))/log2(161.0));
    } else if (render_view == 0 || render_view == 7 || render_view == 8) {
        float factor = 0.0;
        if ((ao_enabled && render_view == 0) || render_view == 7) {
            float depth = texture(depth_map,source).r;
            float z = view_depth(depth);
            vec2 dz=vec2(dFdx(1./z),dFdy(1./z));
            vec2 gradient=dz*vec2(textureSize(depth_map,0));
            if (camera_enabled) {
                vec2 x=dFdx(source), y=dFdy(source);
                float determinant=x.x*y.y-x.y*y.x;
                gradient=vec2(y.y*dz.x-x.y*dz.y,x.x*dz.y-y.x*dz.x)/max(determinant,1e-10);
            }
            if (depth < .999999 && z < 25.) {
                factor = occlusion(source, z, gradient) * (1.-smoothstep(14.,25.,z));
            }
        }
        if (render_view == 7) {
            result = vec3(1.0-factor);
        } else {
            float lens_gain=camera_enabled ? 1.-optical_response.y*radial2*radial2 : 1.;
            vec3 x = max(result * (1.0 - min(.6,factor * ao_strength) * sample_hdr.a) *
                         exposure * lens_gain, vec3(0));
            result = clamp((x*(2.51*x+.03))/(x*(2.43*x+.59)+.14),0.0,1.0);
            if (camera_enabled && optical_response.z > 0.) {
                float light=dot(result,vec3(.2126,.7152,.0722));
                result+=film_grain(floor(gl_FragCoord.xy))*optical_response.z*
                        (.25+.75*sqrt(max(0.,light)));
            }
        }
    }
    pixel = vec4(render_view == 0 || render_view == 1 || render_view == 8
                 ? display_colour(clamp(result,0.0,1.0)) : result,1.0);
}

// Complete value records and forward-used function declarations.
struct qcm_de1d_layer {
    float3 rgb; float s; float g; float2 xy; float min_b;
    float3 emission; float3 tint; float mfp_a; float latent_b;
    float opacity; float3 mfp_rgb; float3 latent_side;
    float side_shape; float side_amount; float presence; float angular;
    float season_depth; float season_fog_blend; float weather_factor; bool valid;
};
qcm_de1d_layer qcm_de1d_layer_make(float3 rgb, float s, float g, float2 xy, float min_b, float3 emission, float3 tint, float mfp_a, float latent_b, float opacity, float3 mfp_rgb, float3 latent_side, float side_shape, float side_amount, float presence, float angular, float season_depth, float season_fog_blend, float weather_factor, bool valid);
bool qcm_de1d_finite(float x);
bool qcm_de1d_finite3(float3 x);
bool qcm_de1d_finite4(float4 x);
bool qcm_de1d_reference_frame_domain();
bool qcm_de1d_bit(uint w, uint b);
float qcm_de1d_byte(uint w, uint b);
float3 qcm_de1d_packed(uint w);
float qcm_de1d_pow(float x, float e);
float3 qcm_de1d_pow3(float3 x, float e);
float qcm_de1d_sqrt_approx(float x);
float2 qcm_de1d_uv(float2 raw, float4 transform, uint4 words, uint4 r89);
float qcm_de1d_weight(float4 argb, uint ordinal, float gate, float mask, uint4 words);
qcm_de1d_layer qcm_de1d_local(uint4 words, uint4 prefix, uint4 r86, uint4 r87, uint4 r88, uint4 r93, float4 color, float4 normal, float4 tint_sample, float4 medium, float4 emission, float weight, float2 emission_scales);
qcm_de1d_layer qcm_de1d_blend(qcm_de1d_layer p, qcm_de1d_layer c, float w, uint4 words);
qcm_de1d_layer qcm_de1d_post(Surface s, qcm_de1d_layer c, uint4 prefix, uint4 c21, uint4 c23, uint4 c36, uint4 c83, float season, uint instance_flags, float distance_scale, float season_base, float4 weather);
float3 qcm_de1d_world_normal(Surface s, qcm_de1d_layer c, uint4 prefix);
float3 qcm_de1d_f0(qcm_de1d_layer c);
float qcm_de1d_reference_energy(qcm_de1d_layer c, float no_v);
float3 qcm_de1d_angular_tint(qcm_de1d_layer c, float angular_cosine, uint4 prefix);
float3 qcm_de1d_transmission(qcm_de1d_layer c, float3 tint, float energy);
SurfaceLitAttributes qcm_de1d_attributes(Surface s, qcm_de1d_layer c, uint4 prefix);
float3 qcm_de1d_reference_light_back(Surface s, qcm_de1d_layer c, uint4 prefix);
bool qcm_de1d_carrier_finite(qcm_de1d_layer c);
// Own de1d original four-program numeric projection. No donor gate/post.
// requires: mat_core
// NoNativeScreen/Overlay/Weather volume, SeasonEnabledReference highflags64,
// reference distance/pose/emission/analytic lighting+energy+fog/sampling and
// singleOpaque compositor are finite Approximate policies, not native frame.

qcm_de1d_layer qcm_de1d_layer_make(float3 rgb, float s, float g, float2 xy, float min_b, float3 emission, float3 tint, float mfp_a, float latent_b, float opacity, float3 mfp_rgb, float3 latent_side, float side_shape, float side_amount, float presence, float angular, float season_depth, float season_fog_blend, float weather_factor, bool valid) { qcm_de1d_layer result_struct = {rgb, s, g, xy, min_b, emission, tint, mfp_a, latent_b, opacity, mfp_rgb, latent_side, side_shape, side_amount, presence, angular, season_depth, season_fog_blend, weather_factor, valid}; return result_struct; }
bool qcm_de1d_finite(float x) {return x==x&&abs(x)<=3.402823466e+38;}
bool qcm_de1d_finite3(float3 x) {return all(x==x)&&all(abs(x)<=((float3)(3.402823466e+38)));}
bool qcm_de1d_finite4(float4 x) {return all(x==x)&&all(abs(x)<=((float4)(3.402823466e+38)));}
bool qcm_de1d_reference_frame_domain() {
    // C21 uses native distance units. Viewer normalization must be an affine
    // uniform similarity; arbitrary nonuniform matrices cannot infer units.
    precise float3 x = engine_column4(frame.model, 0u).xyz;precise float3 y = engine_column4(frame.model, 1u).xyz;precise float3 z = engine_column4(frame.model, 2u).xyz;
    precise float xx = dot(x,x);precise float yy = dot(y,y);precise float zz = dot(z,z);precise float tolerance = xx*0.00001;
    return qcm_de1d_finite4(engine_column4(frame.model, 0u))&&qcm_de1d_finite4(engine_column4(frame.model, 1u))
        &&qcm_de1d_finite4(engine_column4(frame.model, 2u))&&qcm_de1d_finite4(engine_column4(frame.model, 3u))
        &&xx>0.00000000000000000001&&abs(xx-yy)<=tolerance&&abs(xx-zz)<=tolerance
        &&abs(dot(x,y))<=tolerance&&abs(dot(x,z))<=tolerance&&abs(dot(y,z))<=tolerance
        &&engine_column4(frame.model, 0u).w==0.0&&engine_column4(frame.model, 1u).w==0.0&&engine_column4(frame.model, 2u).w==0.0&&engine_column4(frame.model, 3u).w==1.0;
}
bool qcm_de1d_bit(uint w, uint b) {return (w&(1u<<b))!=0u;}
float qcm_de1d_byte(uint w, uint b) {return float((w>>(8u*b))&255u)*asfloat(0x3b808081u);}
float3 qcm_de1d_packed(uint w) {
    return float3(float2(f16tof32(((w<<4u)&32752u) & 65535u), f16tof32(((w<<4u)&32752u) >> 16u)).x, float2(f16tof32(((w>>7u)&32752u) & 65535u), f16tof32(((w>>7u)&32752u) >> 16u)).x, float2(f16tof32(((w>>22u)<<5u) & 65535u), f16tof32(((w>>22u)<<5u) >> 16u)).x);
}
float qcm_de1d_pow(float x, float e) {
    // Named finite endpoint policy; own admitted positive exponents.
    if (x==0.0) {return select(e>0.0, 0.0, 1.0);}
    return max(exp2(log2(x)*e),0.0);
}
float3 qcm_de1d_pow3(float3 x, float e) {
    return float3(qcm_de1d_pow(x.x,e), qcm_de1d_pow(x.y,e), qcm_de1d_pow(x.z,e));
}
float qcm_de1d_sqrt_approx(float x) {
    // Own1836..1862 signed bits and the original ordered Newton cut.
    precise float r = asfloat(1597463174-(asint(x)>>1));
    precise float rx = r*x; precise float h = r*0.5; precise float product = h*rx;
    return (1.5-product)*rx;
}
float2 qcm_de1d_uv(float2 raw, float4 transform, uint4 words, uint4 r89) {
    // Own1008..1246: primary input, execution6/8/22/30 clear, 1x1 atlas,
    // time0 finite rates; keep centre -> scale -> rotation -> offset order.
    precise float2 centre = float2(f16tof32((r89.w) & 65535u), f16tof32((r89.w) >> 16u));
    precise float2 centered = (raw-((float2)(0.5)))*centre+((float2)(0.5));
    precise float2 scaled = centered*transform.xy;
    precise float angle = float2(f16tof32(((words.z>>22u)<<5u) & 65535u), f16tof32(((words.z>>22u)<<5u) >> 16u)).x;
    precise float sn = sin(angle);precise float cs = cos(angle);
    return float2(cs*scaled.x-sn*scaled.y, sn*scaled.x+cs*scaled.y)+transform.zw;
}
float qcm_de1d_weight(float4 argb, uint ordinal, float gate, float mask, uint4 words) {
    // Own selector4 -> ordinal: actual physicalA for first and physicalR later.
    precise float w = argb[ordinal]*gate;
    if (qcm_de1d_bit(words.x,10u)) {
        precise float q = select(qcm_de1d_bit(words.x,23u), select(mask>0.501960813999176, 1.0, 0.0), mask);
        w*=q;
    }
    return w;
}
qcm_de1d_layer qcm_de1d_local(uint4 words, uint4 prefix, uint4 r86, uint4 r87, uint4 r88, uint4 r93, float4 color, float4 normal, float4 tint_sample, float4 medium, float4 emission, float weight, float2 emission_scales) {
    // Exact own all7 domains: colour7, normal8, MFP_A14; original RGB16,
    // presence17/angular18/execution17 are clear, not preview-forced zeros.
    precise float s = (color.a*float(r86.x&255u)+float((r86.x>>8u)&255u))*asfloat(0x3b808080u);
    precise float3 tint = float3(qcm_de1d_byte(r88.x,0u), qcm_de1d_byte(r88.x,1u), qcm_de1d_byte(r88.x,2u));
    precise float3 rgb = (tint*tint)*color.rgb;
    precise float g = (normal.r*float(r86.y&255u)+float((r86.y>>8u)&255u))*asfloat(0x3b808080u);
    precise float strength = float((r86.y>>16u)&255u)*asfloat(0x3b808080u);
    precise float u = (0.5+(normal.g-0.5)*strength)*2.0-1.0;
    precise float v = (0.5+(normal.a-0.5)*strength)*2.0-1.0;
    precise float x = (u+v)*0.5;precise float y = (u-v)*0.5;
    precise float3 n = float3(x, y, 1.0-abs(x)-abs(y));
    precise float2 xy = n.xy*rsqrt(dot(n,n));
    precise float3 e = ((float3)(0.0));
    if (qcm_de1d_bit(words.x,9u)) {
        e=(emission.rgb*qcm_de1d_packed(r87.y))*emission_scales.x;
        if (!qcm_de1d_bit(words.x,20u)) {e*=emission_scales.y;}
    }
    precise float3 packed = qcm_de1d_packed(r87.z);
    precise float mfp_a = max(medium.a*packed.x,asfloat(0x3b808081u));
    precise float blue = select(qcm_de1d_bit(words.x,24u), 1.0, medium.b);
    precise float latent_b = 0.0;
    if (qcm_de1d_bit(words.x,15u)&&blue>0.0) {
        precise float2 slope_bias = float2(f16tof32((r87.w) & 65535u), f16tof32((r87.w) >> 16u));latent_b=blue*slope_bias.x+slope_bias.y;
    }
    precise float3 ready = ((float3)(0.0));
    if (qcm_de1d_bit(words.x,13u)) {
        precise float3 bytes = float3(qcm_de1d_byte(r87.x,0u), qcm_de1d_byte(r87.x,1u), qcm_de1d_byte(r87.x,2u));
        precise float3 original = (bytes*bytes)*tint_sample.rgb;
        precise float power = select(qcm_de1d_bit(prefix.y,22u), mfp_a, 1.0)*packed.y;
        ready=qcm_de1d_pow3(original,power);
    }
    precise float luminance = dot(rgb,float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
    precise float3 normalized = ((float3)(1.0));
    if (luminance>0.00000011899999918796311) {normalized=saturate((1.0/luminance)*rgb);}
    precise float3 authored = qcm_de1d_packed(r93.y);
    precise float3 latent_side = authored+(normalized-authored)*qcm_de1d_byte(r87.x,3u);
    return qcm_de1d_layer_make(rgb,s,g,xy,normal.b,e,ready,mfp_a,latent_b,weight,
        ((float3)(0.0)),latent_side,0.0,0.0,0.0,0.0,0.0,1.0,0.0,true);
}
qcm_de1d_layer qcm_de1d_blend(qcm_de1d_layer p, qcm_de1d_layer c, float w, uint4 words) {
    // Own later0f1045c0 aux0/mode0. Every RGB/S/G/XY/minB/E and MFP/tint/B
    // channel follows its original bit gate; base opacity remains physicalA.
    precise float wc = select(qcm_de1d_bit(words.x,7u), w, 0.0);
    precise float we = select(qcm_de1d_bit(words.x,9u), w, 0.0);
    precise float wn = select(qcm_de1d_bit(words.x,8u)&&qcm_de1d_bit(words.x,25u), w, 0.0);
    precise float wo = select(qcm_de1d_bit(words.x,8u)&&qcm_de1d_bit(words.x,26u), w, 0.0);
    precise float wg = select(qcm_de1d_bit(words.x,8u)&&qcm_de1d_bit(words.x,27u), w, 0.0);
    precise float wt = select(qcm_de1d_bit(words.x,13u), w, 0.0);
    precise float wa = select(qcm_de1d_bit(words.x,14u), w, 0.0);
    precise float wb = select(qcm_de1d_bit(words.x,15u), w, 0.0);
    precise float wm = select(qcm_de1d_bit(words.x,16u), w, 0.0);
    return qcm_de1d_layer_make(p.rgb+(c.rgb-p.rgb)*wc,p.s+(c.s-p.s)*wc,p.g+(c.g-p.g)*wg,
        p.xy+(c.xy-p.xy)*wn,p.min_b+(c.min_b-p.min_b)*wo,p.emission+(c.emission-p.emission)*we,
        p.tint+(c.tint-p.tint)*wt,p.mfp_a+(c.mfp_a-p.mfp_a)*wa,p.latent_b+(c.latent_b-p.latent_b)*wb,
        p.opacity,p.mfp_rgb+(c.mfp_rgb-p.mfp_rgb)*wm,p.latent_side,p.side_shape,p.side_amount,
        p.presence,p.angular,p.season_depth,p.season_fog_blend,p.weather_factor,p.valid&&c.valid);
}
qcm_de1d_layer qcm_de1d_post(Surface s, qcm_de1d_layer c, uint4 prefix, uint4 c21, uint4 c23, uint4 c36, uint4 c83, float season, uint instance_flags, float distance_scale, float season_base, float4 weather) {
    // Own570..601 C21 to C23 fade, not unconditional reference1.
    precise float4 source21 = asfloat(c21);precise float4 source23 = asfloat(c23);
    precise float3 view_vector = s.world_position-frame.camera_exposure.xyz;
    precise float3 view = normalize(view_vector);precise float3 geometric = normalize(s.world_normal);
    precise float cosine = dot(view,geometric);
    precise float angular = saturate((cosine*cosine)*source21.z+source21.w);
    precise float viewer_unit_squared = dot(engine_column4(frame.model, 0u).xyz,engine_column4(frame.model, 0u).xyz);
    precise float native_distance_squared = dot(view_vector,view_vector)/viewer_unit_squared;
    precise float distance = saturate((source21.x-distance_scale*native_distance_squared)*source21.y);
    precise float fade = distance*angular;
    precise float3 rgb = source23.rgb+(c.rgb-source23.rgb)*fade;
    precise float3 tint = ((float3)(source23.w))+(c.tint-((float3)(source23.w)))*fade;
    precise float opacity = source23.w+(c.opacity-source23.w)*fade;
    precise float depth = season_base;precise float fog_blend = 1.0;
    if ((prefix.y&6u)==6u) {
        precise float4 source36 = asfloat(c36);
        precise float chosen = select(source36.x>=0.0, source36.x, season_base);
        precise float coefficient = select((instance_flags&32u)!=0u, 0.0, 1.0);
        if (qcm_de1d_bit(prefix.z,28u)) {coefficient=select((instance_flags&64u)!=0u, 1.0, 0.0);}
        fog_blend=saturate(1.0-coefficient);
        // Own2923..2927 retains multiply, subtract, add, multiply, add order.
        precise float sampled = source36.y*season;precise float delta = sampled-season_base;precise float chosen_delta = delta+chosen;
        depth=coefficient*chosen_delta+season_base;
    }
    // Own8034..8076 C83 signed default path. Reference external carrier
    // weather.y replaces the uncaptured frame input; all local B/S survive.
    precise float4 source83 = asfloat(c83);uint selector = (prefix.w>>3u)&15u;
    precise float amount = source83.y;
    if (amount<0.0) {
        precise float first = source83.x;
        if (first<0.0) {first=select(selector==11u||selector<1u||selector>10u, 0.0, 1.0);}
        precise float selected = first*(1.0-weather.y)+weather.y;
        precise float q = saturate((c.s-0.10000000149011612)*10.0);
        precise float curve = (q*q)*(3.0-2.0*q);
        amount=saturate((0.6000000238418579-selected-(1.0-selected)*c.latent_b)*3.3333332538604736)*(1.0-curve);
    }
    // Original weather coverage multiplication8662..8665 with named0 volume.
    precise float latent_b = c.latent_b-weather.x*c.latent_b;
    precise float metal = saturate(c.s-0.10000000149011612)*1.1111111640930176;
    precise float3 diffuse = saturate(saturate(1.0-metal)*rgb);
    precise float3 mfp = c.mfp_rgb;
    if (qcm_de1d_bit(prefix.x,17u)) {
        precise float highest = max(diffuse.x,max(diffuse.y,diffuse.z));precise float reciprocal = 0.0;
        if (highest>0.0) {reciprocal=asfloat(2129859010-asint(highest));}
        mfp=(diffuse*mfp)*reciprocal;
    }
    return qcm_de1d_layer_make(rgb,c.s,c.g,c.xy,c.min_b,c.emission,tint,c.mfp_a,latent_b,opacity,
        mfp,c.latent_side,c.side_shape,c.side_amount,c.presence,c.angular,depth,fog_blend,amount,c.valid);
}
float3 qcm_de1d_world_normal(Surface s, qcm_de1d_layer c, uint4 prefix) {
    precise float z = 1.0-0.6000000238418579*dot(c.xy,c.xy);
    precise float length_factor = rsqrt(dot(c.xy,c.xy)+z*z);
    precise float normal_sign = select(s.front_facing, 1.0, -1.0);
    precise float tangent_sign = select(!s.front_facing&&qcm_de1d_bit(prefix.y,12u), -1.0, 1.0);
    return mat_apply_normal(s,float3(c.xy*tangent_sign, z*normal_sign)*length_factor,1.0);
}
float3 qcm_de1d_f0(qcm_de1d_layer c) {
    precise float metal = saturate(c.s-0.10000000149011612)*1.1111111640930176;
    return saturate(c.rgb*metal+((float3)(min(c.s,0.10000000149011612))));
}
float qcm_de1d_reference_energy(qcm_de1d_layer c, float no_v) {
    // Named AnalyticEnergyReference substitutes original native BRDF/LUT
    // outputs11337..11391; inputs keep actual F0, gloss and live latentB8505.
    // This explicit bounded leaf is not claimed as the native LUT formula.
    precise float3 f0 = qcm_de1d_f0(c);
    return saturate(1.0-max(f0.x,max(f0.y,f0.z))-c.latent_b*(1.0-saturate(c.g))*(1.0-no_v));
}
float3 qcm_de1d_angular_tint(qcm_de1d_layer c, float angular_cosine, uint4 prefix) {
    // Own env15704: saturated NoV; direct19447: absNoL; area21449: absNoL.
    // The caller supplies its own consumer angle, never a cached NoV tint.
    if (qcm_de1d_bit(prefix.y,22u)) {return qcm_de1d_pow3(c.tint,1.0/max(angular_cosine,0.0010000000474974513));}
    return c.tint;
}
float3 qcm_de1d_transmission(qcm_de1d_layer c, float3 tint, float energy) {
    // Own14005..14016, no borrowed scalar loss or roughness denominator.
    return ((float3)(1.0))+(tint*energy-((float3)(1.0)))*c.opacity;
}
SurfaceLitAttributes qcm_de1d_attributes(Surface s, qcm_de1d_layer c, uint4 prefix) {
    precise float3 n = qcm_de1d_world_normal(s,c,prefix);
    // Common direct_back is deliberately zero: this own private mapper
    // evaluates the actual set22 tint exponent separately for every light.
    // Six latentB remains in authored energy; seven MFP_A remains in tint.
    // Original side/16/17/18/presence zero gates remain exact.
    return SurfaceLitAttributes_make(c.rgb,c.s,c.g,n,true,c.min_b,c.emission,1.0,((float3)(0.0)),1.0,
        ((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),float4(c.mfp_rgb, 0.0),
        float4(qcm_de1d_f0(c), 1.0),SurfaceLitSide_make(c.latent_side,c.side_shape,c.side_amount,c.presence,c.angular,false));
}
float3 qcm_de1d_reference_light_back(Surface s, qcm_de1d_layer c, uint4 prefix) {
    // Frozen renderer make_lights2564..2588 supplies directional incoming
    // vectors and rectangle center/axes in the same viewer world as Surface.
    // RectangleCentroidReference is explicit finite integration, not native
    // area-light LTC/visibility or a substitute identity from another family.
    precise float3 n = normalize(qcm_de1d_world_normal(s,c,prefix));
    precise float no_v = saturate(dot(n,s.view_dir));
    precise float energy = qcm_de1d_reference_energy(c,no_v);
    precise float3 sum_back = ((float3)(0.0));
    for (uint i = 0u;i<frame.light_count.x;i+=1u) {
        LightGpu light = lights[i];precise float3 l = normalize(light.source.xyz);precise float attenuation = 1.0;
        if (light.source.w>0.5) {
            precise float3 delta = light.source.xyz-s.world_position;
            precise float distance_squared = max(dot(delta,delta),0.0001);
            l=delta*rsqrt(distance_squared);
            attenuation=max(length(cross(light.axis_u.xyz,light.axis_v.xyz)),0.0001)/distance_squared;
        }
        precise float cosine = dot(n,l);
        // Own %17016 and %18842 are each abs of this consumer's N.L.
        precise float3 tint = qcm_de1d_angular_tint(c,abs(cosine),prefix);
        precise float3 local_back = tint*energy;
        sum_back+=local_back*max(-cosine,0.0)*light.radiance.xyz*attenuation;
    }
    return sum_back;
}
bool qcm_de1d_carrier_finite(qcm_de1d_layer c) {
    return c.valid&&qcm_de1d_finite3(c.rgb)&&qcm_de1d_finite(c.s)&&qcm_de1d_finite(c.g)
        &&all(c.xy==c.xy)&&all(abs(c.xy)<=((float2)(3.402823466e+38)))
        &&qcm_de1d_finite(c.min_b)&&qcm_de1d_finite3(c.emission)&&qcm_de1d_finite3(c.tint)
        &&qcm_de1d_finite(c.mfp_a)&&qcm_de1d_finite(c.latent_b)&&qcm_de1d_finite(c.opacity)
        &&qcm_de1d_finite3(c.mfp_rgb)&&qcm_de1d_finite3(c.latent_side)
        &&qcm_de1d_finite(c.side_shape)&&qcm_de1d_finite(c.side_amount)&&qcm_de1d_finite(c.presence)
        &&qcm_de1d_finite(c.angular)&&qcm_de1d_finite(c.season_depth)&&qcm_de1d_finite(c.season_fog_blend)
        &&qcm_de1d_finite(c.weather_factor);
}
uint qcm_cod_5054_reference_texture_levels(Texture2D<float4> image) { uint w,h,levels; image.GetDimensions(0u,w,h,levels); return levels; }
// Complete value records and forward-used function declarations.
struct qcm_5054_extra {
    float3 ready;
    float3 mfp;
    float thickness;
    SurfaceLitSide side;
};
struct qcm_5054_source_record {
    qcm_map_layer local;
    float3 ready;
    float3 mfp;
    float thickness;
    SurfaceLitSide side;
    float base_weight;
};
struct qcm_5054_post { float3 ready;float3 mfp;};
struct qcm_5054_reference_record {
    SurfaceLitAttributes attributes;
    float base_weight;
    float3 ready;
    float3 mfp;
    uint4 prefix;
};
qcm_5054_extra qcm_5054_extra_make(float3 ready, float3 mfp, float thickness, SurfaceLitSide side);
qcm_5054_source_record qcm_5054_source_record_make(qcm_map_layer local, float3 ready, float3 mfp, float thickness, SurfaceLitSide side, float base_weight);
qcm_5054_post qcm_5054_post_make(float3 ready, float3 mfp);
float4 qcm_5054_reference_uv_transform(uint4 words);
float qcm_5054_reference_positive_pow(float x, float e);
float3 qcm_5054_reference_pow3(float3 x, float e);
qcm_5054_extra qcm_5054_reference_extra(qcm_map_layer local, uint4 words, uint4 r86, uint4 r87, uint4 r90, uint4 r93, float4 ready_sample, float4 packed, uint4 prefix);
qcm_5054_source_record qcm_5054_reference_extra_blend(qcm_5054_source_record previous, qcm_5054_extra current, uint4 words, float weight);
SurfaceLitAttributes qcm_5054_reference_attributes(Surface s, qcm_5054_source_record r, uint4 prefix);
qcm_5054_post qcm_5054_reference_post(qcm_5054_source_record r, float3 cd, uint4 prefix);
bool qcm_5054_reference_finite(float x);
bool qcm_5054_reference_finite3(float3 x);
qcm_5054_reference_record qcm_5054_reference_record_make(SurfaceLitAttributes attributes, float base_weight, float3 ready, float3 mfp, uint4 prefix);
float3 qcm_5054_reference_ready_angle(float3 t, float cosine, uint4 prefix);
float3 qcm_5054_reference_shade(Surface s, qcm_5054_reference_record source);
// Own PS5054 source-bound local/extra/post/reference equations. Namespace qcm_.
// requires: mat_core, qcm_map_layers
// All raw source/domain checks are private FF25; no byte interpretation here.
// This entry uses immutable numerical helpers, not another whole shader.

qcm_5054_extra qcm_5054_extra_make(float3 ready, float3 mfp, float thickness, SurfaceLitSide side) { qcm_5054_extra result_struct = {ready, mfp, thickness, side}; return result_struct; }

qcm_5054_source_record qcm_5054_source_record_make(qcm_map_layer local, float3 ready, float3 mfp, float thickness, SurfaceLitSide side, float base_weight) { qcm_5054_source_record result_struct = {local, ready, mfp, thickness, side, base_weight}; return result_struct; }

qcm_5054_post qcm_5054_post_make(float3 ready, float3 mfp) { qcm_5054_post result_struct = {ready, mfp}; return result_struct; }
float4 qcm_5054_reference_uv_transform(uint4 words) {
    return float4(float2(f16tof32(((words.z<<4u)&32752u) & 65535u), f16tof32(((words.z<<4u)&32752u) >> 16u)).x, float2(f16tof32(((words.z>>7u)&32752u) & 65535u), f16tof32(((words.z>>7u)&32752u) >> 16u)).x, float2(f16tof32((words.w) & 65535u), f16tof32((words.w) >> 16u)));
}
float qcm_5054_reference_positive_pow(float x, float e) {
    // Explicit finiteUNORM zero endpoint. Not native fastlog2(0) equality.
    if (x<=0.0) {return 0.0;}return max(exp2(log2(x)*e),0.0);
}
float3 qcm_5054_reference_pow3(float3 x, float e) {
    return float3(qcm_5054_reference_positive_pow(x.x,e), qcm_5054_reference_positive_pow(x.y,e), qcm_5054_reference_positive_pow(x.z,e));
}
qcm_5054_extra qcm_5054_reference_extra(qcm_map_layer local, uint4 words, uint4 r86, uint4 r87, uint4 r90, uint4 r93, float4 ready_sample, float4 packed, uint4 prefix) {
    uint flags = words.x;
    precise float3 mfp = ((float3)(0.0));
    precise float thickness = 0.003921568859368563;
    precise float3 side_rgb = ((float3)(0.0));
    precise float shape = 0.0;precise float amount = 0.0;precise float retro = 0.0;
    if ((flags&475136u)!=0u) {
        // Own1483..1500 packs MFP from realT78, independently of side17.
        if (qcm_map_layer_bit(flags,16u)) {
            precise float3 rgb = select(qcm_map_layer_bit(flags,24u), packed.rgb, ((float3)(packed.g)));
            mfp=rgb*(float((r86.z>>16u)&255u)*0.007843137718737125);
        }
        if (qcm_map_layer_bit(flags,14u)) {
            thickness=max(packed.a*float2(f16tof32(((r87.z<<4u)&32752u) & 65535u), f16tof32(((r87.z<<4u)&32752u) >> 16u)).x,0.003921568859368563);
        }
        precise float red = select(qcm_map_layer_bit(flags,24u), 1.0, packed.r);
        precise float blue = select(qcm_map_layer_bit(flags,24u), 1.0, packed.b);
        if (qcm_map_layer_bit(flags,17u)) {
            amount=red*qcm_map_layer_byte(r86.z,3u);
            // All exactsource execution21clear: own1512 choosesC90.w lowhalf.
            shape=float2(f16tof32((r90.w) & 65535u), f16tof32((r90.w) >> 16u)).x;
        }
        if (qcm_map_layer_bit(flags,18u)) {retro=blue*float2(f16tof32(((r86.w>>22u)<<5u) & 65535u), f16tof32(((r86.w>>22u)<<5u) >> 16u)).x;}
        // Own1515..1536 sideRGB exists for any packed branch, even when
        // material17clear makes final amount0. Do not confuse these fields.
        precise float luminance = dot(local.rgb,float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
        precise float3 normalized_rgb = ((float3)(1.0));
        if (luminance>0.00000011899999918796311) {normalized_rgb=saturate(local.rgb*(1.0/luminance));}
        precise float3 colour = qcm_map_layer_packed3(r93.y);
        side_rgb=(normalized_rgb-colour)*qcm_map_layer_byte(r87.x,3u)+colour;
    }
    precise float3 ready = ((float3)(0.0));
    if (qcm_map_layer_bit(flags,13u)) {
        precise float3 tint = float3(qcm_map_layer_byte(r87.x,0u), qcm_map_layer_byte(r87.x,1u), qcm_map_layer_byte(r87.x,2u));
        ready=(tint*tint)*ready_sample.rgb;
    }
    precise float effective_thickness = select(qcm_map_layer_bit(prefix.y,22u), thickness, 1.0);
    precise float exponent = float2(f16tof32(((r87.z>>7u)&32752u) & 65535u), f16tof32(((r87.z>>7u)&32752u) >> 16u)).x;
    ready=qcm_5054_reference_pow3(ready,effective_thickness*exponent);
    precise float presence = select(qcm_map_layer_bit(words.y,17u), 1.0, 0.0);
    return qcm_5054_extra_make(ready,mfp,thickness,SurfaceLitSide_make(side_rgb,shape,amount,presence,retro,true));
}
qcm_5054_source_record qcm_5054_reference_extra_blend(qcm_5054_source_record previous, qcm_5054_extra current, uint4 words, float weight) {
    // The exact two later classes are RGBmode3/auxmode1, but retain all raw
    // flags and true native extra phi behavior, including zero-weight ready.
    qcm_5054_source_record r = previous;
    precise float ready_w = select(qcm_map_layer_bit(words.x,13u), weight, 0.0);
    precise float thin_w = select(qcm_map_layer_bit(words.x,14u), weight, 0.0);
    precise float mfp_w = select(qcm_map_layer_bit(words.x,16u), weight, 0.0);
    uint aux = (words.x>>2u)&3u;
    if (aux==0u) {
        r.ready=(current.ready-r.ready)*ready_w+r.ready;
        r.mfp=(current.mfp-r.mfp)*mfp_w+r.mfp;
        r.thickness=(current.thickness-r.thickness)*thin_w+r.thickness;
    }else if (aux==1u||aux==2u) {
        r.ready=(current.ready*r.ready-r.ready)*ready_w+r.ready;
        r.mfp=current.mfp*mfp_w+r.mfp;
        r.thickness=current.thickness*thin_w+r.thickness;
    }
    SurfaceLitSide side = qcm_map_layer_side_blend(r.side,current.side,words,weight,0u);
    r.side=SurfaceLitSide_make(side.rgb,side.shape,side.amount,side.presence,side.retro_gain,true);
    // Native baseweight carrier1976 is intentionally untouched.
    return r;
}
SurfaceLitAttributes qcm_5054_reference_attributes(Surface s, qcm_5054_source_record r, uint4 prefix) {
    precise float z = sqrt(max(1.0-dot(r.local.xy,r.local.xy),0.0));
    precise float3 n = qcm_map_layer_world_normal(s,r.local.xy,z,1u,prefix);
    precise float metal = saturate(r.local.s-0.10000000149011612)*1.1111111640930176;
    precise float dielectric = min(r.local.s,0.10000000149011612);
    precise float3 f0 = saturate(metal*r.local.rgb+((float3)(dielectric)));
    // f0_override.w1 selects source multiplication for diffuseCd. No shared
    // thin/MFP/scene-composite path is activated; this entry owns them below.
    return SurfaceLitAttributes_make(r.local.rgb,r.local.s,r.local.g,n,true,r.local.o,r.local.e,1.0,
        ((float3)(0.0)),1.0,((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),
        ((float4)(0.0)),float4(f0, 1.0),r.side);
}
qcm_5054_post qcm_5054_reference_post(qcm_5054_source_record r, float3 cd, uint4 prefix) {
    precise float3 mfp = r.mfp;
    if (qcm_map_layer_bit(prefix.x,17u)) {
        precise float maximum = max(cd.x,max(cd.y,cd.z));
        precise float reciprocal = 0.0;
        if (maximum>0.0) {reciprocal=asfloat(2129859010-asint(maximum));}
        mfp=(cd*mfp)*reciprocal;
    }
    precise float3 ready = r.ready;
    if (!qcm_map_layer_bit(prefix.y,22u)) {
        // Own3144..3188 full post conversion; not basecount1 assumedcarry.
        precise float3 delta = cd-((float3)(0.33000001311302185));
        precise float3 square = delta*delta;
        precise float3 numerator = (square*square)*100.0+((float3)(3.5));
        precise float3 k = numerator/max(mfp,((float3)(0.00006103515625)));
        precise float e0 = r.thickness*(-1.4426950216293335);
        precise float e1 = r.thickness*(-0.48089835047721863);
        ready=exp2(k*e1)*0.75+exp2(k*e0)*0.25;
    }
    return qcm_5054_post_make(ready,mfp);
}
bool qcm_5054_reference_finite(float x) {return x==x&&abs(x)<=3.4028234663852886e38;}
bool qcm_5054_reference_finite3(float3 x) {return qcm_5054_reference_finite(x.x)&&qcm_5054_reference_finite(x.y)&&qcm_5054_reference_finite(x.z);}

// Research-only proposed own PS5054 lighting boundary. Not compiled/registered.
// Local/raw/Native inputs and the loop are independent source contracts.
// These functions depend on frozen80 numerical helpers and engine Surface.
// Actual global t31/S3 energy, filtered light planes, screen and fog are unknown.
// Directional/area attenuation and SH/probe below are authored preview inputs.


qcm_5054_reference_record qcm_5054_reference_record_make(SurfaceLitAttributes attributes, float base_weight, float3 ready, float3 mfp, uint4 prefix) { qcm_5054_reference_record result_struct = {attributes, base_weight, ready, mfp, prefix}; return result_struct; }

float3 qcm_5054_reference_ready_angle(float3 t, float cosine, uint4 prefix) {
    // Own 13865/13882, 17026/17043 and 18791/18808 all skip the power
    // for bit22-clear. The final local conversion is a separate earlier step.
    if ((prefix.y & 0x00400000u) == 0u) { return t; }
    // Positive source exponents/UNORM are a gate. Zero is an explicit finite
    // endpoint in the preview; native fast log2/exp2 execution is not asserted.
    return surface_lit_ready_backlight_pow(t, 1.0 / max(abs(cosine), 0.001));
}

float3 qcm_5054_reference_shade(Surface s, qcm_5054_reference_record source) {
    SurfaceLitAttributes a = source.attributes;
    precise float3 n = normalize(a.normal);
    precise float3 v = s.view_dir;
    precise float3 cd = surface_lit_diffuse(a);
    precise float3 f0 = surface_lit_f0(a);
    precise float roughness = surface_lit_roughness(a);
    precise float w = source.base_weight;
    precise float3 lit = ((float3)(0.0));
    for (uint i = 0u; i<frame.light_count.x; i+=1u) {
        LightGpu light = lights[i];
        precise float3 l = normalize(light.source.xyz);
        precise float attenuation = 1.0;
        if (light.source.w > 0.5) {
            precise float3 delta = light.source.xyz-s.world_position;
            precise float d2 = max(dot(delta,delta),0.0001);
            l=delta*rsqrt(d2);
            attenuation=max(length(cross(light.axis_u.xyz,light.axis_v.xyz)),0.0001)/d2;
        }
        precise float nl = dot(n,l);
        precise float3 angular_t = qcm_5054_reference_ready_angle(source.ready,nl,source.prefix);
        precise float back_response = max(-nl,0.0);
        if ((source.prefix.y & 0x00400000u) != 0u) {
            // Own 16935..16941 has the same explicitly named shape operands:
            // MFP luminance + roughness*(F0.G*4.7037506+0.427946). Native t31
            // and visibility use the same declared analytic reference policy
            // as this numerical helper, not a borrowed whole native entry.
            SurfaceLitAttributes response_a = a;
            response_a.mfp_back_lobe=float4(source.mfp, 1.0);
            back_response=surface_lit_mfp_back_response(response_a,n,v,l,roughness);
        }
        precise float3 front = surface_lit_side_brdf(a,n,v,l,cd,roughness,f0);
        precise float3 incoming = (front+angular_t*back_response)*light.radiance.xyz*attenuation;
        // Own17101/17107 and18888/18894 cap first, then multiply real basew.
        // The source two lighting lanes are represented by this single authored
        // incoming term; this is explicitly not the native full light split.
        lit+=min(incoming,((float3)(32255.0)))*w;
    }
    if (frame.environment.y > 0.0) {
        precise float3 reflection = reflect(-v,n);
        precise float levels = float(qcm_cod_5054_reference_texture_levels(environment_specular));
        precise float3 probe = environment_specular.SampleLevel(environment_sampler, latlong(reflection), roughness*max(levels-1.0,0.0)).rgb;
        precise float3 irradiance = sh_irradiance(n);
        precise float nv = max(dot(n,v),0.0);
        // Presence0 is still a real angular baseline. Own attributes.side
        // requires explicit angular_diffuse_enabled=true, never a sentinel.
        precise float retro = a.side.retro_gain*((0.8869420289993286*nv+0.03344950079917908)
            *nv+0.018632199615240097);
        precise float diffuse_response = surface_lit_side_diffuse_environment(nv,roughness,a.side.presence)+retro;
        precise float grazing = surface_lit_side_grazing(a.side,nv);
        precise float3 side_illumination = probe+(irradiance-probe)*a.side.shape;
        precise float3 ordinary = (irradiance*cd*a.occlusion*diffuse_response+probe*f0)*(1.0-grazing)
            +side_illumination*a.side.rgb*grazing;
        precise float3 angular_t = qcm_5054_reference_ready_angle(source.ready,nv,source.prefix);
        // Original13860 energy and13888..13896 factor remain independent.
        // Original t31 incoming energy is replaced by authored1-maxRGBF0.
        precise float energy = max(1.0-max(f0.r,max(f0.g,f0.b)),0.0)*(1.0-grazing);
        precise float3 ready_factor = ((float3)(1.0))+(angular_t*energy-((float3)(1.0)))*w;
        // NoScreen: authored reflected probe stands for behind-surface incoming
        // lighting. This does not sample/claim original screen/refract owners.
        lit+=(ordinary*w+probe*ready_factor)*frame.environment.y;
    }
    // Own11241..11243 emission receives baseweight. Three actual materialbit9
    // sources consume Native T73 plus real packed C87.y. Tintbit12 is clear.
    return min(lit+a.emissive*w,((float3)(32255.0)));
}
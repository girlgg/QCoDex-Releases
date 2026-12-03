uint qcm_cod_ab2f_reference_texture_levels(Texture2D<float4> image) { uint w,h,levels; image.GetDimensions(0u,w,h,levels); return levels; }
// Complete value records and forward-used function declarations.
struct qcm_ab2f_reference_input {
    [[vk::location(0)]] float3 position : TEXCOORD0;
    [[vk::location(3)]] float4 source_uv01 : TEXCOORD3;
    // Existing MapColorPolicy uploads [A,R,G,B], with its original prefix
    // override. .x/.y are physical A/R; this is deliberately NOT RGBA.
    [[vk::location(4)]] float4 source_argb : TEXCOORD4;
    [[vk::location(9)]] float4 instance0 : TEXCOORD9; [[vk::location(10)]] float4 instance1 : TEXCOORD10;
    [[vk::location(11)]] float4 instance2 : TEXCOORD11; [[vk::location(12)]] float4 instance3 : TEXCOORD12;
    // VS799 first multiple-secondary frame from +68, NOT global +64.
    [[vk::location(16)]] float4 first_multiple_frame : TEXCOORD16;
    [[vk::location(19)]] float4 original_q : TEXCOORD19;
};
struct qcm_ab2f_reference_varyings {
    float4 clip_position : SV_Position;
    [[vk::location(0)]] sample float4 raw_uv01 : TEXCOORD0;
    [[vk::location(1)]] sample float3 raw_n : TEXCOORD1;
    [[vk::location(2)]] sample float4 raw_t : TEXCOORD2;
    [[vk::location(3)]] sample float3 world_position : TEXCOORD3;
    [[vk::location(4)]] sample float4 argb : TEXCOORD4;
    [[vk::location(5)]] sample float4 first_frame : TEXCOORD5;
    [[vk::location(6)]] nointerpolation uint valid : TEXCOORD6;
};
struct qcm_ab2f_reference_qframe {float3 n;float4 t;};
struct qcm_ab2f_reference_local {
    float3 rgb;float s;float g;float2 xy;float ao;
    float3 ready;float thickness;
};
struct qcm_ab2f_reference_carrier {
    qcm_ab2f_reference_local local;float opacity;float3 normal;
    float3 diffuse;float3 f0;float roughness;bool valid;
};
struct qcm_ab2f_reference_ibl {
    float3 incoming_reflection;float3 incoming_diffuse;
    float3 incoming_back;float3 ready_view;float3 response;
    float coverage;float3 visibility;
};
struct qcm_ab2f_reference_light {float3 rgb;bool valid;};
qcm_ab2f_reference_varyings qcm_ab2f_reference_varyings_make(float4 clip_position, float4 raw_uv01, float3 raw_n, float4 raw_t, float3 world_position, float4 argb, float4 first_frame, uint valid);
qcm_ab2f_reference_qframe qcm_ab2f_reference_qframe_make(float3 n, float4 t);
qcm_ab2f_reference_local qcm_ab2f_reference_local_make(float3 rgb, float s, float g, float2 xy, float ao, float3 ready, float thickness);
qcm_ab2f_reference_carrier qcm_ab2f_reference_carrier_make(qcm_ab2f_reference_local local, float opacity, float3 normal, float3 diffuse, float3 f0, float roughness, bool valid);
qcm_ab2f_reference_ibl qcm_ab2f_reference_ibl_make(float3 incoming_reflection, float3 incoming_diffuse, float3 incoming_back, float3 ready_view, float3 response, float coverage, float3 visibility);
qcm_ab2f_reference_light qcm_ab2f_reference_light_make(float3 rgb, bool valid);
bool qcm_ab2f_reference_finite(float x);
bool qcm_ab2f_reference_finite3(float3 x);
bool qcm_ab2f_reference_finite4(float4 x);
bool qcm_ab2f_reference_uv_domain(float2 x);
bool qcm_ab2f_reference_unorm(float4 x);
float qcm_ab2f_reference_byte(uint word, uint byte);
float3 qcm_ab2f_reference_packed3(uint word);
float3 qcm_ab2f_reference_pow0(float3 value, float exponent);
qcm_ab2f_reference_qframe qcm_ab2f_reference_decode_q(float2 split);
qcm_ab2f_reference_varyings qcm_ab2f_reference_vertex(qcm_ab2f_reference_input input);
Surface qcm_ab2f_reference_surface(qcm_ab2f_reference_varyings input, bool front);
qcm_ab2f_reference_local qcm_ab2f_reference_local_make(uint4 words, uint4 r86, uint4 r87, uint4 r88, uint4 r89, float4 color, float4 normal, float4 tint_mask, float4 ready, float4 thickness_sample, float4 normal_frame);
qcm_ab2f_reference_local qcm_ab2f_reference_blend(qcm_ab2f_reference_local a, qcm_ab2f_reference_local b, uint4 words, float weight);
float3 qcm_ab2f_reference_normal(Surface s, float2 xy, uint4 prefix);
qcm_ab2f_reference_carrier qcm_ab2f_reference_carrier_make(Surface s, qcm_ab2f_reference_local l, float opacity, uint4 prefix);
SurfaceLitAttributes qcm_ab2f_reference_attributes(qcm_ab2f_reference_carrier c);
float qcm_ab2f_reference_bits_pow5(float x);
float qcm_ab2f_reference_angular_ibl(float nv, float r);
float qcm_ab2f_reference_angular_direct(float3 n, float3 v, float3 l, float r);
qcm_ab2f_reference_ibl qcm_ab2f_reference_ibl_make(Surface s, qcm_ab2f_reference_carrier c);
float3 qcm_ab2f_reference_ibl_rgb(Surface s, qcm_ab2f_reference_carrier c, qcm_ab2f_reference_ibl i);
qcm_ab2f_reference_light qcm_ab2f_reference_light_rgb(Surface s, qcm_ab2f_reference_carrier c, float3 direction, float3 radiance, float attenuation, bool area);
qcm_ab2f_reference_light qcm_ab2f_reference_shade(Surface s, qcm_ab2f_reference_carrier c, qcm_ab2f_reference_ibl i);
// Own PSab2f finite truecount2 reference. Library namespace qcm_.
// requires: qcm_map_layers
// Own original VS799/PSab2f + pre a5ba/7755. No donor whole entry or gate.
// Original main Additive, pre Opaque depth, both BackCull. The private entry
// composes one Opaque preview pass, alpha1 rather than original RT0 alpha0.
// Local ready/thickness/mode0, O and late HDR+visibility discard remain live.
// Runtime origin/pose rounding, scene writers, energy LUT, sampler9/11 and
// implicit LOD are not recovered: finite explicit reference policies below.



qcm_ab2f_reference_varyings qcm_ab2f_reference_varyings_make(float4 clip_position, float4 raw_uv01, float3 raw_n, float4 raw_t, float3 world_position, float4 argb, float4 first_frame, uint valid) { qcm_ab2f_reference_varyings result_struct = {clip_position, raw_uv01, raw_n, raw_t, world_position, argb, first_frame, valid}; return result_struct; }

qcm_ab2f_reference_qframe qcm_ab2f_reference_qframe_make(float3 n, float4 t) { qcm_ab2f_reference_qframe result_struct = {n, t}; return result_struct; }

qcm_ab2f_reference_local qcm_ab2f_reference_local_make(float3 rgb, float s, float g, float2 xy, float ao, float3 ready, float thickness) { qcm_ab2f_reference_local result_struct = {rgb, s, g, xy, ao, ready, thickness}; return result_struct; }

qcm_ab2f_reference_carrier qcm_ab2f_reference_carrier_make(qcm_ab2f_reference_local local, float opacity, float3 normal, float3 diffuse, float3 f0, float roughness, bool valid) { qcm_ab2f_reference_carrier result_struct = {local, opacity, normal, diffuse, f0, roughness, valid}; return result_struct; }

qcm_ab2f_reference_ibl qcm_ab2f_reference_ibl_make(float3 incoming_reflection, float3 incoming_diffuse, float3 incoming_back, float3 ready_view, float3 response, float coverage, float3 visibility) { qcm_ab2f_reference_ibl result_struct = {incoming_reflection, incoming_diffuse, incoming_back, ready_view, response, coverage, visibility}; return result_struct; }

qcm_ab2f_reference_light qcm_ab2f_reference_light_make(float3 rgb, bool valid) { qcm_ab2f_reference_light result_struct = {rgb, valid}; return result_struct; }
bool qcm_ab2f_reference_finite(float x) {return (asuint(x)&0x7f800000u)!=0x7f800000u;}
bool qcm_ab2f_reference_finite3(float3 x) {return all((asuint(x)&((uint3)(0x7f800000u)))!=((uint3)(0x7f800000u)));}
bool qcm_ab2f_reference_finite4(float4 x) {return all((asuint(x)&((uint4)(0x7f800000u)))!=((uint4)(0x7f800000u)));}
bool qcm_ab2f_reference_uv_domain(float2 x) {
    return all((asuint(x)&((uint2)(0x7f800000u)))!=((uint2)(0x7f800000u)))
        &&all(x>=((float2)(-2147483648.0)))&&all(x<=((float2)(2147483520.0)));
}
bool qcm_ab2f_reference_unorm(float4 x) {
    return qcm_ab2f_reference_finite4(x)&&all(x>=((float4)(0)))&&all(x<=((float4)(1)));
}
float qcm_ab2f_reference_byte(uint word, uint byte) {return float((word>>(8u*byte))&255u)*0.003921568859368563;}
float3 qcm_ab2f_reference_packed3(uint word) {return float3(qcm_ab2f_reference_byte(word,0u), qcm_ab2f_reference_byte(word,1u), qcm_ab2f_reference_byte(word,2u));}
float3 qcm_ab2f_reference_pow0(float3 value, float exponent) {
    // Explicit finite zero limit for positive exponent. Positive lanes retain
    // original log2->multiply->exp2 order, without an arbitrary epsilon floor.
    // Native fast log(0)/NaN contraction is not claimed to equal this policy.
    bool3 zero = value<=((float3)(0));
    precise float3 safe = select(zero, ((float3)(1)), value);
    return select(zero, ((float3)(0)), max(exp2(log2(safe)*exponent),((float3)(0))));
}
qcm_ab2f_reference_qframe qcm_ab2f_reference_decode_q(float2 split) {
    // Own VS799 %247..301 packed-Q producer polynomial, independently source-mapped.
    // The identical fd35 pure cut is a serialization aid, never a whole-stage alias.
    uint word = uint(split.x)|(uint(split.y)<<16u);
    precise float a = float(word&1023u)*asfloat(0x3ab53240u)+asfloat(0xbf3504f3u);
    precise float b = float((word>>10u)&1023u)*asfloat(0x3ab53240u)+asfloat(0xbf3504f3u);
    precise float c = float((word>>20u)&511u)*asfloat(0x3b355fa3u)+asfloat(0xbf3504f3u);
    precise float d = sqrt(1.0-saturate(dot(float3(a, b, c),float3(a, b, c))));
    precise float4 q = float4(a, b, c, d);
    switch (word>>30u) {
        case 0u:{q=float4(d, a, b, c); break; }
        case 1u:{q=float4(a, d, b, c); break; }
        case 2u:{q=float4(a, b, d, c); break; }
        default:{ break; }
    }
    precise float yy = (q.y*2.0)*q.y;
    precise float tx = (1.0-yy)-(q.z*q.z)*2.0;
    precise float nx = (q.w*q.y+q.z*q.x)*2.0;
    precise float ty = (q.w*q.z+q.y*q.x)*2.0;
    precise float ny = (q.y*2.0)*q.z-q.w*(q.x*2.0);
    precise float tz = q.z*(q.x*2.0)-q.w*(q.y*2.0);
    precise float nz = (1.0-(q.x*2.0)*q.x)-yy;
    return qcm_ab2f_reference_qframe_make(float3(nx, ny, nz),
        float4(tx, ty, tz, select((word&0x20000000u)!=0u, -1.0, 1.0)));
}

qcm_ab2f_reference_varyings qcm_ab2f_reference_vertex(qcm_ab2f_reference_input input) {
    float4x4 affine = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    float3x3 pose = engine_columns3(input.instance0.xyz, input.instance1.xyz, input.instance2.xyz);
    float3x3 scene = engine_columns3(engine_column4(frame.model, 0u).xyz, engine_column4(frame.model, 1u).xyz, engine_column4(frame.model, 2u).xyz);
    precise float ps = length(engine_column3(pose, 2u));precise float ss = length(engine_column3(scene, 2u));precise float2 split = input.original_q.xy;
    bool valid = qcm_ab2f_reference_finite4(input.original_q)
        &&all(split==floor(split))&&all(split>=((float2)(0)))&&all(split<=((float2)(65535)))
        &&input.original_q.z==0.0&&input.original_q.w==0.0
        &&qcm_ab2f_reference_finite3(input.position)
        &&qcm_ab2f_reference_uv_domain(input.source_uv01.xy)&&qcm_ab2f_reference_uv_domain(input.source_uv01.zw)
        &&qcm_ab2f_reference_unorm(input.source_argb)
        &&qcm_ab2f_reference_finite4(input.first_multiple_frame)
        &&all(abs(input.first_multiple_frame)<=((float4)(1)))
        &&qcm_ab2f_reference_finite4(input.instance0)&&qcm_ab2f_reference_finite4(input.instance1)
        &&qcm_ab2f_reference_finite4(input.instance2)&&qcm_ab2f_reference_finite4(input.instance3)
        &&qcm_ab2f_reference_finite(ps)&&ps>0.0&&qcm_ab2f_reference_finite(ss)&&ss>0.0;
    // Root provider separately rejects nonfinite/negative/nonorthogonal or
    // unequal-scale poses for ALL direct and model placements. Original Q
    // columns are never individually normalized or replaced with CPU cross.
    // Uniform SceneAffine rotation is a named reference pose, not recovered
    // native instance quaternion or original camera-relative rounding.
    precise float pden = select(valid, ps, 1.0);precise float sden = select(valid, ss, 1.0);
    float3x3 sr = engine_columns3(engine_column3(scene, 0u)/sden, engine_column3(scene, 1u)/sden, engine_column3(scene, 2u)/sden);
    float3x3 pr = engine_columns3(engine_column3(pose, 0u)/pden, engine_column3(pose, 1u)/pden, engine_column3(pose, 2u)/pden);
    float3x3 rotation = mul(sr, pr);
    qcm_ab2f_reference_qframe raw = qcm_ab2f_reference_decode_q(select(valid, split, ((float2)(0))));
    precise float4 world = mul(frame.model, (mul(affine, float4(input.position, 1))));
    return qcm_ab2f_reference_varyings_make(mul(frame.view_projection, world),input.source_uv01,
        mul(rotation, raw.n),float4(mul(rotation, raw.t.xyz), raw.t.w),world.xyz,
        input.source_argb,input.first_multiple_frame,select(valid, 1u, 0u));
}
Surface qcm_ab2f_reference_surface(qcm_ab2f_reference_varyings input, bool front) {
    precise float3 delta = frame.camera_exposure.xyz-input.world_position;
    bool good = input.valid==1u&&qcm_ab2f_reference_finite3(delta)&&dot(delta,delta)>0.0
        &&qcm_ab2f_reference_finite3(input.raw_n)&&dot(input.raw_n,input.raw_n)>0.0
        &&qcm_ab2f_reference_finite4(input.raw_t)&&dot(input.raw_t.xyz,input.raw_t.xyz)>0.0
        &&qcm_ab2f_reference_uv_domain(input.raw_uv01.xy)&&qcm_ab2f_reference_uv_domain(input.raw_uv01.zw)
        &&qcm_ab2f_reference_unorm(input.argb)&&qcm_ab2f_reference_finite4(input.first_frame);
    precise float3 n = select(good, input.raw_n, float3(0, 0, 1));
    precise float3 v = select(good, delta, float3(0, 0, 1));
    float2 source_uv_layers[4] = {input.raw_uv01.xy, input.raw_uv01.zw, input.raw_uv01.xy, input.raw_uv01.xy};
    float4 source_normal_transforms[3] = {input.first_frame, ((float4)(0)), ((float4)(0))};
    float4 source_material_values[8] = {float4(input.raw_n, 0), input.raw_t, float4(0, 0, 0, select(good, 1.0, 0.0)), ((float4)(0)), ((float4)(0)), ((float4)(0)), ((float4)(0)), ((float4)(0))};
    return engine_stage_surface(input.world_position, normalize(n), input.raw_t, input.raw_uv01.xy, source_uv_layers, source_normal_transforms, source_material_values, input.argb, normalize(v), front, engine_columns3(float3(1, 0, 0), float3(0, 1, 0), float3(0, 0, 1)), 1.0);
}
// Original local C/N/tint operations share the native layer arithmetic.
// Colour alpha is S; normal R is G. The previous local helper swapped them
// and used linear tint. Native SSA1359/1446 and tint branches establish this.
qcm_ab2f_reference_local qcm_ab2f_reference_local_make(uint4 words, uint4 r86, uint4 r87, uint4 r88, uint4 r89, float4 color, float4 normal, float4 tint_mask, float4 ready, float4 thickness_sample, float4 normal_frame) {
    qcm_map_layer surface = qcm_map_layer_local(words,r86,r87,r88,r89,color,normal,tint_mask,((float4)(0)));
    precise float2 xy = float2(dot(surface.xy,normal_frame.xy), dot(surface.xy,normal_frame.zw));
    precise float thickness = 0.003921568859368563;
    if (qcm_map_layer_bit(words.x,14u)) {
        precise float scale = float2(f16tof32(((r87.z<<4u)&32752u) & 65535u), f16tof32(((r87.z<<4u)&32752u) >> 16u)).x;
        thickness=max(thickness_sample.a*scale,0.003921568859368563);
    }
    precise float3 ready_raw = ((float3)(0));
    if (qcm_map_layer_bit(words.x,13u)) {
        precise float3 tint = qcm_ab2f_reference_packed3(r87.x);
        ready_raw=(tint*tint)*ready.rgb;
    }
    precise float exponent = float2(f16tof32(((r87.z>>7u)&32752u) & 65535u), f16tof32(((r87.z>>7u)&32752u) >> 16u)).x;
    precise float3 ready_rgb = qcm_ab2f_reference_pow0(ready_raw,thickness*exponent);
    // Native numeric MFP, latent scatter colour and colour-edge carriers have
    // no consumer in this existing NoScreen/NoOverlay visibility projection.
    return qcm_ab2f_reference_local_make(surface.rgb,surface.s,surface.g,xy,surface.o,ready_rgb,thickness);
}
qcm_ab2f_reference_local qcm_ab2f_reference_blend(qcm_ab2f_reference_local a, qcm_ab2f_reference_local b, uint4 words, float weight) {
    uint flags = words.x;
    qcm_map_layer previous = qcm_map_layer_make(a.rgb,a.s,a.g,a.xy,a.ao,((float3)(0)));
    qcm_map_layer current = qcm_map_layer_make(b.rgb,b.s,b.g,b.xy,b.ao,((float3)(0)));
    qcm_map_layer surface = qcm_map_layer_blend(previous,current,flags,weight);
    precise float ready_weight = select(qcm_map_layer_bit(flags,13u), weight, 0.0);
    precise float thickness_weight = select(qcm_map_layer_bit(flags,14u), weight, 0.0);
    precise float3 ready = a.ready;
    precise float thickness = a.thickness;
    uint aux = (flags>>2u)&3u;
    if (aux==0u) {
        ready=(b.ready-a.ready)*ready_weight+a.ready;
        thickness=(b.thickness-a.thickness)*thickness_weight+a.thickness;
    } else if (aux==1u||aux==2u) {
        ready=(b.ready*a.ready-a.ready)*ready_weight+a.ready;
        thickness=b.thickness*thickness_weight+a.thickness;
    }
    return qcm_ab2f_reference_local_make(surface.rgb,surface.s,surface.g,surface.xy,surface.o,ready,thickness);
}
float3 qcm_ab2f_reference_normal(Surface s, float2 xy, uint4 prefix) {
    // Own2175..2214 and own post normal frame. N faced, original T/B
    // unchanged until back&&prefix12 flip. B=cross(rawN,rawT)*Tw, never CPU.
    precise float3 raw_n = s.material_values[0].xyz;precise float4 raw_t = s.material_values[1];
    precise float sign = select(s.front_facing, 1.0, -1.0);
    precise float flip = select(!s.front_facing&&(prefix.y&4096u)!=0u, -1.0, 1.0);
    precise float3 t = raw_t.xyz*flip;precise float3 b = cross(raw_n,raw_t.xyz)*raw_t.w*flip;
    precise float z = 1.0-dot(xy,xy)*0.6000000238418579;
    precise float reciprocal = rsqrt(dot(float3(xy, z),float3(xy, z)));
    precise float x = reciprocal*xy.x;precise float y = reciprocal*xy.y;precise float nz = z*reciprocal;
    precise float3 first = nz*(raw_n*sign);precise float3 second = x*t+first;
    return second+y*b;
}
qcm_ab2f_reference_carrier qcm_ab2f_reference_carrier_make(Surface s, qcm_ab2f_reference_local l, float opacity, uint4 prefix) {
    precise float3 n = qcm_ab2f_reference_normal(s,l.xy,prefix);
    bool good = s.material_values[2].w==1.0&&qcm_ab2f_reference_finite3(n)&&dot(n,n)>0.0
        &&qcm_ab2f_reference_finite3(l.rgb)&&qcm_ab2f_reference_finite3(l.ready)
        &&qcm_ab2f_reference_finite(l.s)&&qcm_ab2f_reference_finite(l.g)
        &&qcm_ab2f_reference_finite(l.ao)&&qcm_ab2f_reference_finite(l.thickness)
        &&qcm_ab2f_reference_finite(opacity)
        &&opacity>=0.0&&opacity<=1.0;
    precise float metal = saturate(l.s-0.10000000149011612)*1.1111111640930176;
    precise float3 cd = saturate((1.0-metal)*l.rgb);
    precise float3 f0 = saturate(metal*l.rgb+((float3)(min(l.s,0.10000000149011612))));
    // Native filtered roughness's screen derivatives/writer not reproduced.
    // Explicit finite ordinary reference uses own local G->roughness.
    precise float roughness = max(1.0-saturate(l.g),0.029999999329447746);
    precise float3 safe = select(good, n, float3(0, 0, 1));
    return qcm_ab2f_reference_carrier_make(l,opacity,normalize(safe),cd,f0,roughness,good);
}
SurfaceLitAttributes qcm_ab2f_reference_attributes(qcm_ab2f_reference_carrier c) {
    // Custom private shade below owns all three live ready consumers. These
    // attributes are debug data, never generic direct_back-only substitution.
    return SurfaceLitAttributes_make(c.local.rgb,c.local.s,c.local.g,c.normal,true,c.local.ao,((float3)(0)),1.0,
        ((float3)(0)),1.0,((float3)(0)),((float3)(0)),((float3)(0)),((float4)(0)),
        float4(c.f0, 1),SurfaceLitSide_make(((float3)(0)),0,0,0,0,true));
}
float qcm_ab2f_reference_bits_pow5(float x) {
    // Own angular graph bitfit. Finite reference zero endpoint rather than
    // undefined signed fptosi; no claim of native fastFP driver equivalence.
    if (x<=0.0) {return 0.0;}
    precise float fit = float(asint(x))*5.0-4261169664.0;
    if (!qcm_ab2f_reference_finite(fit)||fit< -2147483648.0||fit>2147483520.0) {return 0.0;}
    return saturate(asfloat(int(fit)));
}
float qcm_ab2f_reference_angular_ibl(float nv, float r) {
    // Own14403..14439 baseline; own presence0 does NOT disable it.
    precise float a = 0.5*nv+0.5;precise float root = asfloat((asint(a)>>1u)+532487669);
    precise float r2 = r*r;precise float fit = max(1.25-1.600000023841858*r,0.550000011920929-0.20000000298023224*r);
    precise float first = (min(4.0*r2,1.0)+root)*fit/(root+0.02500000037252903)*a;
    precise float second = (1.0-qcm_ab2f_reference_bits_pow5(1.0-nv))*1.0499999523162842;
    return second+(first-second)*r+0.3799999952316284*r2;
}
float qcm_ab2f_reference_angular_direct(float3 n, float3 v, float3 l, float r) {
    precise float3 direction = v+l;precise float d2 = dot(direction,direction);
    if (d2<=0.0||!qcm_ab2f_reference_finite(d2)) {return 0.0;}
    precise float3 h = direction*rsqrt(d2);precise float nh = abs(dot(n,h));precise float vh = dot(v,h);precise float r2 = r*r;
    precise float fit = max(1.25-1.600000023841858*r,0.550000011920929-0.20000000298023224*r);
    precise float first = vh*vh*(min(4.0*r2,1.0)+nh)*fit/(nh+0.02500000037252903);
    precise float second = (1.0-qcm_ab2f_reference_bits_pow5(1.0-saturate(dot(n,l))))*1.0499999523162842
        *(1.0-qcm_ab2f_reference_bits_pow5(0.9999899864196777-abs(dot(n,v))));
    return second+(first-second)*r+0.3799999952316284*r2;
}
qcm_ab2f_reference_ibl qcm_ab2f_reference_ibl_make(Surface s, qcm_ab2f_reference_carrier c) {
    precise float nv = saturate(dot(c.normal,s.view_dir));
    precise float3 ready_view = qcm_ab2f_reference_pow0(c.local.ready,1.0/max(nv,0.0010000000474974513));
    // Explicit preview LUT sample=(1,0): F0 coefficient remains actual RGB,
    // energy=1-max(F0), original reciprocal correction11883 becomes0. This
    // authored analytic energy is not actual t68/t69 scene LUT data.
    precise float energy = 1.0-max(c.f0.r,max(c.f0.g,c.f0.b));
    precise float3 response = ((float3)(1))+(ready_view*energy-((float3)(1)))*c.opacity;
    // Own14542 consumes FILTERED ROUGHNESS*O, not local Cd-derived coverage.
    // Reference r replaces only that unresolved screen filter. Keep each op.
    precise float rough_opacity = c.roughness*c.opacity;
    precise float remaining = 1.0-rough_opacity;precise float inverse = saturate(remaining);
    precise float restored = 1.0-inverse;
    precise float f0_factor = c.f0.g*4.7037506103515625+0.427946001291275;
    precise float shape = max(saturate(restored*f0_factor),0.029999999329447746);
    precise float square = shape*shape;precise float fourth = square*square;
    precise float coverage = 1.0-exp2(fourth*asfloat(0xc0549a80u));
    precise float variance = 1.0-coverage;
    // Own20088..20102: second O is deliberate. Do not alpha-cutoff it.
    precise float3 visibility = ((float3)(1))+variance*(((float3)(-1))-(response-((float3)(1)))*c.opacity);
    precise float3 reflection = ((float3)(0));precise float3 diffuse = ((float3)(0));precise float3 back = ((float3)(0));
    if (frame.environment.y>0.0) {
        precise float3 reflected = reflect(-s.view_dir,c.normal);
        precise float levels = float(qcm_cod_ab2f_reference_texture_levels(environment_specular));
        reflection=environment_specular.SampleLevel(environment_sampler, latlong(reflected), c.roughness*max(levels-1.0,0.0)).rgb*frame.environment.y;
        diffuse=sh_irradiance(c.normal)*frame.environment.y;
        back=sh_irradiance(-c.normal)*frame.environment.y;
    }
    // SH normal/back and preview specular replace original distinct runtime
    // 11849,11853 and14397 illumination leaves. No invented native writer.
    return qcm_ab2f_reference_ibl_make(reflection,diffuse,back,ready_view,response,coverage,visibility);
}
float3 qcm_ab2f_reference_ibl_rgb(Surface s, qcm_ab2f_reference_carrier c, qcm_ab2f_reference_ibl i) {
    precise float response = qcm_ab2f_reference_angular_ibl(saturate(dot(c.normal,s.view_dir)),c.roughness);
    precise float energy = 1.0-max(c.f0.r,max(c.f0.g,c.f0.b));
    // Own14512..40 reflection + diffuse energy, all multiplied O. Shape,
    // amount, retro and E are actual source-coupled zero final carriers.
    precise float3 reflection = i.incoming_reflection*c.f0;
    // The declared preview incoming diffuse leaf is SH*NativeCd*AO. This
    // is an authored replacement of runtime11849, not a claim that this
    // multiplication recovers that buffer writer. The downstream native
    //14530..34 energy*O*response order is retained without an extra back Cd.
    precise float3 incoming_diffuse = i.incoming_diffuse*c.diffuse*c.local.ao;
    precise float3 diffuse = ((energy*c.opacity)*response)*incoming_diffuse;
    precise float3 local = reflection*c.opacity+diffuse;
    // Own14561..66 uses R, not just Pview*E. Coverage then opacity multiply
    // retains this live environment path; no extra Cd/F0/AO on back leaf.
    precise float coverage_opacity = i.coverage*c.opacity;
    precise float3 transmitted = (i.response*i.incoming_back)*coverage_opacity;
    return local+transmitted;
}
qcm_ab2f_reference_light qcm_ab2f_reference_light_rgb(Surface s, qcm_ab2f_reference_carrier c, float3 direction, float3 radiance, float attenuation, bool area) {
    precise float cosine = dot(c.normal,direction);precise float denominator = max(abs(cosine),0.0010000000474974513);
    precise float3 angular_ready = qcm_ab2f_reference_pow0(c.local.ready,1.0/denominator);
    precise float back_cosine = saturate(-cosine);
    // Explicit analytic preview energy/visibility/area correction. These
    // replace17392/19157/18853, not their live material RGB/angle inputs.
    precise float energy = 1.0-max(c.f0.r,max(c.f0.g,c.f0.b));
    precise float3 back = angular_ready*(energy*back_cosine);
    if (area) {
        // Own19182=(18853*18833)*19157, where the two incoming runtime
        // geometry/energy leaves are explicitly reference areaCorrection1
        // and analytic energy. Keep this branch and multiplication order
        // separate from the own direct17392*17139 consumer.
        precise float area_shape_back = 1.0*back_cosine;
        precise float area_energy = area_shape_back*energy;
        back=angular_ready*area_energy;
    }
    precise float3 base = surface_lit_brdf(c.normal,s.view_dir,direction,c.diffuse,c.roughness,c.f0);
    precise float dl = max(cosine,0.0);precise float3 axis = s.view_dir+direction;precise float axis2 = dot(axis,axis);
    precise float3 correction = ((float3)(0));
    if (axis2>0.0&&qcm_ab2f_reference_finite(axis2)) {
        precise float3 h = axis*rsqrt(axis2);precise float vh = saturate(dot(s.view_dir,h));
        precise float3 fresnel = c.f0+(((float3)(1))-c.f0)*pow(1.0-vh,5.0);
        precise float response = qcm_ab2f_reference_angular_direct(c.normal,s.view_dir,direction,c.roughness);
        correction=(((float3)(1))-fresnel)*c.diffuse*((response-1.0)*dl/PI);
    }
    // Both real ready consumers execute: directional/point denominator is
    // absNoL; area uses its explicit reference axis dot with distinct area
    // attenuation from the caller. Native area shape/LUT is not recovered.
    // Own17140..47 takes original approximate reciprocal of 1-shape.
    // Actual shape0 is preserved; this is independent of the preview GGX
    // energy/visibility approximation. Native forward factor is NOT simply
    // NoL. Convert the preview BRDF's one NoL to this own cubic factor.
    precise float reciprocal = asfloat(2129859010-asint(1.0));
    precise float front_square = dl*dl;
    precise float front_factor = saturate(front_square*reciprocal)*dl;
    precise float front_ratio = 0.0;
    if (dl>0.0) {front_ratio=front_factor/dl;}
    precise float3 local = ((base+correction)*front_ratio)*c.opacity;
    precise float3 rgb = (local+back*c.opacity)*(radiance*attenuation);
    return qcm_ab2f_reference_light_make(rgb,qcm_ab2f_reference_finite3(rgb));
}
qcm_ab2f_reference_light qcm_ab2f_reference_shade(Surface s, qcm_ab2f_reference_carrier c, qcm_ab2f_reference_ibl i) {
    precise float3 sum = qcm_ab2f_reference_ibl_rgb(s,c,i);bool good = c.valid;
    for(uint k = 0u;k<frame.light_count.x;k+=1u) {
        LightGpu light = lights[k];precise float3 raw = light.source.xyz;precise float attenuation = 1.0;
        if (light.source.w>0.5) {
            raw=light.source.xyz-s.world_position;precise float d2 = dot(raw,raw);
            attenuation=max(length(cross(light.axis_u.xyz,light.axis_v.xyz)),0.0001)/max(d2,0.0001);
        }
        precise float d2 = dot(raw,raw);
        if (d2<=0.0||!qcm_ab2f_reference_finite(d2)||!qcm_ab2f_reference_finite3(light.radiance.xyz)
            ||!qcm_ab2f_reference_finite(attenuation)) {good=false;continue;}
        precise float3 direction = raw*rsqrt(d2);
        qcm_ab2f_reference_light projected = qcm_ab2f_reference_light_rgb(s,c,direction,light.radiance.xyz,attenuation,light.source.w>0.5);
        sum=sum+projected.rgb;good=good&&projected.valid;
    }
    return qcm_ab2f_reference_light_make(sum,good&&qcm_ab2f_reference_finite3(sum));
}
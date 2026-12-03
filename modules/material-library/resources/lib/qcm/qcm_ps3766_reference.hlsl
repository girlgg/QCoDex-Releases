uint qcm_ps3766_reference_texture_levels(Texture2D<float4> image) { uint w,h,levels; image.GetDimensions(0u,w,h,levels); return levels; }
// Complete value records and forward-used function declarations.
struct qcm_ps3766_reference_input {
    [[vk::location(0)]] float3 position : TEXCOORD0;
    [[vk::location(3)]] float4 source_uv01 : TEXCOORD3;
    [[vk::location(9)]] float4 instance0 : TEXCOORD9;
    [[vk::location(10)]] float4 instance1 : TEXCOORD10;
    [[vk::location(11)]] float4 instance2 : TEXCOORD11;
    [[vk::location(12)]] float4 instance3 : TEXCOORD12;
    [[vk::location(19)]] float4 original_q : TEXCOORD19;
};
struct qcm_ps3766_reference_varyings {
    float4 clip_position : SV_Position;
    [[vk::location(0)]] sample float2 raw_uv : TEXCOORD0;
    [[vk::location(1)]] sample float3 raw_n : TEXCOORD1;
    [[vk::location(2)]] sample float4 raw_t : TEXCOORD2;
    [[vk::location(3)]] sample float3 world_position : TEXCOORD3;
    [[vk::location(4)]] float2 pre_uv : TEXCOORD4;
    [[vk::location(5)]] nointerpolation uint valid : TEXCOORD5;
};
struct qcm_ps3766_reference_qframe { float3 n; float4 t;};
struct qcm_ps3766_reference_carrier {
    qcm_map_layer local;
    float3 native_cd; float3 native_f0;
    float3 mfp; float thickness; float3 burley;
    SurfaceLitSide side; float3 normal; bool valid;
};
struct qcm_ps3766_reference_buckets { float3 diffuse; float3 specular;};
qcm_ps3766_reference_varyings qcm_ps3766_reference_varyings_make(float4 clip_position, float2 raw_uv, float3 raw_n, float4 raw_t, float3 world_position, float2 pre_uv, uint valid);
qcm_ps3766_reference_qframe qcm_ps3766_reference_qframe_make(float3 n, float4 t);
qcm_ps3766_reference_carrier qcm_ps3766_reference_carrier_make(qcm_map_layer local, float3 native_cd, float3 native_f0, float3 mfp, float thickness, float3 burley, SurfaceLitSide side, float3 normal, bool valid);
qcm_ps3766_reference_buckets qcm_ps3766_reference_buckets_make(float3 diffuse, float3 specular);
bool qcm_ps3766_reference_finite(float x);
bool qcm_ps3766_reference_finite3(float3 x);
bool qcm_ps3766_reference_finite4(float4 x);
bool qcm_ps3766_reference_uv_domain(float2 x);
qcm_ps3766_reference_qframe qcm_ps3766_reference_decode_q(float2 split);
qcm_ps3766_reference_varyings qcm_ps3766_reference_vertex(qcm_ps3766_reference_input input, uint4 words, float4 uv);
Surface qcm_ps3766_reference_surface(qcm_ps3766_reference_varyings input, bool front);
float3 qcm_ps3766_reference_normal(Surface s, float2 xy, uint4 prefix);
SurfaceLitSide qcm_ps3766_reference_latent(float3 rgb, uint4 r87, uint4 r93);
float3 qcm_ps3766_reference_burley(float3 cd, float3 mfp, float thickness, uint4 prefix);
qcm_ps3766_reference_carrier qcm_ps3766_reference_carrier_make(Surface s, qcm_map_layer local, uint4 words, float4 sample_value, uint4 r86, uint4 r87, uint4 r93, uint4 prefix);
SurfaceLitAttributes qcm_ps3766_reference_attributes(qcm_ps3766_reference_carrier c);
float qcm_ps3766_reference_pow5_bits(float x);
float qcm_ps3766_reference_angular_direct(float3 n, float3 v, float3 l, float3 h, float r);
float qcm_ps3766_reference_angular_environment(float cosine, float r);
qcm_ps3766_reference_buckets qcm_ps3766_reference_direct(float3 n, float3 v, float3 l, float r, float3 f0, float3 burley, float energy);
float3 qcm_ps3766_reference_shade(Surface s, qcm_ps3766_reference_carrier c);
float qcm_ps3766_reference_coverage_q(float red, float width);
// Own PS3766 finite count1 reference projection; namespace qcm_.
// requires: qcm_map_layers
// Pure local RGB/S/G/XY/AO only reuse qcm_map_layer_local. No donor post gate.
// Ordinary CB24.word0=0, EMPTY t94, early CB469.z0, CB638.word0=0,
// CB273.xy=(0,1), CB724.word0=0 are independent authored policies.
// Live Burley is NOT disabled by NoScreen. Original lighting/LUT writers,
// position-origin reg10, native fast contraction and MRT auxiliaries unknown.



qcm_ps3766_reference_varyings qcm_ps3766_reference_varyings_make(float4 clip_position, float2 raw_uv, float3 raw_n, float4 raw_t, float3 world_position, float2 pre_uv, uint valid) { qcm_ps3766_reference_varyings result_struct = {clip_position, raw_uv, raw_n, raw_t, world_position, pre_uv, valid}; return result_struct; }

qcm_ps3766_reference_qframe qcm_ps3766_reference_qframe_make(float3 n, float4 t) { qcm_ps3766_reference_qframe result_struct = {n, t}; return result_struct; }

qcm_ps3766_reference_carrier qcm_ps3766_reference_carrier_make(qcm_map_layer local, float3 native_cd, float3 native_f0, float3 mfp, float thickness, float3 burley, SurfaceLitSide side, float3 normal, bool valid) { qcm_ps3766_reference_carrier result_struct = {local, native_cd, native_f0, mfp, thickness, burley, side, normal, valid}; return result_struct; }

qcm_ps3766_reference_buckets qcm_ps3766_reference_buckets_make(float3 diffuse, float3 specular) { qcm_ps3766_reference_buckets result_struct = {diffuse, specular}; return result_struct; }

bool qcm_ps3766_reference_finite(float x) {return (asuint(x)&0x7f800000u)!=0x7f800000u;}
bool qcm_ps3766_reference_finite3(float3 x) {return all((asuint(x)&((uint3)(0x7f800000u)))!=((uint3)(0x7f800000u)));}
bool qcm_ps3766_reference_finite4(float4 x) {return all((asuint(x)&((uint4)(0x7f800000u)))!=((uint4)(0x7f800000u)));}
bool qcm_ps3766_reference_uv_domain(float2 x) {
    return all((asuint(x)&((uint2)(0x7f800000u)))!=((uint2)(0x7f800000u)))
        &&all(x>=((float2)(-2147483648.0)))&&all(x<=((float2)(2147483520.0)));
}
qcm_ps3766_reference_qframe qcm_ps3766_reference_decode_q(float2 split) {
    // Own fd35 %247..305. Packed-source closure is not a whole VS alias.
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
    return qcm_ps3766_reference_qframe_make(float3(nx, ny, nz),
        float4(tx, ty, tz, select((word&0x20000000u)!=0u, -1.0, 1.0)));
}
qcm_ps3766_reference_varyings qcm_ps3766_reference_vertex(qcm_ps3766_reference_input input, uint4 words, float4 uv) {
    float4x4 affine = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    float3x3 pose = engine_columns3(input.instance0.xyz, input.instance1.xyz, input.instance2.xyz);
    float3x3 scene = engine_columns3(engine_column4(frame.model, 0u).xyz, engine_column4(frame.model, 1u).xyz, engine_column4(frame.model, 2u).xyz);
    precise float pose_scale = length(engine_column3(pose, 2u));
    precise float scene_scale = length(engine_column3(scene, 2u));
    precise float2 split = input.original_q.xy;
    bool valid = qcm_ps3766_reference_finite4(input.original_q)
        &&all(split==floor(split))&&all(split>=((float2)(0)))&&all(split<=((float2)(65535)))
        &&input.original_q.z==0.0&&input.original_q.w==0.0
        &&qcm_ps3766_reference_finite3(input.position)
        &&qcm_ps3766_reference_uv_domain(input.source_uv01.xy)
        &&qcm_ps3766_reference_finite4(input.instance0)&&qcm_ps3766_reference_finite4(input.instance1)
        &&qcm_ps3766_reference_finite4(input.instance2)&&qcm_ps3766_reference_finite4(input.instance3)
        &&qcm_ps3766_reference_finite(pose_scale)&&pose_scale>0.0
        &&qcm_ps3766_reference_finite(scene_scale)&&scene_scale>0.0;
    // Provider rejects invalid/non-rigid/non-uniform/negative scene transforms.
    // Divide a SINGLE declared affine scale; do not normalize the Q columns
    // individually or use inverse-transpose CPU normals. Actual SceneAffine
    // rounding and source-camera origin remain an explicit reference pose.
    precise float scene_denominator = select(valid, scene_scale, 1.0);
    precise float pose_denominator = select(valid, pose_scale, 1.0);
    float3x3 scene_rotation = engine_columns3(engine_column3(scene, 0u)/scene_denominator, engine_column3(scene, 1u)/scene_denominator, engine_column3(scene, 2u)/scene_denominator);
    float3x3 pose_rotation = engine_columns3(engine_column3(pose, 0u)/pose_denominator, engine_column3(pose, 1u)/pose_denominator, engine_column3(pose, 2u)/pose_denominator);
    float3x3 rotation = mul(scene_rotation, pose_rotation);
    qcm_ps3766_reference_qframe q = qcm_ps3766_reference_decode_q(select(valid, split, ((float2)(0))));
    precise float4 world = mul(frame.model, (mul(affine, float4(input.position, 1))));
    precise float2 pre = qcm_map_layer_static_uv(input.source_uv01.xy,uv,words);
    return qcm_ps3766_reference_varyings_make(mul(frame.view_projection, world),input.source_uv01.xy,
        mul(rotation, q.n),float4(mul(rotation, q.t.xyz), q.t.w),world.xyz,pre,select(valid, 1u, 0u));
}
Surface qcm_ps3766_reference_surface(qcm_ps3766_reference_varyings input, bool front) {
    precise float3 delta = frame.camera_exposure.xyz-input.world_position;
    bool good = input.valid==1u&&qcm_ps3766_reference_finite3(delta)&&dot(delta,delta)>0.0
        &&qcm_ps3766_reference_finite3(input.raw_n)&&dot(input.raw_n,input.raw_n)>0.0
        &&qcm_ps3766_reference_finite4(input.raw_t)&&dot(input.raw_t.xyz,input.raw_t.xyz)>0.0
        &&qcm_ps3766_reference_uv_domain(input.raw_uv)&&qcm_ps3766_reference_uv_domain(input.pre_uv);
    precise float3 n = select(good, input.raw_n, float3(0, 0, 1));
    precise float3 v = select(good, delta, float3(0, 0, 1));
    float2 source_uv_layers[4] = {input.raw_uv, input.raw_uv, input.raw_uv, input.raw_uv};
    float4 source_normal_transforms[3] = {float4(1, 0, 0, 1), float4(1, 0, 0, 1), float4(1, 0, 0, 1)};
    float4 source_material_values[8] = {float4(input.raw_n, 0), input.raw_t, float4(input.pre_uv, 0, select(good, 1.0, 0.0)), ((float4)(0)), ((float4)(0)), ((float4)(0)), ((float4)(0)), ((float4)(0))};
    return engine_stage_surface(input.world_position, normalize(n), input.raw_t, input.raw_uv, source_uv_layers, source_normal_transforms, source_material_values, ((float4)(1)), normalize(v), front, engine_columns3(float3(1, 0, 0), float3(0, 1, 0), float3(0, 0, 1)), 1.0);
}
float3 qcm_ps3766_reference_normal(Surface s, float2 xy, uint4 prefix) {
    // Own %146/facing & %2304..2363: N faced, T and B initially NOT faced.
    // B uses original rawN and original tangent sign. Own subsequent
    // %2331..2335 normalizes the completed world vector with its own rsqrt.
    precise float3 nraw = s.material_values[0].xyz;
    precise float4 tangent = s.material_values[1];
    precise float sign = select(s.front_facing, 1.0, -1.0);
    precise float flip = select(!s.front_facing&&(prefix.y&4096u)!=0u, -1.0, 1.0);
    precise float3 t = tangent.xyz*flip;
    precise float3 b = cross(nraw,tangent.xyz)*tangent.w*flip;
    // Own %2298..2304 is a polynomial hemisphere followed by its OWN
    // local rsqrt, not sqrt(1-XY^2). Preserve the local normalization before
    // the raw N/T/B transform; normalize the completed vector afterwards.
    precise float square = dot(xy,xy);
    precise float z = 1.0-square*0.6000000238418579;
    precise float reciprocal = rsqrt(dot(float3(xy, z),float3(xy, z)));
    precise float x = reciprocal*xy.x;
    precise float y = reciprocal*xy.y;
    precise float nz = z*reciprocal;
    precise float3 first = nz*(nraw*sign);
    precise float3 second = x*t+first;
    return second+y*b;
}
SurfaceLitSide qcm_ps3766_reference_latent(float3 rgb, uint4 r87, uint4 r93) {
    // Own %1615..1636 always runs under actual 0x74000, even with bit17clear.
    // The shared side_local has a bit17-only RGB entry and cannot be reused.
    precise float lum = dot(rgb,float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
    precise float3 normalized = ((float3)(1.0));
    if (lum>0.00000011899999918796311) {precise float reciprocal = 1.0/lum;normalized=saturate(reciprocal*rgb);}
    precise float3 colour = qcm_map_layer_packed3(r93.y);
    precise float3 side_rgb = colour+(normalized-colour)*qcm_map_layer_byte(r87.x,3u);
    // Numeric side/retro/presence have no output in this projection; its input
    // contract rejects those operations. The rough angular baseline stays live.
    return SurfaceLitSide_make(side_rgb,0.0,0.0,0.0,0.0,true);
}
float3 qcm_ps3766_reference_burley(float3 cd, float3 mfp, float thickness, uint4 prefix) {
    precise float3 path = mfp;
    if ((prefix.x&131072u)!=0u) {
        precise float maximum = max(cd.x,max(cd.y,cd.z));
        precise float reciprocal = 0.0;
        if (maximum>0.0) {reciprocal=asfloat(2129859010-asint(maximum));}
        precise float3 first = cd*mfp;
        path=first*reciprocal;
    }
    // Own %3234..3285: positive floor, clear22 independent ready replacement.
    precise float3 delta = cd-((float3)(0.33000001311302185));
    precise float3 square = delta*delta;
    precise float3 fourth = square*square;
    precise float3 rate = (100.0*fourth+((float3)(3.5)))/max(path,((float3)(0.00006103515625)));
    precise float exponent_first = thickness*asfloat(0xbfb8aa3bu);
    precise float exponent_second = thickness*asfloat(0xbef6384fu);
    precise float3 first = exp2(rate*exponent_first)*0.25;
    precise float3 second = exp2(rate*exponent_second)*0.75;
    return second+first;
}
qcm_ps3766_reference_carrier qcm_ps3766_reference_carrier_make(Surface s, qcm_map_layer local, uint4 words, float4 sample_value, uint4 r86, uint4 r87, uint4 r93, uint4 prefix) {
    precise float metal = saturate(local.s-0.10000000149011612)*asfloat(0x3f8e38e4u);
    precise float3 cd = saturate((1.0-metal)*local.rgb);
    precise float3 f0 = saturate(metal*local.rgb+((float3)(min(local.s,0.10000000149011612))));
    // Native PS %1178/%1180/%1186 and %1590..1605: MFP activation,
    // RGB/scalar selection and packed thickness are independent file fields.
    precise float gain = float((r86.z>>16u)&255u)*0.007843137718737125;
    precise float3 mfp = ((float3)(0));
    if (qcm_map_layer_bit(words.x,16u)) {
        precise float3 color = select(qcm_map_layer_bit(words.x,24u), sample_value.rgb, ((float3)(sample_value.g)));
        mfp=color*gain;
    }
    precise float thickness = 0.003921568859368563;
    if (qcm_map_layer_bit(words.x,14u)) {
        precise float scale = qcm_map_layer_packed3(r87.z).x;
        thickness=max(sample_value.a*scale,0.003921568859368563);
    }
    precise float3 normal = qcm_ps3766_reference_normal(s,local.xy,prefix);
    precise float3 burley = qcm_ps3766_reference_burley(cd,mfp,thickness,prefix);
    SurfaceLitSide side = SurfaceLitSide_make(((float3)(0)),0.0,0.0,0.0,0.0,true);
    if ((words.x&475136u)!=0u) {
        side=qcm_ps3766_reference_latent(local.rgb,r87,r93);
    }
    bool valid = s.material_values[2].w==1.0&&qcm_ps3766_reference_finite3(local.rgb)
        &&qcm_ps3766_reference_finite(local.s)&&qcm_ps3766_reference_finite(local.g)
        &&qcm_ps3766_reference_finite(local.o)&&qcm_ps3766_reference_finite3(mfp)
        &&qcm_ps3766_reference_finite3(burley)&&qcm_ps3766_reference_finite3(side.rgb)
        &&qcm_ps3766_reference_finite3(normal)&&dot(normal,normal)>0.0;
    return qcm_ps3766_reference_carrier_make(local,cd,f0,mfp,thickness,burley,side,normal,valid);
}
SurfaceLitAttributes qcm_ps3766_reference_attributes(qcm_ps3766_reference_carrier c) {
    // Numeric carrier is private. Generic debug consumes encoded surface.
    // All generic transmission/scatter paths are zero: own split light loop
    // handles live Burley before native final composition, without doubles.
    return SurfaceLitAttributes_make(c.local.rgb,c.local.s,c.local.g,normalize(c.normal),true,c.local.o,
        ((float3)(0)),1.0,((float3)(0)),1.0,((float3)(0)),((float3)(0)),((float3)(0)),
        ((float4)(0)),float4(c.native_f0, 1),c.side);
}
float qcm_ps3766_reference_pow5_bits(float x) {
    // Own angular fit integer conversion needs a declared finite endpoint.
    // x<=0 uses zero endpoint; positive x retains signed-fit RNE terms.
    if (x<=0.0) {return 0.0;}
    precise float bits = float(asint(x));
    precise float multiply = bits*5.0;
    precise float shifted = multiply+(-4261169664.0);
    // Original signed conversion has no defined out-of-range contract.
    // Reject that reference light configuration, do not clamp a native term.
    if (!qcm_ps3766_reference_finite(shifted)||shifted< -2147483648.0||shifted>2147483520.0) {
        return asfloat(0x7fc00000u);
    }
    return saturate(asfloat(int(shifted)));
}
float qcm_ps3766_reference_angular_direct(float3 n, float3 v, float3 l, float3 h, float r) {
    // Own %13036..13078 and %14159..14201. Filtered roughness/light-modifier
    // are preview r/1. Presence0 is proved, but the baseline is STILL live.
    precise float nh = abs(dot(n,h));precise float vh = dot(v,h);precise float r2 = r*r;
    precise float fit = max(0.550000011920929-r*0.20000000298023224,1.25-r*1.600000023841858);
    precise float first = ((min(r2*4.0,1.0)+nh)*fit/(nh+0.02500000037252903))*(vh*vh);
    precise float light = 1.0-qcm_ps3766_reference_pow5_bits(1.0-saturate(dot(n,l)));
    precise float view = 1.0-qcm_ps3766_reference_pow5_bits(0.9999899864196777-abs(dot(n,v)));
    precise float second = (light*1.0499999523162842)*view;
    precise float difference = (first-second)*r;
    precise float baseline = second+r2*0.3799999952316284;
    return baseline+difference;
}
float qcm_ps3766_reference_angular_environment(float cosine, float r) {
    // Own %12735..12771, original approximate sqrt signed-bit operand.
    precise float a = cosine*0.5+0.5;precise float r2 = r*r;
    precise float root = asfloat((asint(a)>>1u)+532487669);
    precise float fit = max(0.550000011920929-r*0.20000000298023224,1.25-r*1.600000023841858);
    precise float first = ((min(r2*4.0,1.0)+root)*fit/(root+0.02500000037252903))*a;
    precise float second = (1.0-qcm_ps3766_reference_pow5_bits(1.0-cosine))*1.0499999523162842;
    return second+r2*0.3799999952316284+(first-second)*r;
}
qcm_ps3766_reference_buckets qcm_ps3766_reference_direct(float3 n, float3 v, float3 l, float r, float3 f0, float3 burley, float energy) {
    // Explicit analytic GGX/Fresnel/Smith replaces native D/visibility/LUT,
    // not local colour or T78. Direct and area both use this reference lobe;
    // area incoming uses engine axis_u/v solid-angle approximation.
    precise float ndl = max(dot(n,l),0.0);precise float ndv = max(dot(n,v),0.0001);
    precise float3 diffuse = burley*(energy*max(-dot(n,l),0.0));
    precise float3 specular = ((float3)(0));
    if (ndl>0.0) {
        precise float3 half_vector = v+l;
        if (!qcm_ps3766_reference_finite3(half_vector)||dot(half_vector,half_vector)<=0.0) {
            return qcm_ps3766_reference_buckets_make(((float3)(asfloat(0x7fc00000u))),((float3)(0)));
        }
        precise float3 h = normalize(half_vector);precise float ndh = max(dot(n,h),0.0);precise float vdh = max(dot(v,h),0.0);
        precise float alpha = r*r;precise float a2 = alpha*alpha;
        precise float d = a2/(PI*pow(ndh*ndh*(a2-1.0)+1.0,2.0));
        precise float k = pow(r+1.0,2.0)/8.0;
        precise float visibility = (ndl/(ndl*(1.0-k)+k))*(ndv/(ndv*(1.0-k)+k));
        precise float3 fresnel = f0+(((float3)(1))-f0)*pow(1.0-vdh,5.0);
        precise float angular = qcm_ps3766_reference_angular_direct(n,v,l,h,r);
        diffuse+=(((float3)(1))-fresnel)*(angular*ndl/PI);
        specular=(d*visibility*fresnel/max(4.0*ndl*ndv,0.0001))*ndl;
    }
    return qcm_ps3766_reference_buckets_make(diffuse,specular);
}
float3 qcm_ps3766_reference_shade(Surface s, qcm_ps3766_reference_carrier c) {
    if (!c.valid) {return float3(1, 0, 1);}
    precise float3 n = normalize(c.normal);precise float3 v = s.view_dir;precise float r = max(1.0-saturate(c.local.g),0.03);
    // Own H55/S69 energy is not restored. This explicit authored E has no Cd.
    precise float energy = 1.0-max(c.native_f0.x,max(c.native_f0.y,c.native_f0.z));
    precise float3 diffuse = ((float3)(0));precise float3 specular = ((float3)(0));
    for(uint i = 0u;i<frame.light_count.x;i+=1u) {
        LightGpu light = lights[i];
        if (!qcm_ps3766_reference_finite4(light.source)||!qcm_ps3766_reference_finite4(light.radiance)
            ||!qcm_ps3766_reference_finite4(light.axis_u)||!qcm_ps3766_reference_finite4(light.axis_v)) {
            return float3(1, 0, 1);
        }
        precise float3 l = ((float3)(0));precise float attenuation = 1.0;
        if (light.source.w>0.5) {
            precise float3 delta = light.source.xyz-s.world_position;precise float native_distance2 = dot(delta,delta);
            if (!qcm_ps3766_reference_finite(native_distance2)||native_distance2<=0.0) {return float3(1, 0, 1);}
            precise float distance2 = max(native_distance2,0.0001);
            l=delta*rsqrt(distance2);
            attenuation=max(length(cross(light.axis_u.xyz,light.axis_v.xyz)),0.0001)/distance2;
        } else {
            if (dot(light.source.xyz,light.source.xyz)<=0.0) {return float3(1, 0, 1);}
            l=normalize(light.source.xyz);
        }
        qcm_ps3766_reference_buckets bucket = qcm_ps3766_reference_direct(n,v,l,r,c.native_f0,c.burley,energy);
        diffuse+=(bucket.diffuse*light.radiance.xyz)*attenuation;
        specular+=(bucket.specular*light.radiance.xyz)*attenuation;
    }
    precise float ndv = saturate(dot(n,v));
    // Preview SH/latlong radiance replace original LGV/cache/probe incoming.
    // Own opacity1/sideAmount0 IBL: Burley*E*incomingBack, no extra Cd/F0/AO.
    diffuse+=sh_irradiance(n)*(c.local.o*qcm_ps3766_reference_angular_environment(ndv,r));
    diffuse+=(c.burley*energy)*sh_irradiance(-n);
    precise float3 reflected = reflect(-v,n);precise float2 uv = latlong(reflected);
    precise float max_lod = float(qcm_ps3766_reference_texture_levels(environment_specular)-1u);
    precise float3 incoming = environment_specular.SampleLevel(environment_sampler, uv, r*max_lod).rgb;
    specular+=(incoming*c.native_f0)*c.local.o;
    // Reject undefined signed fit/nonfinite lighting without substituting
    // a physical input. Generic finite reference lights normally pass.
    if (!qcm_ps3766_reference_finite3(diffuse)||!qcm_ps3766_reference_finite3(specular)) {return float3(1, 0, 1);}
    // Own %14717..14793. D and S never aggregated before these operations.
    precise float3 root = sqrt(c.native_cd);
    precise float3 diffuse_first = root*diffuse;
    precise float3 diffuse_cap = min(diffuse_first,((float3)(32255.0)));
    precise float3 specular_cap = min(specular,((float3)(32255.0)));
    precise float3 diffuse_second = diffuse_cap*root;
    return diffuse_second+specular_cap;
}
float qcm_ps3766_reference_coverage_q(float red, float width) {
    // Own pre %281..294. Explicit width0 ordered IEEE/DXILsat reference.
    // Not a claim about original fdiv fast NaN/Inf or native sample pattern.
    if (width==0.0) {return select(red>0.5, 1.0, 0.0);}
    precise float shifted = width-0.0625;
    precise float numerator = shifted+red*0.125;
    precise float q = saturate(numerator/(width*2.0));
    precise float square = q*q;
    return saturate(square*(3.0-q*2.0));
}
// Complete value records and forward-used function declarations.
struct qcm_world61c7_input {
    [[vk::location(0)]] float3 position : TEXCOORD0;
    [[vk::location(3)]] float4 source_uv01 : TEXCOORD3;
    [[vk::location(9)]] float4 instance0 : TEXCOORD9;
    [[vk::location(10)]] float4 instance1 : TEXCOORD10;
    [[vk::location(11)]] float4 instance2 : TEXCOORD11;
    [[vk::location(12)]] float4 instance3 : TEXCOORD12;
    // Same-buffer UGB+44 original packedQTangent, two exact integer u16s.
    [[vk::location(19)]] float4 world_qtangent : TEXCOORD19;
};
struct qcm_world61c7_varyings {
    float4 clip_position : SV_Position;
    [[vk::location(0)]] sample float2 raw_uv : TEXCOORD0;
    [[vk::location(1)]] sample float3 raw_n : TEXCOORD1;
    [[vk::location(2)]] sample float4 raw_t : TEXCOORD2;
    [[vk::location(3)]] sample float3 world_position : TEXCOORD3;
};
struct qcm_world61c7_qframe { float3 n; float4 t;};
struct qcm_world61c7_ray { float3 direction; float2 q; float2 mask_uv; bool valid;};
struct qcm_world61c7_local { qcm_map_layer surface; SurfaceLitSide side;};
qcm_world61c7_varyings qcm_world61c7_varyings_make(float4 clip_position, float2 raw_uv, float3 raw_n, float4 raw_t, float3 world_position);
qcm_world61c7_qframe qcm_world61c7_qframe_make(float3 n, float4 t);
qcm_world61c7_qframe qcm_world61c7_decode_q(float2 split);
qcm_world61c7_varyings qcm_world61c7_vertex_body(qcm_world61c7_input input);
bool qcm_world61c7_finite(float x);
bool qcm_world61c7_finite3(float3 v);
bool qcm_world61c7_floor_domain(float2 v);
Surface qcm_world61c7_surface(qcm_world61c7_varyings input, bool front);
qcm_world61c7_ray qcm_world61c7_ray_make(float3 direction, float2 q, float2 mask_uv, bool valid);
qcm_world61c7_ray qcm_world61c7_ray_domain(Surface s);
float3 qcm_world61c7_adjust_radiance(float3 texel, float2 q);
qcm_world61c7_local qcm_world61c7_local_make(qcm_map_layer surface, SurfaceLitSide side);
qcm_world61c7_local qcm_world61c7_local_record(Surface s);
SurfaceLitAttributes qcm_world61c7_attributes(Surface s, qcm_world61c7_local local, float3 radiance);
EngineFragmentOutput qcm_world61c7_wire_body(qcm_world61c7_varyings input);
// Own c3531fb9/85079 World count1 library; namespace qcm_.
// requires: mat_core, qcm_map_layers
// FullGI/World/source/packed indices and reference identity pose belong to
// FF25 provider. No runtime research path, global QA API or CPU normal input.
// policy1: own raw-Q frame + offline eye ray; NoWeather/NoSceneLayers;
// visibility1; NoScreen CB3[273].xy=(0,1); analytic global lighting;
// explicit clamp-linear S5 / repeat-linear S2 preview samplers.



qcm_world61c7_varyings qcm_world61c7_varyings_make(float4 clip_position, float2 raw_uv, float3 raw_n, float4 raw_t, float3 world_position) { qcm_world61c7_varyings result_struct = {clip_position, raw_uv, raw_n, raw_t, world_position}; return result_struct; }

qcm_world61c7_qframe qcm_world61c7_qframe_make(float3 n, float4 t) { qcm_world61c7_qframe result_struct = {n, t}; return result_struct; }
qcm_world61c7_qframe qcm_world61c7_decode_q(float2 split) {
    // Original85079 SSA125..184: individual float operations retained.
    // Native fast/FMad contraction and CPU f64 differences remain disclosed.
    uint word = uint(split.x) | (uint(split.y)<<16u);
    precise float a = float(word&1023u)*asfloat(0x3ab53240u)+asfloat(0xbf3504f3u);
    precise float b = float((word>>10u)&1023u)*asfloat(0x3ab53240u)+asfloat(0xbf3504f3u);
    precise float c = float((word>>20u)&511u)*asfloat(0x3b355fa3u)+asfloat(0xbf3504f3u);
    precise float d = sqrt(1.0-saturate(dot(float3(a, b, c),float3(a, b, c))));
    precise float4 q = float4(a, b, c, d);
    switch (word>>30u) {
        case 0u:{ q=float4(d, a, b, c);  break; }
        case 1u:{ q=float4(a, d, b, c);  break; }
        case 2u:{ q=float4(a, b, d, c);  break; }
        default:{ break; }
    }
    precise float yy = (q.y*2.0)*q.y;
    precise float tx = (1.0-yy)-(q.z*q.z)*2.0;
    precise float nx = (q.w*q.y+q.z*q.x)*2.0;
    precise float ty = (q.w*q.z+q.y*q.x)*2.0;
    precise float ny = (q.y*2.0)*q.z-q.w*(q.x*2.0);
    precise float tz = q.z*(q.x*2.0)-q.w*(q.y*2.0);
    precise float nz = (1.0-(q.x*2.0)*q.x)-yy;
    precise float sign = select((word&0x20000000u)!=0u, -1.0, 1.0);
    return qcm_world61c7_qframe_make(float3(nx, ny, nz),float4(tx, ty, tz, sign));
}
qcm_world61c7_varyings qcm_world61c7_vertex_body(qcm_world61c7_input input) {
    float4x4 affine = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    // Provider requires identity source instances. This retains the actual
    // draw transform rather than claiming a runtime native instance writer.
    precise float4 world = mul(frame.model, (mul(affine, float4(input.position, 1.0))));
    qcm_world61c7_qframe q = qcm_world61c7_decode_q(input.world_qtangent.xy);
    return qcm_world61c7_varyings_make(mul(frame.view_projection, world),input.source_uv01.xy,q.n,q.t,world.xyz);
}
bool qcm_world61c7_finite(float x) {return (asuint(x)&0x7f800000u)!=0x7f800000u;}
bool qcm_world61c7_finite3(float3 v) {return all((asuint(v)&((uint3)(0x7f800000u)))!=((uint3)(0x7f800000u)));}
bool qcm_world61c7_floor_domain(float2 v) {
    return qcm_world61c7_finite(v.x)&&qcm_world61c7_finite(v.y)
        &&all(v>=((float2)(-2147483648.0)))&&all(v<=((float2)(2147483520.0)));
}
Surface qcm_world61c7_surface(qcm_world61c7_varyings input, bool front) {
    precise float3 source_point = engine_source_position(input.world_position);
    precise float3 source_eye = engine_source_position(frame.camera_exposure.xyz);
    precise float3 source_view = source_eye-source_point;
    precise float view2 = dot(source_view,source_view);
    precise float normal2 = dot(input.raw_n,input.raw_n);
    bool valid = qcm_world61c7_finite3(source_point)&&qcm_world61c7_finite3(source_eye)
        &&qcm_world61c7_finite3(source_view)&&qcm_world61c7_finite(view2)&&view2>0.0
        &&qcm_world61c7_finite3(input.raw_n)&&qcm_world61c7_finite(normal2)&&normal2>0.0
        &&qcm_world61c7_finite3(input.raw_t.xyz)&&qcm_world61c7_finite(input.raw_t.w)
        &&qcm_world61c7_floor_domain(input.raw_uv);
    precise float3 safe_view = select(valid, source_view, float3(1, 0, 0));
    // Placeholder world_normal only satisfies generic Surface ABI. All actual
    // local/interior frame math below consumes private unnormalized N/T.
    float3x3 basis = engine_columns3(engine_column4(frame.model, 0u).xyz, engine_column4(frame.model, 1u).xyz, engine_column4(frame.model, 2u).xyz);
    precise float3 safe_n = select(valid, input.raw_n, float3(0, 0, 1));
    float4 values[8] = {float4(input.raw_n, 0), input.raw_t, float4(normalize(safe_view), select(valid, 1.0, 0.0)), ((float4)(0)), ((float4)(0)), ((float4)(0)), ((float4)(0)), ((float4)(0))};
    precise float3 preview_view = frame.camera_exposure.xyz-input.world_position;
    precise float3 safe_preview_view = select(valid, preview_view, float3(1, 0, 0));
    float2 source_uv_layers[4] = {input.raw_uv, input.raw_uv, input.raw_uv, input.raw_uv};
    float4 source_normal_transforms[3] = {float4(1, 0, 0, 1), float4(1, 0, 0, 1), float4(1, 0, 0, 1)};
    return engine_stage_surface(input.world_position, normalize(mul(basis, safe_n)), float4(mul(basis, input.raw_t.xyz), input.raw_t.w), input.raw_uv, source_uv_layers, source_normal_transforms, values, ((float4)(1)), normalize(safe_preview_view), front, engine_columns3(float3(1, 0, 0), float3(0, 1, 0), float3(0, 0, 1)), 1.0);
}

qcm_world61c7_ray qcm_world61c7_ray_make(float3 direction, float2 q, float2 mask_uv, bool valid) { qcm_world61c7_ray result_struct = {direction, q, mask_uv, valid}; return result_struct; }
qcm_world61c7_ray qcm_world61c7_ray_domain(Surface s) {
    precise float4 box = asfloat(params.prefix_c39);
    precise float encoded_value = select(box.x<0.0, -box.x, 0.0);
    bool encoded_valid = qcm_world61c7_finite(encoded_value)&&encoded_value>=0.0&&encoded_value<4294967296.0;
    uint encoded = uint(select(encoded_valid, encoded_value, 0.0));
    precise float2 grid = select(box.x<0.0, float2(float(encoded&15u), float((encoded>>4u)&15u)), ((float2)(1)));
    precise float2 p = grid*s.uv;
    bool grid_valid = all(grid>((float2)(0)));bool p_valid = qcm_world61c7_floor_domain(p);
    precise float2 safe_p = select(p_valid, p, ((float2)(0)));
    precise float2 q = safe_p-((float2)(((int2)(floor(safe_p)))));
    // Original T22 uses scaled UV divided back by grid before frac. Keep
    // that floating-point ordering independently of the ray-cell fraction.
    precise float2 mask_uv = frac(safe_p/select(grid_valid, grid, ((float2)(1))));
    precise float2 origin = frac(-q)*float2(box.z, 1.0);
    precise float face = select(s.front_facing, 1.0, -1.0);
    precise float3 n = s.material_values[0].xyz*face;
    precise float3 t = s.material_values[1].xyz*face;
    precise float3 b = cross(s.material_values[0].xyz,s.material_values[1].xyz)*(s.material_values[1].w*face);
    // Original negative normalized eye->surface => source surface->eye.
    precise float3 v = s.material_values[2].xyz;
    precise float3 ray = float3(dot(v,n), dot(v,t), dot(v,b));
    bool axes_valid = all(ray!=((float3)(0)))&&qcm_world61c7_finite3(ray);
    precise float3 safe_ray = select(axes_valid, ray, ((float3)(1)));
    precise float tx = max(box.w/safe_ray.x,0.0);
    precise float ty = max(-origin.x/safe_ray.y,(box.z-origin.x)/safe_ray.y);
    precise float tz = max(-origin.y/safe_ray.z,(1.0-origin.y)/safe_ray.z);
    precise float distance = min(min(tx,ty),tz);
    precise float3 hit = float3(safe_ray.x*distance-box.w*0.5, origin.x-box.z*0.5+safe_ray.y*distance, (origin.y-0.5)+safe_ray.z*distance);
    precise float norm2 = dot(hit,hit);
    bool valid = s.material_values[2].w==1.0&&encoded_valid&&grid_valid&&p_valid&&axes_valid
        &&qcm_world61c7_finite(distance)&&qcm_world61c7_finite3(hit)&&qcm_world61c7_finite(norm2)&&norm2>0.0;
    precise float3 safe_hit = select(valid, hit, float3(0, 0, 1));
    precise float safe_norm2 = select(valid, norm2, 1.0);
    return qcm_world61c7_ray_make(safe_hit*rsqrt(safe_norm2),q,mask_uv,valid);
}
float3 qcm_world61c7_adjust_radiance(float3 texel, float2 q) {
    // Original T22 mip0 at raw primary fraction: S2/s1 state publisher unknown.
    precise float3 mask = sample_interior_mask_level(q,0.0).rgb;
    precise float4 mask_modulation = params.reference_mask_modulation;
    precise float3 adjusted = (mask_modulation.rgb-mask)*mask_modulation.a+mask;
    // Native %2170..%2192 / %13417..19. The common carrier3307 is
    // opacity literal1, NOT AO3309. AO participates in other lighting only.
    precise float3 gain = qcm_map_layer_packed3(params.l0_r87.y);
    return ((texel*adjusted)*gain)*params.reference_radiance_gain;
}
// Native base-weight bypass leaves gate/edge/MFP outside this NoScreen output.

qcm_world61c7_local qcm_world61c7_local_make(qcm_map_layer surface, SurfaceLitSide side) { qcm_world61c7_local result_struct = {surface, side}; return result_struct; }
qcm_world61c7_local qcm_world61c7_local_record(Surface s) {
    precise float2 uv = qcm_map_layer_uv(s.uv,params.l0_uv,params.l0_words,params.l0_r86,params.l0_r89,params.l0_atlas_phase);
    precise float2 dx = ddx(uv);precise float2 dy = ddy(uv);uint flags = params.l0_words.x;
    precise float4 color = ((float4)(1));precise float4 normal = ((float4)(0));precise float4 tint = ((float4)(0));
    if ((flags&0x80u)!=0u) {color=sample_l0_color_grad(uv,dx,dy);}
    if ((flags&0x100u)!=0u) {normal=sample_l0_normal_grad(uv,dx,dy);}
    if ((flags&0x1000u)!=0u) {tint=sample_l0_tint_mask_grad(uv,dx,dy);}
    qcm_map_layer local = qcm_map_layer_local(params.l0_words,params.l0_r86,params.l0_r87,params.l0_r88,params.l0_r89,color,normal,tint,((float4)(0)));
    // Presence affects angular diffuse even with the omitted medium colour.
    precise float presence = select((params.l0_words.y&0x20000u)!=0u, 1.0, 0.0);
    return qcm_world61c7_local_make(local,SurfaceLitSide_make(((float3)(0)),0.0,0.0,presence,0.0,true));
}
SurfaceLitAttributes qcm_world61c7_attributes(Surface s, qcm_world61c7_local local, float3 radiance) {
    precise float face = select(s.front_facing, 1.0, -1.0);
    precise float3 n = s.material_values[0].xyz*face;
    precise float3 t = s.material_values[1].xyz*face;
    precise float3 b = cross(s.material_values[0].xyz,s.material_values[1].xyz)*(s.material_values[1].w*face);
    if (!s.front_facing&&(params.prefix_words.y&0x1000u)!=0u) {t=-t;b=-b;}
    precise float2 xy = local.surface.xy;
    precise float nz = 1.0-0.6000000238418579*dot(xy,xy);
    // Own %2461..2501 normalizes local(xy,z), then native world sum is
    // (T*local.x+N*local.z)+B*local.y, then normalizes the completed frame.
    precise float3 normalized_local = float3(xy, nz)*rsqrt(dot(float3(xy, nz),float3(xy, nz)));
    precise float3 combined = (t*normalized_local.x+n*normalized_local.z)+b*normalized_local.y;
    precise float3 original_n = combined*rsqrt(dot(combined,combined));
    float3x3 preview_basis = engine_columns3(engine_column4(frame.model, 0u).xyz, engine_column4(frame.model, 1u).xyz, engine_column4(frame.model, 2u).xyz);
    precise float3 normal = normalize(mul(preview_basis, original_n));
    // Same native metal multiplication/F0 RGB formula, explicit private
    // override; generic lighting itself remains declared analytic preview.
    precise float metal = saturate(local.surface.s-asfloat(0x3dcccccdu))*asfloat(0x3f8e38e4u);
    precise float3 f0 = saturate(metal*local.surface.rgb+((float3)(min(local.surface.s,asfloat(0x3dcccccdu)))));
    // No native T77/thickness/ready/directBurley in this original PS.
    // Native MFP feeds omitted screen diffusion only; no back-lobe or
    // transmittance is manufactured from that carrier in this output.
    return SurfaceLitAttributes_make(local.surface.rgb,local.surface.s,local.surface.g,normal,true,local.surface.o,
        radiance,1.0,((float3)(0)),1.0,((float3)(0)),((float3)(0)),((float3)(0)),
        ((float4)(0)),float4(f0, 1.0),local.side);
}
EngineFragmentOutput qcm_world61c7_wire_body(qcm_world61c7_varyings input) {
    return EngineFragmentOutput_make(float4(engine_highlight(((float3)(0.08))), 1.0),0xffffffffu);
}
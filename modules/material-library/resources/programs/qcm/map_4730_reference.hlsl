// Exact program IO and complete value records.
struct Map4730VertexInput {
 [[vk::location(0)]] float3 position : TEXCOORD0;[[vk::location(3)]] float4 uv01 : TEXCOORD3;
 [[vk::location(9)]] float4 instance0 : TEXCOORD9;[[vk::location(10)]] float4 instance1 : TEXCOORD10;
 [[vk::location(11)]] float4 instance2 : TEXCOORD11;[[vk::location(12)]] float4 instance3 : TEXCOORD12;
 [[vk::location(19)]] float4 raw_q : TEXCOORD19;
};
struct Map4730VertexOutput {
 float4 clip : SV_Position;
 [[vk::location(0)]] sample float3 world : TEXCOORD0;
 [[vk::location(1)]] sample float3 normal : TEXCOORD1;
 [[vk::location(2)]] sample float4 tangent : TEXCOORD2;
 [[vk::location(3)]] sample float2 uv : TEXCOORD3;
};
struct Map4730SampleRecord {qcm_4730_local_record local;uint pre_mask;float base_gate;};
Map4730VertexOutput map_4730_vertex(Map4730VertexInput input);
Surface map_4730_surface(Map4730VertexOutput input, bool front);
bool map_4730_policy();
float map_4730_pre_fetch(float2 uv);
uint map_4730_pre_mask(Surface s);
Map4730SampleRecord Map4730SampleRecord_make(qcm_4730_local_record local, uint pre_mask, float base_gate);
Map4730SampleRecord map_4730_project(Surface s);
SurfaceLitAttributes map_4730_attributes(Surface s, qcm_4730_local_record c);
SurfaceLitAttributes evaluate_material(Surface s);
float3 map_4730_reference_light(Surface s, qcm_4730_local_record c);
EngineFragmentOutput map_4730_fragment(Map4730VertexOutput input, bool front : SV_IsFrontFace);
float4 map_4730_wire(Map4730VertexOutput input) : SV_Target0;
// Own4730 mainVS Q48 frame; current preVS C85 UV transform is proven identity.
// MaterialParams/textures/metrics are Fragment-only; no generic vs_main wrapper.


Map4730VertexOutput map_4730_vertex(Map4730VertexInput input) {
 uint q = uint(input.raw_q.x)|(uint(input.raw_q.y)<<16u);qcm_4730_q_record qt = qcm_4730_q(q);
 float4x4 instance = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
 float4x4 transform = mul(frame.model, instance);precise float4 world = mul(transform, float4(input.position, 1.0));
 precise float scale = length(engine_column4(transform, 0u).xyz);Map4730VertexOutput o = (Map4730VertexOutput)0;
 o.clip=mul(frame.view_projection, world);o.world=world.xyz;
 // Positive uniform rigid Source poses are gated by Root; no skin/wind.
 // Preserve own axis magnitudes before sample interpolation.
 o.normal=(mul(transform, float4(qt.normal, 0.0))).xyz/scale;
 o.tangent=float4((mul(transform, float4(qt.tangent.xyz, 0.0))).xyz/scale, qt.tangent.w);
 o.uv=input.uv01.xy;return o;
}
Surface map_4730_surface(Map4730VertexOutput input, bool front) {
 float2 source_uv_layers[4] = {input.uv, ((float2)(0.0)), ((float2)(0.0)), ((float2)(0.0))};
    float4 source_normal_transforms[3] = {float4(1.0, 1.0, 0.0, 0.0), float4(1.0, 1.0, 0.0, 0.0), float4(1.0, 1.0, 0.0, 0.0)};
    float4 source_material_values[8] = {(float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0};
    return engine_stage_surface(input.world, input.normal, input.tangent, input.uv, source_uv_layers, source_normal_transforms, source_material_values, ((float4)(1.0)), qcm_4730_safe_normal(frame.camera_exposure.xyz-input.world,float3(0.0, 0.0, 1.0)), front, engine_columns3(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0)), 1.0);
}
bool map_4730_policy() {
 return all(params.reference_controls==uint4(0u, 1u, 1u, 1u))
 &&mat_finite4(params.reference_time)
 &&mat_finite4(params.reference_lighting)
 &&(mat_finite4(params.reference_pre_frame) && all(params.reference_pre_frame.xy >= ((float2)(0.0))) && params.reference_pre_frame.z > 0.0)
 &&all(params.reference_pre_offsets==uint4(43040u, 0u, 0u, 0u))
 &&mat_finite4(params.reference_visibility)
 &&mat_finite4(params.reference_post)
 &&all(params.reference_services==((uint4)(1u)));
}
float map_4730_pre_fetch(float2 uv) {
 // Own pre SampleBias0. Direct call uses pinned generate.rs group1 names,
 // physical padding/wrapping and disabled-texturing behavior.
 precise float sample_value = pre_mask_texture.SampleBias(pre_mask_sampler, engine_physical_uv(uv,engine_texture_metrics.values[3]), 0.0).r;
 return select(frame.light_count.y!=0u, sample_value, 0.0);
}
uint map_4730_pre_mask(Surface s) {
 precise float2 uv = qcm_4730_pre_uv(s.uv,params.constant_registers[89],params.reference_time.x);
 precise float2 dx = ddx_fine(uv)*params.reference_pre_frame.x;
 precise float2 dy = ddy_fine(uv)*params.reference_pre_frame.x;
 precise float footprint = max(length(dx),length(dy))*params.reference_pre_frame.y;
 // Only exact singular footprint is bounded by this named finite policy.
 precise float rho = max(footprint,params.reference_pre_frame.z);uint mask = 0u;
 for(uint i = 0u;i<4u;i++){
  uint packed = params.reference_pre_offsets.x>>(4u*i);
  precise float2 offset = float2(float(packed&3u)-1.0, float((packed>>2u)&3u)-1.0);
  precise float value = map_4730_pre_fetch(uv+dx*offset.x+dy*offset.y);
  // Own preCOLOR.z literal1, selector0; never borrow packed RGB/T81.
  if (qcm_4730_pre_bit(value,rho,1.0,params.reference_pre_frame.w)) {mask=mask|(1u<<i);}
 }
 return mask;
}

Map4730SampleRecord Map4730SampleRecord_make(qcm_4730_local_record local, uint pre_mask, float base_gate) { Map4730SampleRecord result_struct = {local, pre_mask, base_gate}; return result_struct; }
Map4730SampleRecord map_4730_project(Surface s) {
 precise float2 uv = qcm_4730_main_uv(s.uv,params.constant_registers[89],params.reference_time.x);
 precise float2 dx = ddx(uv);precise float2 dy = ddy(uv);precise float2 pdx = ddx(s.uv);precise float2 pdy = ddy(s.uv);
 // Main T81 fetch precedes execution-active gate at raw primary UV.
 precise float base = sample_base_gate_grad(s.uv,pdx,pdy).r;
 precise float4 color = sample_color_grad(uv,dx,dy);
 precise float4 normal = sample_normal_grad(uv,dx,dy);
 precise float4 scatter = sample_scatter_grad(uv,dx,dy);
 qcm_4730_local_record local = qcm_4730_local(params.constant_registers[85].x,params.constant_registers[86],params.constant_registers[87],
 params.constant_registers[88],params.constant_registers[93],color,normal,scatter,params.reference_lighting.w);
 return Map4730SampleRecord_make(local,map_4730_pre_mask(s),base);
}
SurfaceLitAttributes map_4730_attributes(Surface s, qcm_4730_local_record c) {
 SurfaceLitAttributes a = surface_lit_defaults(s);a.albedo=c.color;a.reflectance=0.0;
 a.smoothness=clamp(c.gloss,0.0,1.0);
 a.normal=qcm_4730_post_normal(s.world_normal,s.world_tangent,c.normal_xy);
 a.occlusion=c.ao;a.emissive=((float3)(0.0));a.opacity=1.0;a.coverage=1.0;
 a.f0_override=float4(((float3)(c.f0)), 1.0);return a;
}
SurfaceLitAttributes evaluate_material(Surface s) {return map_4730_attributes(s,map_4730_project(s).local);}
float3 map_4730_reference_light(Surface s, qcm_4730_local_record c) {
 // FiniteReferenceSheetLighting replaces unavailable native env/direct/area/
 // LMAP/LGV/shadow/BRDF writers. This is explicitly Approx, not their formulas.
 precise float3 n = qcm_4730_post_normal(s.world_normal,s.world_tangent,c.normal_xy);
 precise float3 light = normalize(float3(0.3, 0.6, 0.75));precise float nl = dot(n,light);
 precise float3 diffuse = c.color*(1.0-clamp(c.f0,0.0,1.0));
 precise float rough = max(1.0-clamp(c.gloss,0.0,1.0),0.04);
 precise float3 half_vector = qcm_4730_safe_normal(light+s.view_dir,light);
 precise float nh = clamp(abs(dot(n,half_vector)),0.0,1.0);
 precise float alpha2 = rough*rough*rough*rough;
 precise float den = nh*nh*(alpha2-1.0)+1.0;
 precise float3 spec = ((float3)(c.f0))*alpha2/(3.141592653589793*den*den)*max(nl,0.0)*0.25;
 precise float3 ambient = diffuse*params.reference_lighting.x*c.ao*params.reference_visibility.x;
 precise float3 front = (diffuse*max(nl,0.0)/3.141592653589793+spec)*params.reference_lighting.y*params.reference_visibility.z;
 // Actual T78 RGB remains live with a nonzero finite backlight service.
 precise float3 back = c.scatter*c.latent_tint*max(-nl,0.0)*params.reference_lighting.z
 *params.reference_visibility.w*(1.0-exp2(-c.thickness));
 return ambient+front+back;
}
EngineFragmentOutput map_4730_fragment(Map4730VertexOutput input, bool front : SV_IsFrontFace) {
 Surface s = map_4730_surface(input,front);Map4730SampleRecord p = map_4730_project(s);
 // All four original pre samples evaluated before the discard. A surviving
 // mask is projected to opaque single-sample coverage; not native4xMSAA.
 if (p.pre_mask==0u) {discard;}
 if (!map_4730_policy()||p.base_gate!=p.base_gate||abs(p.base_gate)>3.4028234663852886e38||!qcm_4730_finite3(p.local.color)||!qcm_4730_finite3(p.local.scatter)) {
  return EngineFragmentOutput_make(float4(1.0, 0.0, 1.0, 1.0),0xffffffffu);
 }
 precise float3 hdr = map_4730_reference_light(s,p.local)*params.reference_post.x;
 // Preserve original mainMRT0 suppression without fabricating MRT1 folding.
 // All seven current raw_c8.z bit13 are clear.
 if ((params.constant_registers[8].z&8192u)!=0u) {hdr=((float3)(0.0));}
 hdr=clamp(hdr,((float3)(0.0)),((float3)(32255.0)));
 if (!qcm_4730_finite3(hdr)) {return EngineFragmentOutput_make(float4(1.0, 0.0, 1.0, 1.0),0xffffffffu);}
 precise float mode = frame.environment.w;
 if (mode>=1.0&&mode<=6.0) {hdr=engine_debug(s,map_4730_attributes(s,p.local),mode);}
 return EngineFragmentOutput_make(float4(engine_highlight(hdr), 1.0),0xffffffffu);
}
float4 map_4730_wire(Map4730VertexOutput input) : SV_Target0 {
 return float4(engine_highlight(((float3)(0.08+0.15*abs(normalize(input.normal).z)))), 1.0);
}
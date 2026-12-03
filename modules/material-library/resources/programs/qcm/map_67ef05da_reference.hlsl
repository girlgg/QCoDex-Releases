// Exact program IO and complete value records.
struct Map67ef05daVertexInput {
 [[vk::location(0)]] float3 position : TEXCOORD0;[[vk::location(3)]] float4 uv01 : TEXCOORD3;
 [[vk::location(9)]] float4 instance0 : TEXCOORD9;[[vk::location(10)]] float4 instance1 : TEXCOORD10;
 [[vk::location(11)]] float4 instance2 : TEXCOORD11;[[vk::location(12)]] float4 instance3 : TEXCOORD12;
 [[vk::location(19)]] float4 raw_q : TEXCOORD19;
};
struct Map67ef05daVertexOutput {
 float4 clip : SV_Position;
 [[vk::location(0)]] sample float3 world : TEXCOORD0;
 [[vk::location(1)]] sample float3 normal : TEXCOORD1;
 [[vk::location(2)]] sample float4 tangent : TEXCOORD2;
 [[vk::location(3)]] sample float2 uv : TEXCOORD3;
};
struct Map67ef05daSampleRecord {qcm_67ef05da_local_record local;qcm_67ef05da_post_record post;uint pre_mask;float base_gate;};
Map67ef05daVertexOutput map_67ef05da_vertex(Map67ef05daVertexInput input);
Surface map_67ef05da_surface(Map67ef05daVertexOutput input, bool front);
bool map_67ef05da_policy();
float map_67ef05da_pre_fetch(float2 uv);
uint map_67ef05da_pre_mask(Surface s);
Map67ef05daSampleRecord Map67ef05daSampleRecord_make(qcm_67ef05da_local_record local, qcm_67ef05da_post_record post, uint pre_mask, float base_gate);
Map67ef05daSampleRecord map_67ef05da_project(Surface s);
SurfaceLitAttributes map_67ef05da_attributes(Surface s, qcm_67ef05da_local_record c, qcm_67ef05da_post_record p);
SurfaceLitAttributes evaluate_material(Surface s);
float3 map_67ef05da_reference_light(Surface s, qcm_67ef05da_local_record c, qcm_67ef05da_post_record p);
EngineFragmentOutput map_67ef05da_fragment(Map67ef05daVertexOutput input, bool front : SV_IsFrontFace);
float4 map_67ef05da_wire(Map67ef05daVertexOutput input) : SV_Target0;
// Own67ef05da mainVS Q48 frame; current preVS C85 UV transform is proven identity.
// MaterialParams/textures/metrics are Fragment-only; no generic vs_main wrapper.
// Own OrdinaryMaterialClassifier finite service leaf: CB3[24].x = 0.
// Low two bits clear choose early classification false; bit4 clear keeps own
// PS67ef ordinary RGB diffuse arm. This is distinct from PS940 bit4 direction.
// NoScreenComposition finite service leaf: CB3[273].xy = (0, 1) kills screen
// composition payload only; preserve actual T78 RGB and local backlight.
// reference_material_frame/light are named authored projection services, not
// byte copies of native CB3. Native writers, lighting and frame equivalence
// remain unknown. These fixed leaves explain the existing reference equations.


Map67ef05daVertexOutput map_67ef05da_vertex(Map67ef05daVertexInput input) {
 uint q = uint(input.raw_q.x)|(uint(input.raw_q.y)<<16u);qcm_67ef05da_q_record qt = qcm_67ef05da_q(q);
 float4x4 instance = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
 float4x4 transform = mul(frame.model, instance);precise float4 world = mul(transform, float4(input.position, 1.0));
 precise float scale = length(engine_column4(transform, 0u).xyz);Map67ef05daVertexOutput o = (Map67ef05daVertexOutput)0;
 o.clip=mul(frame.view_projection, world);o.world=world.xyz;
 // Positive uniform rigid Source poses are gated by Root; no skin/wind.
 // Preserve own axis magnitudes before sample interpolation.
 o.normal=(mul(transform, float4(qt.normal, 0.0))).xyz/scale;
 o.tangent=float4((mul(transform, float4(qt.tangent.xyz, 0.0))).xyz/scale, qt.tangent.w);
 o.uv=input.uv01.xy;return o;
}
Surface map_67ef05da_surface(Map67ef05daVertexOutput input, bool front) {
 float2 source_uv_layers[4] = {input.uv, ((float2)(0.0)), ((float2)(0.0)), ((float2)(0.0))};
    float4 source_normal_transforms[3] = {float4(1.0, 1.0, 0.0, 0.0), float4(1.0, 1.0, 0.0, 0.0), float4(1.0, 1.0, 0.0, 0.0)};
    float4 source_material_values[8] = {(float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0};
    return engine_stage_surface(input.world, input.normal, input.tangent, input.uv, source_uv_layers, source_normal_transforms, source_material_values, ((float4)(1.0)), qcm_67ef05da_safe_normal(frame.camera_exposure.xyz-input.world,float3(0.0, 0.0, 1.0)), front, engine_columns3(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0)), 1.0);
}
bool map_67ef05da_policy() {
 return mat_finite4(params.reference_time)
 &&mat_finite4(params.reference_visibility)
 &&mat_finite4(params.reference_material_frame)
 &&mat_finite4(params.reference_light)
 &&mat_finite4(params.reference_environment)
 &&mat_finite4(params.reference_backlight)
 &&(mat_finite4(params.reference_pre_frame) && all(params.reference_pre_frame.xy >= ((float2)(0.0))) && params.reference_pre_frame.z > 0.0)
 &&all(params.reference_modes==uint4(43040u, 0u, 0u, 0u));
}
float map_67ef05da_pre_fetch(float2 uv) {
 precise float sampled = pre_mask_texture.SampleBias(pre_mask_sampler, engine_physical_uv(uv,engine_texture_metrics.values[3]), 0.0).r;
 return select(frame.light_count.y!=0u, sampled, 1.0);
}
uint map_67ef05da_pre_mask(Surface s) {
 precise float2 uv = qcm_67ef05da_pre_uv(s.uv,params.constant_registers[89],params.reference_time.x);
 precise float2 dx = ddx_fine(uv)*params.reference_pre_frame.x;
 precise float2 dy = ddy_fine(uv)*params.reference_pre_frame.x;
 precise float rho = max(max(length(dx),length(dy))*params.reference_pre_frame.y,params.reference_pre_frame.z);
 uint mask = 0u;
 for(uint i = 0u;i<4u;i++){
  uint packed = params.reference_modes.x>>(4u*i);
  precise float2 offset = float2(float(packed&3u)-1.0, float((packed>>2u)&3u)-1.0);
  precise float value = map_67ef05da_pre_fetch(uv+dx*offset.x+dy*offset.y);
  // Own pre C8 bits21/22 clear => scalar1, distinct from main packed RGB.
  if (qcm_67ef05da_pre_bit(value,rho,1.0,params.reference_pre_frame.w)) {mask=mask|(1u<<i);}
 }
 return mask;
}

Map67ef05daSampleRecord Map67ef05daSampleRecord_make(qcm_67ef05da_local_record local, qcm_67ef05da_post_record post, uint pre_mask, float base_gate) { Map67ef05daSampleRecord result_struct = {local, post, pre_mask, base_gate}; return result_struct; }
Map67ef05daSampleRecord map_67ef05da_project(Surface s) {
 precise float2 uv = qcm_67ef05da_main_uv(s.uv,params.constant_registers[89],params.reference_time.x);
 precise float2 dx = ddx(uv);precise float2 dy = ddy(uv);precise float2 pdx = ddx(s.uv);precise float2 pdy = ddy(s.uv);
 // Own T81 SampleR precedes active gate; selector4->0 main literal COLOR.x1.
 // Current own T81 actual white is admitted separately; no height-weight donor.
 precise float base = sample_base_gate_grad(s.uv,pdx,pdy).r;
 precise float4 color = sample_color_grad(uv,dx,dy);
 precise float4 normal = sample_normal_grad(uv,dx,dy);
 precise float4 scatter = sample_scatter_grad(uv,dx,dy);
 qcm_67ef05da_local_record local = qcm_67ef05da_local(params.constant_registers[85].x,params.constant_registers[86],params.constant_registers[87],
 params.constant_registers[88],params.constant_registers[89],params.constant_registers[93],color,normal,scatter);
 return Map67ef05daSampleRecord_make(local,qcm_67ef05da_post(local,params.constant_registers[8]),map_67ef05da_pre_mask(s),base);
}
SurfaceLitAttributes map_67ef05da_attributes(Surface s, qcm_67ef05da_local_record c, qcm_67ef05da_post_record p) {
 SurfaceLitAttributes a = surface_lit_defaults(s);a.albedo=p.diffuse;a.reflectance=0.0;
 a.smoothness=clamp(c.gloss,0.0,1.0);a.normal=qcm_67ef05da_post_normal(s.world_normal,s.world_tangent,c.normal_xy,s.front_facing);
 a.occlusion=c.ao;a.emissive=((float3)(0.0));a.opacity=1.0;a.coverage=1.0;a.f0_override=float4(p.f0, 1.0);return a;
}
SurfaceLitAttributes evaluate_material(Surface s) {Map67ef05daSampleRecord p = map_67ef05da_project(s);return map_67ef05da_attributes(s,p.local,p.post);}
float3 map_67ef05da_reference_light(Surface s, qcm_67ef05da_local_record c, qcm_67ef05da_post_record p) {
 // FiniteReferenceLighting is a named Approx for unavailable native direct/
 // area/LMAP/LGV/probe/shadow/BRDF writers. Local own split/gloss/AO survive.
 precise float3 n = qcm_67ef05da_post_normal(s.world_normal,s.world_tangent,c.normal_xy,s.front_facing);
 precise float3 light = normalize(float3(0.3, 0.6, 0.75));precise float nl = dot(n,light);
 precise float rough = max(1.0-clamp(c.gloss,0.0,1.0),0.04);
 precise float3 half_vector = qcm_67ef05da_safe_normal(light+s.view_dir,light);
 precise float nh = clamp(abs(dot(n,half_vector)),0.0,1.0);precise float alpha2 = rough*rough*rough*rough;
 precise float den = nh*nh*(alpha2-1.0)+1.0;
 precise float3 spec = p.f0*alpha2/(3.141592653589793*den*den)*max(nl,0.0)*0.25;
 precise float3 ambient = p.diffuse*params.reference_environment.xyz*c.ao*params.reference_visibility.x;
 precise float3 direct = (p.diffuse*max(nl,0.0)/3.141592653589793+spec)*params.reference_light.xyz*params.reference_light.w*params.reference_visibility.z;
 // Own bit16 keeps scaled T78 RGB live in the genuine local MFP carrier.
 // NoScreen disables only screen composition. Finite positive backlight is
 // a private light projection, not an original writer or exact native BRDF.
 precise float3 back = c.scatter*c.latent_tint*max(-nl,0.0)*params.reference_backlight.xyz
 *params.reference_backlight.w*params.reference_visibility.w*(1.0-exp2(-c.thickness));
 precise float3 diffuse_scatter = c.scatter*c.latent_tint*p.diffusion*params.reference_environment.xyz*params.reference_visibility.y;
 return (ambient+direct+back+diffuse_scatter)*params.reference_material_frame.xyz;
}
EngineFragmentOutput map_67ef05da_fragment(Map67ef05daVertexOutput input, bool front : SV_IsFrontFace) {
 Surface s = map_67ef05da_surface(input,front);Map67ef05daSampleRecord p = map_67ef05da_project(s);
 // Four real pre samples before discard. Surviving native 4-bit coverage is
 // projected to one opaque display sample; native depth/MRT/MSAA unknown.
 if (p.pre_mask==0u) {discard;}
 if (!map_67ef05da_policy()||p.base_gate!=1.0||!qcm_67ef05da_finite3(p.local.color)||!qcm_67ef05da_finite3(p.local.scatter)) {
  return EngineFragmentOutput_make(float4(1.0, 0.0, 1.0, 1.0),0xffffffffu);
 }
 precise float3 hdr = map_67ef05da_reference_light(s,p.local,p.post);
 // Actual nine raw C8.word2 bit13 are clear; no MRT1 compositor invented.
 if ((params.constant_registers[8].z&8192u)!=0u) {hdr=((float3)(0.0));}
 hdr=clamp(hdr,((float3)(0.0)),((float3)(32255.0)));
 if (!qcm_67ef05da_finite3(hdr)) {return EngineFragmentOutput_make(float4(1.0, 0.0, 1.0, 1.0),0xffffffffu);}
 precise float mode = frame.environment.w;
 if (mode>=1.0&&mode<=6.0) {hdr=engine_debug(s,map_67ef05da_attributes(s,p.local,p.post),mode);}
 return EngineFragmentOutput_make(float4(engine_highlight(hdr), 1.0),0xffffffffu);
}
float4 map_67ef05da_wire(Map67ef05daVertexOutput input) : SV_Target0 {
 return float4(engine_highlight(((float3)(0.08+0.15*abs(normalize(input.normal).z)))), 1.0);
}
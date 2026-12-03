// Exact program IO and complete value records.
struct Map33f325VertexInput {[[vk::location(0)]] float3 position : TEXCOORD0;[[vk::location(3)]] float4 uv01 : TEXCOORD3;[[vk::location(4)]] float4 argb : TEXCOORD4;[[vk::location(9)]] float4 instance0 : TEXCOORD9;[[vk::location(10)]] float4 instance1 : TEXCOORD10;[[vk::location(11)]] float4 instance2 : TEXCOORD11;[[vk::location(12)]] float4 instance3 : TEXCOORD12;[[vk::location(19)]] float4 raw_q : TEXCOORD19;};
struct Map33f325VertexOutput {float4 clip : SV_Position;[[vk::location(0)]] sample float3 world : TEXCOORD0;[[vk::location(1)]] sample float3 normal : TEXCOORD1;[[vk::location(2)]] sample float4 tangent : TEXCOORD2;[[vk::location(3)]] sample float2 uv : TEXCOORD3;[[vk::location(4)]] sample float4 argb : TEXCOORD4;};
struct Map33f325SampleRecord {qcm_33f325_local_record local;qcm_33f325_post_record post;float base_gate;uint pre_encoded;};
Map33f325VertexOutput map_33f325_vertex(Map33f325VertexInput input);
Surface map_33f325_surface(Map33f325VertexOutput input, bool front);
qcm_33f325_layer_record map_33f325_layer(uint k);
float4 map_33f325_bank(uint index, float2 uv, float2 dx, float2 dy);
float4 map_33f325_role(uint map, uint role, float2 uv, float2 dx, float2 dy);
bool map_33f325_policy();
Map33f325SampleRecord Map33f325SampleRecord_make(qcm_33f325_local_record local, qcm_33f325_post_record post, float base_gate, uint pre_encoded);
Map33f325SampleRecord map_33f325_project(Surface s);
SurfaceLitAttributes map_33f325_attributes(Surface s, qcm_33f325_local_record c, qcm_33f325_post_record p);
SurfaceLitAttributes evaluate_material(Surface s);
float3 map_33f325_reference_light(Surface s, qcm_33f325_local_record c, qcm_33f325_post_record p);
EngineFragmentOutput map_33f325_fragment(Map33f325VertexOutput input, bool front : SV_IsFrontFace);
float4 map_33f325_wire(Map33f325VertexOutput input) : SV_Target0;
// Own mainVSf242. Root supplies genuine Q19 and exact original ARGB at location4.
// Material/textures/metrics stay Fragment-only; no material UB read in vertex.


Map33f325VertexOutput map_33f325_vertex(Map33f325VertexInput input) {
 uint q = uint(input.raw_q.x)|(uint(input.raw_q.y)<<16u);qcm_33f325_q_record qt = qcm_33f325_q(q);
 float4x4 instance = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);float4x4 transform = mul(frame.model, instance);
 precise float4 world = mul(transform, float4(input.position, 1.0));precise float scale = length(engine_column4(transform, 0u).xyz);Map33f325VertexOutput o = (Map33f325VertexOutput)0;
 o.clip=mul(frame.view_projection, world);o.world=world.xyz;o.normal=(mul(transform, float4(qt.normal, 0.0))).xyz/scale;o.tangent=float4((mul(transform, float4(qt.tangent.xyz, 0.0))).xyz/scale, qt.tangent.w);
 o.uv=input.uv01.xy;o.argb=input.argb;return o;
}
Surface map_33f325_surface(Map33f325VertexOutput input, bool front) {float2 source_uv_layers[4] = {input.uv, ((float2)(0.0)), ((float2)(0.0)), ((float2)(0.0))};
    float4 source_normal_transforms[3] = {float4(1.0, 1.0, 0.0, 0.0), float4(1.0, 1.0, 0.0, 0.0), float4(1.0, 1.0, 0.0, 0.0)};
    float4 source_material_values[8] = {(float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0};
    return engine_stage_surface(input.world, input.normal, input.tangent, input.uv, source_uv_layers, source_normal_transforms, source_material_values, input.argb, qcm_33f325_safe_normal(frame.camera_exposure.xyz-input.world,float3(0.0, 0.0, 1.0)), front, engine_columns3(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0)), 1.0);}
qcm_33f325_layer_record map_33f325_layer(uint k) {
 switch (k) {
 case 0u:{return qcm_33f325_layer_record_make(params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],params.constant_registers[88],params.constant_registers[89],params.constant_registers[90],params.constant_registers[91],params.constant_registers[92],params.constant_registers[93],params.constant_registers[95]);}
 case 1u:{return qcm_33f325_layer_record_make(params.constant_registers[96],params.constant_registers[97],params.constant_registers[98],params.constant_registers[99],params.constant_registers[100],params.constant_registers[101],params.constant_registers[102],params.constant_registers[103],params.constant_registers[104],params.constant_registers[106]);}
 default:{return qcm_33f325_layer_record_make(params.constant_registers[107],params.constant_registers[108],params.constant_registers[109],params.constant_registers[110],params.constant_registers[111],params.constant_registers[112],params.constant_registers[113],params.constant_registers[114],params.constant_registers[115],params.constant_registers[117]);}
 }
}
float4 map_33f325_bank(uint index, float2 uv, float2 dx, float2 dy) {
 switch (index) {
 case 0u:{return sample_bank0_grad(uv,dx,dy);}
 case 1u:{return sample_bank1_grad(uv,dx,dy);}
 case 2u:{return sample_bank2_grad(uv,dx,dy);}
 case 3u:{return sample_bank3_grad(uv,dx,dy);}
 case 4u:{return sample_bank4_grad(uv,dx,dy);}
 case 5u:{return sample_bank5_grad(uv,dx,dy);}
 case 6u:{return sample_bank6_grad(uv,dx,dy);}
 case 7u:{return sample_bank7_grad(uv,dx,dy);}
 case 8u:{return sample_bank8_grad(uv,dx,dy);}
 case 9u:{return sample_bank9_grad(uv,dx,dy);}
 case 10u:{return sample_bank10_grad(uv,dx,dy);}
 default:{return ((float4)(1.0));}
 }
}
float4 map_33f325_role(uint map, uint role, float2 uv, float2 dx, float2 dy) {return map_33f325_bank((map>>(role*4u))&15u,uv,dx,dy);}
bool map_33f325_policy() {
 return params.reference_domain.x>=1u&&params.reference_domain.x<=3u
  &&mat_finite4(params.reference_time)
  &&mat_finite4(params.reference_visibility)&&all(params.reference_visibility>=((float4)(0.0)))
  &&mat_finite4(params.reference_light)&&all(params.reference_light>=((float4)(0.0)))
  &&mat_finite4(params.reference_environment)&&all(params.reference_environment>=((float4)(0.0)))
  &&mat_finite4(params.reference_backlight)&&all(params.reference_backlight>=((float4)(0.0)));
}

Map33f325SampleRecord Map33f325SampleRecord_make(qcm_33f325_local_record local, qcm_33f325_post_record post, float base_gate, uint pre_encoded) { Map33f325SampleRecord result_struct = {local, post, base_gate, pre_encoded}; return result_struct; }
Map33f325SampleRecord map_33f325_project(Surface s) {
 precise float2 pdx = ddx(s.uv);precise float2 pdy = ddy(s.uv);precise float base_gate = 0.0;
 qcm_33f325_local_record c = qcm_33f325_local_record_make(((float3)(1.0)),0.035614367574453354,((float2)(0.0)),0.3499999940395355,1.0,((float3)(0.0)),((float3)(0.0)),0.0,((float3)(0.0)),-1.0,0u);
 for(uint k = 0u;k<params.reference_domain.x;k++){
  qcm_33f325_layer_record r = map_33f325_layer(k);uint role_map = params.reference_domain[k+1u];uint selector = (r.r85.x>>4u)&7u;if (selector==4u) {selector=k;}
  precise float lane = 1.0;if (selector<4u) {lane=s.color[selector];}
  // Original3178..3181: T81.R*own ARGB before active guard; true1 too.
  precise float gate = map_33f325_role(role_map,0u,s.uv,pdx,pdy).r*lane;if (k==0u) {base_gate=gate;}
  if ((r.r85.y&8192u)==0u) {continue;}
  precise float2 uv = qcm_33f325_main_uv(s.uv,r,params.reference_time.x);precise float2 dx = ddx(uv);precise float2 dy = ddy(uv);
  precise float2 pre_uv = qcm_33f325_pre_uv(s.uv,r);precise float2 pre_dx = ddx(pre_uv);precise float2 pre_dy = ddy(pre_uv);
  precise float height_sample = 0.0;if ((r.r85.x&2048u)!=0u) {if ((r.r85.y&64u)!=0u) {height_sample=map_33f325_role(role_map,3u,pre_uv,pre_dx,pre_dy).r;}else{height_sample=map_33f325_role(role_map,3u,uv,dx,dy).r;}}
  qcm_33f325_weight_record weighted = qcm_33f325_height(gate,height_sample,r,k==0u);
  // Native base always enters closure; later tiny weights skip all locals.
  if (k!=0u&&weighted.weight<0.003921568859368563) {continue;}
  precise float4 color_tex = ((float4)(1.0));if ((r.r85.x&128u)!=0u) {color_tex=map_33f325_role(role_map,1u,uv,dx,dy);}
  precise float4 normal_tex = map_33f325_role(role_map,2u,uv,dx,dy);precise float4 scatter_tex = ((float4)(0.0));
  if ((r.r85.x&475136u)!=0u) {scatter_tex=map_33f325_role(role_map,4u,uv,dx,dy);}
  qcm_33f325_local_record local = qcm_33f325_local(r,color_tex,normal_tex,scatter_tex);
  c=qcm_33f325_blend(c,local,r,weighted.weight,weighted.edge,k==0u);
 }
 // Own preaa6e/6da is no-texture/no-discard. Its oct-normal record is retained
 // as a diagnostic projection; original pre depth/MRT scheduling is unknown.
 return Map33f325SampleRecord_make(c,qcm_33f325_post(c,params.constant_registers[8]),base_gate,qcm_33f325_pre_normal(s.world_normal,s.front_facing));
}
SurfaceLitAttributes map_33f325_attributes(Surface s, qcm_33f325_local_record c, qcm_33f325_post_record p) {
 SurfaceLitAttributes a = surface_lit_defaults(s);a.albedo=p.diffuse;a.reflectance=0.0;a.smoothness=clamp(c.gloss,0.0,1.0);a.normal=qcm_33f325_post_normal(s.world_normal,s.world_tangent,c.normal_xy,s.front_facing);a.occlusion=c.ao;a.emissive=((float3)(0.0));a.opacity=1.0;a.coverage=1.0;a.f0_override=float4(p.f0, 1.0);return a;
}
SurfaceLitAttributes evaluate_material(Surface s) {Map33f325SampleRecord p = map_33f325_project(s);return map_33f325_attributes(s,p.local,p.post);}
float3 map_33f325_reference_light(Surface s, qcm_33f325_local_record c, qcm_33f325_post_record p) {
 // Explicit finite Approx replaces unavailable native direct/area/LGV/LMAP,
 // atlas/probe/shadow/feedback/screen-light writers; no native BRDF claim.
 precise float3 n = qcm_33f325_post_normal(s.world_normal,s.world_tangent,c.normal_xy,s.front_facing);precise float3 l = normalize(float3(0.3, 0.6, 0.75));precise float nl = dot(n,l);
 precise float3 h = qcm_33f325_safe_normal(l+s.view_dir,l);precise float nh = clamp(abs(dot(n,h)),0.0,1.0);precise float rough = max(1.0-clamp(c.gloss,0.0,1.0),0.04);precise float a2 = rough*rough*rough*rough;precise float den = nh*nh*(a2-1.0)+1.0;
 precise float3 spec = p.f0*a2/(3.141592653589793*den*den)*max(nl,0.0)*0.25;
 precise float3 direct = (p.diffuse*max(nl,0.0)/3.141592653589793+spec)*params.reference_light.xyz*params.reference_light.w*params.reference_visibility.z;
 precise float3 ambient = p.diffuse*params.reference_environment.xyz*c.ao*params.reference_visibility.x;
 // Own live T78 RGB is independent of zero additional F17/F18 fields.
 precise float3 back = c.scatter*c.latent_tint*max(-nl,0.0)*params.reference_backlight.xyz*params.reference_backlight.w*params.reference_visibility.w;
 // height_edge and class_field are retained in the local closure. Their
 // external weather/classification consumers are disabled by named policy.
 return ambient+direct+back;
}
EngineFragmentOutput map_33f325_fragment(Map33f325VertexOutput input, bool front : SV_IsFrontFace) {
 Surface s = map_33f325_surface(input,front);Map33f325SampleRecord p = map_33f325_project(s);
 if (!map_33f325_policy()||!qcm_33f325_finite3(p.local.color)||!qcm_33f325_finite3(p.local.scatter)||!(p.base_gate>=0.0&&p.base_gate<=1.0)||p.pre_encoded>65535u) {return EngineFragmentOutput_make(float4(1.0, 0.0, 1.0, 1.0),0xffffffffu);}
 precise float3 hdr = map_33f325_reference_light(s,p.local,p.post);
 // All actual current prefix.word2 bit13 clear: no invented MRT1 fold.
 if ((params.constant_registers[8].z&8192u)!=0u) {hdr=((float3)(0.0));}hdr=clamp(hdr,((float3)(0.0)),((float3)(32255.0)));
 if (!qcm_33f325_finite3(hdr)) {return EngineFragmentOutput_make(float4(1.0, 0.0, 1.0, 1.0),0xffffffffu);}
 precise float mode = frame.environment.w;if (mode>=1.0&&mode<=6.0) {hdr=engine_debug(s,map_33f325_attributes(s,p.local,p.post),mode);}return EngineFragmentOutput_make(float4(engine_highlight(hdr), 1.0),0xffffffffu);
}
float4 map_33f325_wire(Map33f325VertexOutput input) : SV_Target0 {return float4(engine_highlight(((float3)(0.08+0.15*abs(normalize(input.normal).z)))), 1.0);}
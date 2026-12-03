// Exact program IO and complete value records.
struct World8b49VertexInput {
 [[vk::location(0)]] float3 position : TEXCOORD0;[[vk::location(3)]] float4 uv01 : TEXCOORD3;
 [[vk::location(9)]] float4 instance0 : TEXCOORD9;[[vk::location(10)]] float4 instance1 : TEXCOORD10;
 [[vk::location(11)]] float4 instance2 : TEXCOORD11;[[vk::location(12)]] float4 instance3 : TEXCOORD12;
 [[vk::location(19)]] float4 raw_q : TEXCOORD19;
};
struct World8b49VertexOutput {
 float4 clip : SV_Position;
 [[vk::location(0)]] sample float3 world : TEXCOORD0;
 [[vk::location(1)]] sample float3 normal : TEXCOORD1;
 [[vk::location(2)]] sample float4 tangent : TEXCOORD2;
 [[vk::location(3)]] sample float2 uv : TEXCOORD3;
};
struct World8b49LayerSample {qcm_world8b49_layer_record local;qcm_world8b49_gate_record gate;};
World8b49VertexOutput world8b49_reference_vertex(World8b49VertexInput input);
Surface world8b49_reference_surface(World8b49VertexOutput input, bool front);
bool world8b49_reference_policy();
World8b49LayerSample World8b49LayerSample_make(qcm_world8b49_layer_record local, qcm_world8b49_gate_record gate);
World8b49LayerSample world8b49_reference_layer0(Surface s);
World8b49LayerSample world8b49_reference_layer1(Surface s);
qcm_world8b49_layer_record world8b49_reference_project(Surface s);
SurfaceLitAttributes world8b49_reference_attributes(Surface s, qcm_world8b49_layer_record c);
SurfaceLitAttributes evaluate_material(Surface s);
float3 world8b49_reference_light(Surface s, qcm_world8b49_layer_record c);
EngineFragmentOutput world8b49_reference_fragment(World8b49VertexOutput input, bool front : SV_IsFrontFace);
float4 world8b49_reference_wire(World8b49VertexOutput input) : SV_Target0;
// Own8b49 custom World Q2c vertex. MaterialParams are Fragment only.
// Sample interpolation is retained as a static interface; actual MSAA remains unknown.


World8b49VertexOutput world8b49_reference_vertex(World8b49VertexInput input) {
 uint q = uint(input.raw_q.x)|(uint(input.raw_q.y)<<16u);qcm_world8b49_q_record qt = qcm_world8b49_q(q);
 float4x4 instance = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
 precise float4 world = mul(mul(frame.model, instance), float4(input.position, 1.0));precise float scale = length(engine_column4(frame.model, 0u).xyz);
 World8b49VertexOutput o = (World8b49VertexOutput)0;o.clip=mul(frame.view_projection, world);o.world=world.xyz;
 // No normalize before sample interpolation: retain own85079 magnitude.
 o.normal=(mul(frame.model, float4(qt.normal, 0.0))).xyz/scale;
 o.tangent=float4((mul(frame.model, float4(qt.tangent.xyz, 0.0))).xyz/scale, qt.tangent.w);
 o.uv=input.uv01.xy;return o;
}
Surface world8b49_reference_surface(World8b49VertexOutput input, bool front) {
 float2 source_uv_layers[4] = {input.uv, ((float2)(0.0)), ((float2)(0.0)), ((float2)(0.0))};
    float4 source_normal_transforms[3] = {float4(1.0, 1.0, 0.0, 0.0), float4(1.0, 1.0, 0.0, 0.0), float4(1.0, 1.0, 0.0, 0.0)};
    float4 source_material_values[8] = {(float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0};
    return engine_stage_surface(input.world, input.normal, input.tangent, input.uv, source_uv_layers, source_normal_transforms, source_material_values, ((float4)(1.0)), normalize(frame.camera_exposure.xyz-input.world), front, engine_columns3(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0)), 1.0);
}
bool world8b49_reference_policy() {
 return mat_finite4(params.reference_time_emission)
 &&mat_finite4(params.reference_lmap)
 &&mat_finite4(params.reference_probes)
 &&mat_finite4(params.reference_visibility)&&mat_finite4(params.reference_post);
}

World8b49LayerSample World8b49LayerSample_make(qcm_world8b49_layer_record local, qcm_world8b49_gate_record gate) { World8b49LayerSample result_struct = {local, gate}; return result_struct; }
World8b49LayerSample world8b49_reference_layer0(Surface s) {
 uint4 w = params.l0_words;precise float face = select(s.front_facing, 1.0, -1.0);precise float3 n = s.world_normal*face;precise float3 t = s.world_tangent.xyz*face;precise float3 b = cross(s.world_normal,s.world_tangent.xyz)*s.world_tangent.w*face;
 qcm_world8b49_uv_record uv = qcm_world8b49_uv(s.uv,n,t,b,s.view_dir,w,params.l0_r86,params.l0_r88,params.l0_r89,params.l0_r90,params.l0_r91,params.l0_r95,params.reference_time_emission.x);
 precise float2 dx = ddx(uv.primary);precise float2 dy = ddy(uv.primary);precise float2 hdx = ddx(uv.height);precise float2 hdy = ddy(uv.height);precise float2 pdx = ddx(s.uv);precise float2 pdy = ddy(s.uv);
 // Native base gate/height/mask affects omitted edge carriers only.
 // Its local colour fold is unconditional; no eager texture dependency remains.
 qcm_world8b49_gate_record weight = qcm_world8b49_gate_record_make(1.0,-1.0);
 precise float4 color = ((float4)(0.0));precise float4 normal = ((float4)(0.0));precise float4 emission = ((float4)(0.0));precise float4 grade = ((float4)(1.0));precise float4 medium = ((float4)(0.0));
 if (true) {
  if (qcm_world8b49_bit(w.x,7u)) {color=sample_l0_color_grad(uv.primary,dx,dy);}
  if (qcm_world8b49_bit(w.x,8u)) {normal=sample_l0_normal_grad(uv.primary,dx,dy);}
  if (qcm_world8b49_bit(w.x,9u)) {emission=sample_l0_emission_grad(uv.primary,dx,dy);}
  if (qcm_world8b49_bit(w.x,12u)) {grade=sample_l0_grade_grad(uv.primary,dx,dy);}
  if ((w.x&475136u)!=0u) {medium=sample_l0_medium_grad(uv.primary,dx,dy);}
 }
 qcm_world8b49_layer_record local = qcm_world8b49_local(w,params.l0_r86,params.l0_r87,params.l0_r88,params.l0_r89,params.l0_r90,params.l0_r93,color,normal,emission,grade,medium,weight.edge,params.reference_time_emission.yz);
 return World8b49LayerSample_make(local,weight);
}
World8b49LayerSample world8b49_reference_layer1(Surface s) {
 uint4 w = params.l1_words;precise float face = select(s.front_facing, 1.0, -1.0);precise float3 n = s.world_normal*face;precise float3 t = s.world_tangent.xyz*face;precise float3 b = cross(s.world_normal,s.world_tangent.xyz)*s.world_tangent.w*face;
 qcm_world8b49_uv_record uv = qcm_world8b49_uv(s.uv,n,t,b,s.view_dir,w,params.l1_r86,params.l1_r88,params.l1_r89,params.l1_r90,params.l1_r91,params.l1_r95,params.reference_time_emission.x);
 precise float2 dx = ddx(uv.primary);precise float2 dy = ddy(uv.primary);precise float2 hdx = ddx(uv.height);precise float2 hdy = ddy(uv.height);precise float2 pdx = ddx(s.uv);precise float2 pdy = ddy(s.uv);
 // Original T81 raw primary UV occurs before activation. No transformed donor UV.
 precise float gate = sample_l1_gate_grad(s.uv,pdx,pdy).r;precise float height = 0.0;precise float mask = 1.0;
 if (qcm_world8b49_bit(w.x,11u)) {height=sample_l1_height_grad(uv.height,hdx,hdy).r;}
 if (qcm_world8b49_bit(w.x,10u)) {mask=sample_l1_mask_grad(uv.primary,dx,dy).r;}
 qcm_world8b49_gate_record weight = qcm_world8b49_gate(false,gate,height,mask,dot(n,s.view_dir),w,params.l1_r86,params.l1_r90,params.l1_r91);
 precise float4 color = ((float4)(0.0));precise float4 normal = ((float4)(0.0));precise float4 emission = ((float4)(0.0));precise float4 grade = ((float4)(1.0));precise float4 medium = ((float4)(0.0));
 if (weight.weight>=0.003921568859368563) {
  if (qcm_world8b49_bit(w.x,7u)) {color=sample_l1_color_grad(uv.primary,dx,dy);}
  if (qcm_world8b49_bit(w.x,8u)) {normal=sample_l1_normal_grad(uv.primary,dx,dy);}
  if (qcm_world8b49_bit(w.x,9u)) {emission=sample_l1_emission_grad(uv.primary,dx,dy);}
  if (qcm_world8b49_bit(w.x,12u)) {grade=sample_l1_grade_grad(uv.primary,dx,dy);}
  if ((w.x&475136u)!=0u) {medium=sample_l1_medium_grad(uv.primary,dx,dy);}
 }
 qcm_world8b49_layer_record local = qcm_world8b49_local(w,params.l1_r86,params.l1_r87,params.l1_r88,params.l1_r89,params.l1_r90,params.l1_r93,color,normal,emission,grade,medium,weight.edge,params.reference_time_emission.yz);
 return World8b49LayerSample_make(local,weight);
}
qcm_world8b49_layer_record world8b49_reference_project(Surface s) {
 World8b49LayerSample base = world8b49_reference_layer0(s);qcm_world8b49_layer_record c = base.local;
 if ((params.l1_words.x|params.l1_words.y)!=0u) {
  World8b49LayerSample later = world8b49_reference_layer1(s);
  if (later.gate.weight>=0.003921568859368563) {c=qcm_world8b49_blend(c,later.local,later.gate.weight,params.l1_words);}
 }
 c.valid=c.valid&&world8b49_reference_policy()&&qcm_world8b49_finite3(s.world_position)&&qcm_world8b49_finite3(s.world_normal)&&qcm_world8b49_finite4(s.world_tangent)&&all(s.uv==s.uv)&&qcm_world8b49_finite3(s.view_dir);
 return c;
}
SurfaceLitAttributes world8b49_reference_attributes(Surface s, qcm_world8b49_layer_record c) {
 qcm_world8b49_split_record split = qcm_world8b49_split(c);SurfaceLitAttributes a = surface_lit_defaults(s);a.albedo=split.diffuse;a.reflectance=0.0;a.smoothness=clamp(c.gloss,0.0,1.0);a.normal=qcm_world8b49_normal(s,c,params.prefix_words);a.occlusion=c.ao;a.emissive=c.emission;a.opacity=qcm_world8b49_coverage(c,params.prefix_words);a.coverage=a.opacity;a.f0_override=float4(split.f0, 1.0);return a;
}
// Required ordinary model hook is own material data only. Custom fragment
// below uses its explicitly named finite lighting service, not00874 material math.
SurfaceLitAttributes evaluate_material(Surface s) {return world8b49_reference_attributes(s,world8b49_reference_project(s));}
// ReferenceHeadlightGGX + finite ambient replaces unknown native LMAP/probes,
// light records/area integration/BRDF LUT. This is an explicit Approx service.
float3 world8b49_reference_light(Surface s, qcm_world8b49_layer_record c) {
 qcm_world8b49_split_record split = qcm_world8b49_split(c);precise float3 n = qcm_world8b49_normal(s,c,params.prefix_words);precise float3 v = s.view_dir;precise float nv = clamp(dot(n,v),0.0,1.0);precise float rough = max(1.0-clamp(c.gloss,0.0,1.0),0.04);precise float a2 = rough*rough*rough*rough;precise float den = nv*nv*(a2-1.0)+1.0;precise float d = a2/(PI*den*den);precise float3 schlick = split.f0+(((float3)(1.0))-split.f0)*pow(1.0-nv,5.0);precise float3 spec = schlick*d*nv*0.25;
 precise float3 ambient = split.diffuse*params.reference_lmap.rgb*c.ao*params.reference_visibility.x;
 // Medium carriers remain live and finite. NoNativeProbe contribution0
 // replaces external lighting only, never original gate/local T78 reads.
 precise float3 external_medium = (c.scatter+c.tint*c.thin+((float3)(c.anisotropy*c.thin_shape)))*params.reference_probes.rgb;
 return ambient+(split.diffuse*nv/PI+spec)*params.reference_visibility.y+c.emission+external_medium;
}
EngineFragmentOutput world8b49_reference_fragment(World8b49VertexOutput input, bool front : SV_IsFrontFace) {
 Surface s = world8b49_reference_surface(input,front);qcm_world8b49_layer_record c = world8b49_reference_project(s);
 if (!qcm_world8b49_carrier_finite(c)) {return EngineFragmentOutput_make(float4(1.0, 0.0, 1.0, 1.0),0xffffffffu);}
 precise float3 hdr = world8b49_reference_light(s,c)*params.reference_post.x;
 if (qcm_world8b49_bit(params.prefix_words.z,13u)) {hdr=((float3)(0.0));}
 if (!qcm_world8b49_finite3(hdr)) {return EngineFragmentOutput_make(float4(1.0, 0.0, 1.0, 1.0),0xffffffffu);}
 // Native alpha has no discard. Coverage retained separately as own carrier;
 // opaque singleHDR alpha1 and highlight are named finite compositor policies.
 return EngineFragmentOutput_make(float4(engine_highlight(hdr), 1.0),0xffffffffu);
}
float4 world8b49_reference_wire(World8b49VertexOutput input) : SV_Target0 {return float4(engine_highlight(((float3)(0.08+0.15*abs(normalize(input.normal).z)))), 1.0);}
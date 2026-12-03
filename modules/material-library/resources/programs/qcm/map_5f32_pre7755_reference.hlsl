// Exact custom IO and forward declarations.
struct fivef32_pre7755_vertex_input {
 [[vk::location(0)]] float3 position : TEXCOORD0;[[vk::location(3)]] float4 texcoords : TEXCOORD3;[[vk::location(4)]] float4 color : TEXCOORD4;
 [[vk::location(9)]] float4 instance0 : TEXCOORD9;[[vk::location(10)]] float4 instance1 : TEXCOORD10;[[vk::location(11)]] float4 instance2 : TEXCOORD11;[[vk::location(12)]] float4 instance3 : TEXCOORD12;
 [[vk::location(16)]] float4 secondary_frame : TEXCOORD16;[[vk::location(19)]] float4 raw_q : TEXCOORD19;
};
struct fivef32_pre7755_vertex_output {
 float4 clip_position : SV_Position;
 [[vk::location(0)]] sample float3 world_position : TEXCOORD0;
 [[vk::location(1)]] sample float3 world_normal : TEXCOORD1;
 [[vk::location(2)]] sample float4 world_tangent : TEXCOORD2;
 [[vk::location(3)]] sample float4 texcoords : TEXCOORD3;
 [[vk::location(4)]] sample float4 color : TEXCOORD4;
 [[vk::location(5)]] sample float4 secondary_frame : TEXCOORD5;
 [[vk::location(6)]] nointerpolation float3 axis_x : TEXCOORD6;[[vk::location(7)]] nointerpolation float3 axis_y : TEXCOORD7;[[vk::location(8)]] nointerpolation float4 axis_z : TEXCOORD8;
};
fivef32_pre7755_vertex_output fivef32_pre7755_vertex(fivef32_pre7755_vertex_input input);
Surface fivef32_pre7755_surface(fivef32_pre7755_vertex_output input, bool front_facing);
bool fivef32_pre7755_reference_inputs();
qcm_5f32_layer_state fivef32_pre7755_local(Surface s);
float3 fivef32_pre7755_normal(Surface s, qcm_5f32_layer_state c);
SurfaceLitAttributes evaluate_material(Surface s);
float3 fivef32_pre7755_lighting(Surface s, qcm_5f32_layer_state c);
EngineFragmentOutput fivef32_pre7755_fragment_body(fivef32_pre7755_vertex_output input, bool front_facing);
EngineFragmentOutput fivef32_pre7755_wireframe(fivef32_pre7755_vertex_output input, bool front_facing : SV_IsFrontFace);
EngineFragmentOutput fivef32_pre7755_fragment(fivef32_pre7755_vertex_output input, bool front_facing : SV_IsFrontFace);
// Own main5f32/d2f56 + pre7755/EFD971. Independent opaque paired-state
// reference, no borrowed alpha/precoverage. All material inputs remain own.


fivef32_pre7755_vertex_output fivef32_pre7755_vertex(fivef32_pre7755_vertex_input input) {
    // raw_q.x/y are the exact u16 halves supplied by own +48 Source gate.
    // The additional channel is consumed here; no inference from validator.
    uint packed = uint(input.raw_q.x) | (uint(input.raw_q.y) << 16u);
    precise float a = float(packed & 1023u) * qcm_5f32_pre7755_bits(0x3ab53240u) - qcm_5f32_pre7755_bits(0x3f3504f3u);
    precise float b = float((packed >> 10u) & 1023u) * qcm_5f32_pre7755_bits(0x3ab53240u) - qcm_5f32_pre7755_bits(0x3f3504f3u);
    precise float c = float((packed >> 20u) & 511u) * qcm_5f32_pre7755_bits(0x3b355fa3u) - qcm_5f32_pre7755_bits(0x3f3504f3u);
    precise float d = sqrt(1.0 - qcm_5f32_pre7755_sat(a * a + b * b + c * c));
    precise float4 quaternion = float4(d, a, b, c);
    switch ((packed >> 30u)) {
        case 1u: { quaternion = float4(a, d, b, c);  break; }
        case 2u: { quaternion = float4(a, b, d, c);  break; }
        case 3u: { quaternion = float4(a, b, c, d);  break; }
        default: { break; }
    }
    precise float w = quaternion.x; precise float x = quaternion.y; precise float y = quaternion.z; precise float z = quaternion.w;
    precise float3 source_normal = float3(2.0 * (z * x + y * w), 2.0 * x * y - 2.0 * z * w, 1.0 - 2.0 * w * w - 2.0 * x * x);
    precise float3 source_tangent = float3(1.0 - 2.0 * x * x - 2.0 * y * y, 2.0 * (z * y + x * w), 2.0 * y * w - 2.0 * z * x);
    float4x4 instance = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    float4x4 model = mul(frame.model, instance);
    // All placements, not just the first, must have the positive finite,
    // uniform orthogonal Source contract before this entry can be selected.
    precise float4 world = mul(model, float4(input.position, 1.0));
    fivef32_pre7755_vertex_output result = (fivef32_pre7755_vertex_output)0;
    result.clip_position = mul(frame.view_projection, world);
    result.world_position = world.xyz;
    result.world_normal = normalize((mul(model, float4(source_normal, 0.0))).xyz);
    result.world_tangent = float4(normalize((mul(model, float4(source_tangent, 0.0))).xyz), select((packed & 0x20000000u) != 0u, -1.0, 1.0));
    result.texcoords = input.texcoords;
    result.secondary_frame = input.secondary_frame;
    result.color = float4(1.0, select((params.constant_registers[8].z & 0x400000u) != 0u, 1.0, input.color.y), input.color.zw);
    result.axis_x = normalize(engine_column4(model, 0u).xyz);
    result.axis_y = normalize(engine_column4(model, 1u).xyz);
    result.axis_z = float4(normalize(engine_column4(model, 2u).xyz), length(input.instance0.xyz));
    return result;
}
Surface fivef32_pre7755_surface(fivef32_pre7755_vertex_output input, bool front_facing) {
 float2 source_uv_layers[4] = {input.texcoords.xy, input.texcoords.zw, ((float2)(0.0)), ((float2)(0.0))};
    float4 source_normal_transforms[3] = {input.secondary_frame, ((float4)(0.0)), ((float4)(0.0))};
    float4 source_material_values[8] = {(float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0};
    return engine_stage_surface(input.world_position, normalize(input.world_normal), input.world_tangent, input.texcoords.xy, source_uv_layers, source_normal_transforms, source_material_values, input.color, normalize(frame.camera_exposure.xyz-input.world_position), front_facing, engine_columns3(input.axis_x, input.axis_y, input.axis_z.xyz), input.axis_z.w);
}
bool fivef32_pre7755_reference_inputs() {
 return params.clock==0.0&&params.reference_weather==0u&&params.reference_screen==0u&&params.reference_ordinary==0u&&params.reference_frame==1u
 &&params.reference_media==0u&&params.reference_overlay==0u&&params.reference_glint==0u&&params.reference_sampler==1u&&params.reference_lighting==1u
 &&all(params.reference_lut==float4(1.0, 0.0, 1.0, 0.0))&&params.reference_normal_cone==0.0&&params.reference_projection==1u;
}
qcm_5f32_layer_state fivef32_pre7755_local(Surface s) {
 // Native frame fade is an external SSA cut; this program retains its named
 // no-frame preview endpoint instead of claiming a recovered native value.
 return qcm_5f32_layer_run(s,fivef32_pre7755_reference_inputs(),params.reference_dynamic_fade);
}
float3 fivef32_pre7755_normal(Surface s, qcm_5f32_layer_state c) {
 precise float3 geometric = s.world_normal;if ((params.constant_registers[8].y&4096u)==0u&&!s.front_facing) {geometric=-geometric;}
 precise float3 tangent = normalize(s.world_tangent.xyz);precise float3 bitangent = cross(s.world_normal,tangent)*s.world_tangent.w;
 precise float z = 1.0-qcm_5f32_pre7755_bits(0x3f19999au)*dot(c.xy,c.xy);
 return normalize(tangent*c.xy.x+bitangent*c.xy.y+geometric*z);
}
SurfaceLitAttributes evaluate_material(Surface s) {
 qcm_5f32_layer_state c = fivef32_pre7755_local(s);precise float3 n = fivef32_pre7755_normal(s,c);
 qcm_5f32_pre7755_post_record p = qcm_5f32_pre7755_post(c,params.constant_registers[8],params.reference_lut,params.reference_normal_cone);
 return SurfaceLitAttributes_make(c.rgb,c.s,c.g,n,true,c.ao,c.emission,c.opacity,((float3)(0.0)),1.0,p.transport,((float3)(0.0)),((float3)(0.0)),float4(c.mfp, c.thickness),float4(p.f0, 1.0),SurfaceLitSide_make(c.side_rgb,c.shape,c.amount,c.presence,c.retro,true));
}
float3 fivef32_pre7755_lighting(Surface s, qcm_5f32_layer_state c) {
 precise float3 n = fivef32_pre7755_normal(s,c);precise float3 v = s.view_dir;precise float nv_raw = dot(n,v);precise float nv = qcm_5f32_pre7755_sat(nv_raw);
 qcm_5f32_pre7755_post_record p = qcm_5f32_pre7755_post(c,params.constant_registers[8],params.reference_lut,params.reference_normal_cone);
 qcm_5f32_pre7755_split_record split = qcm_5f32_pre7755_split_record_make(((float3)(0.0)),((float3)(0.0)));
 if (frame.environment.y>0.0) {
  precise float3 ambient = sh_irradiance(n)*frame.environment.y;
  precise float3 front = sh_irradiance(n)*frame.environment.y;precise float3 back = sh_irradiance(-n)*frame.environment.y;
  precise float3 reflected = reflect(-v,n);precise float level = p.roughness*frame.environment.z;
  precise float3 reflected_ambient = environment_specular.SampleLevel(environment_sampler, latlong(reflected), level).rgb*frame.environment.y;
  split=qcm_5f32_pre7755_environment(p,c,nv,reflected_ambient,front,back,params.reference_lut);
 }
 for(uint index = 0u;index<frame.light_count.x;index++){
  LightGpu light = lights[index];precise float3 l = normalize(light.source.xyz);precise float distance = 1.0;precise float radius = 0.0;
  if (light.source.w>0.5) {precise float3 delta = light.source.xyz-s.world_position;distance=max(length(delta),0.000001);l=delta/distance;radius=max(max(length(light.axis_u.xyz),length(light.axis_v.xyz)),0.000001);}
  precise float3 halfway = l+v;precise float3 h = n;if (dot(halfway,halfway)>0.0) {h=normalize(halfway);}
  precise float nl = dot(n,l);precise float nh = dot(n,h);precise float vh = dot(v,h);qcm_5f32_pre7755_split_record contribution = (qcm_5f32_pre7755_split_record)0;
  if (light.source.w>0.5) {contribution=qcm_5f32_pre7755_area(p,c,nv_raw,nl,nh,vh,radius,distance,light.radiance.rgb);}
  else{contribution=qcm_5f32_pre7755_direct(p,c,nv_raw,nl,nh,vh,light.radiance.rgb);}
  split.diffuse+=contribution.diffuse;split.specular+=contribution.specular;
 }
 return qcm_5f32_pre7755_projection(p.cd,split);
}
EngineFragmentOutput fivef32_pre7755_fragment_body(fivef32_pre7755_vertex_output input, bool front_facing) {
 Surface s = fivef32_pre7755_surface(input,front_facing);qcm_5f32_layer_state c = fivef32_pre7755_local(s);
 if (!c.valid) {return EngineFragmentOutput_make(float4(engine_highlight(float3(1.0, 0.0, 1.0)), 1.0),0xffffffffu);}
 precise float3 color = fivef32_pre7755_lighting(s,c);if (!qcm_5f32_pre7755_finite3(color)) {return EngineFragmentOutput_make(float4(1.0, 0.0, 1.0, 1.0),0xffffffffu);}
 precise float mode = frame.environment.w;
 return EngineFragmentOutput_make(float4(engine_highlight(select(mode>=1.0&&mode<=6.0, engine_debug(s,evaluate_material(s),mode), color)), 1.0),0xffffffffu);
}
EngineFragmentOutput fivef32_pre7755_wireframe(fivef32_pre7755_vertex_output input, bool front_facing : SV_IsFrontFace) {
 return fivef32_pre7755_fragment_body(input,front_facing);
}
EngineFragmentOutput fivef32_pre7755_fragment(fivef32_pre7755_vertex_output input, bool front_facing : SV_IsFrontFace) {return fivef32_pre7755_fragment_body(input,front_facing);}
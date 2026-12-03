// Exact program IO and complete value records.
struct Qcm4d09VertexInput {
    [[vk::location(0)]] float3 position : TEXCOORD0;
    [[vk::location(3)]] float4 primary : TEXCOORD3;
    [[vk::location(9)]] float4 instance0 : TEXCOORD9;
    [[vk::location(10)]] float4 instance1 : TEXCOORD10;
    [[vk::location(11)]] float4 instance2 : TEXCOORD11;
    [[vk::location(12)]] float4 instance3 : TEXCOORD12;
    [[vk::location(19)]] float4 raw_q : TEXCOORD19;
};
struct Qcm4d09VertexOutput {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 world_position : TEXCOORD0;
    [[vk::location(1)]] float3 raw_normal : TEXCOORD1;
    [[vk::location(2)]] float4 raw_tangent : TEXCOORD2;
    [[vk::location(3)]] float2 primary_uv : TEXCOORD3;
    [[vk::location(4)]] float2 pre_uv : TEXCOORD4;
    [[vk::location(5)]] nointerpolation float3 axis0 : TEXCOORD5;
    [[vk::location(6)]] nointerpolation float3 axis1 : TEXCOORD6;
    [[vk::location(7)]] nointerpolation float4 axis2_scale : TEXCOORD7;
};
Qcm4d09VertexOutput map_4d09_vertex(Qcm4d09VertexInput input);
Surface qcm4d09_surface(Qcm4d09VertexOutput input, bool front);
SurfaceLitAttributes qcm4d09_attributes(qcm_4d09_local_record a, qcm_4d09_post_record p);
SurfaceLitAttributes evaluate_material(Surface s);
uint evaluate_coverage(Surface s);
EngineFragmentOutput map_4d09_fragment(Qcm4d09VertexOutput input, bool front : SV_IsFrontFace);
EngineFragmentOutput map_4d09_wire(Qcm4d09VertexOutput input, bool front : SV_IsFrontFace);
// Explicit own static Source stages. Geometry provenance is a provider gate,
// not inferable from a material's name, capture ID or shader hash alone.


Qcm4d09VertexOutput map_4d09_vertex(Qcm4d09VertexInput input) {
    qcm_4d09_frame_record source = qcm_4d09_raw_frame(input.raw_q);
    float4x4 instance = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    float4x4 posed = mul(frame.model, instance);
    precise float scale = length(engine_column4(posed, 0u).xyz);
    float3x3 rotation = engine_columns3(engine_column4(posed, 0u).xyz/scale, engine_column4(posed, 1u).xyz/scale, engine_column4(posed, 2u).xyz/scale);
    precise float4 world = mul(posed, float4(input.position, 1.0));
    Qcm4d09VertexOutput output = (Qcm4d09VertexOutput)0;
    output.position=mul(frame.view_projection, world);
    output.world_position=world.xyz;
    output.raw_normal=mul(rotation, source.n);
    output.raw_tangent=float4(mul(rotation, source.t), source.sign);
    output.primary_uv=input.primary.xy;
    output.pre_uv=qcm_4d09_pre_uv(input.primary.xy);
    output.axis0=engine_column3(rotation, 0u); output.axis1=engine_column3(rotation, 1u);
    output.axis2_scale=float4(engine_column3(rotation, 2u), length(engine_column4(instance, 0u).xyz));
    return output;
}
Surface qcm4d09_surface(Qcm4d09VertexOutput input, bool front) {
    // COLOR.yzw and native secondary outputs were read in the original VS,
    // but not consumed by exact count1/selector4/clear21 domain. Only the live
    // original COLOR.x=1 is represented here. This is not full COLOR=1111.
    float2 source_uv_layers[4] = {input.primary_uv, input.pre_uv, ((float2)(0.0)), ((float2)(0.0))};
    float4 source_normal_transforms[3] = {(float4)0, (float4)0, (float4)0};
    float4 source_material_values[8] = {(float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0};
    return engine_stage_surface(input.world_position, input.raw_normal, input.raw_tangent, input.primary_uv, source_uv_layers, source_normal_transforms, source_material_values, float4(1.0, 0.0, 0.0, 0.0), qcm_4d09_unit(frame.camera_exposure.xyz-input.world_position,float3(0.0, 0.0, 1.0)), front, engine_columns3(input.axis0, input.axis1, input.axis2_scale.xyz), input.axis2_scale.w);
}
SurfaceLitAttributes qcm4d09_attributes(qcm_4d09_local_record a, qcm_4d09_post_record p) {
    // Numeric debug projection only. Lighting calls the own D/S mapper below.
    return SurfaceLitAttributes_make(a.rgb,a.s,a.g,p.normal,true,a.ao,((float3)(0.0)),1.0,
        ((float3)(0.0)),1.0,p.transport,((float3)(0.0)),p.transport,
        float4(a.mfp, 1.0),float4(p.f0, 1.0),SurfaceLitSide_make(a.side_rgb,0.0,0.0,0.0,0.0,true));
}
SurfaceLitAttributes evaluate_material(Surface s) {
    precise float2 uv = qcm_4d09_main_uv(s.uv);
    qcm_4d09_local_record a = qcm_4d09_local(uv,ddx(uv),ddy(uv));
    return qcm4d09_attributes(a,qcm_4d09_post(s,a));
}
uint evaluate_coverage(Surface s) {
    precise float2 uv = s.uv_layers[1];
    return qcm_4d09_coverage_mask(uv,ddx(uv)*params.coverage_controls.x,ddy(uv)*params.coverage_controls.x);
}
EngineFragmentOutput map_4d09_fragment(Qcm4d09VertexOutput input, bool front : SV_IsFrontFace) {
    Surface s = qcm4d09_surface(input,front);
    precise float2 uv = qcm_4d09_main_uv(input.primary_uv);
    // Derivatives before discard/control flow. Material texture branches use
    // explicit gradients so raw material control bits need not be uniform.
    precise float2 dx = ddx(uv); precise float2 dy = ddy(uv);
    precise float2 pdx = ddx(input.pre_uv)*params.coverage_controls.x;
    precise float2 pdy = ddy(input.pre_uv)*params.coverage_controls.x;
    qcm_4d09_local_record a = qcm_4d09_local(uv,dx,dy);
    qcm_4d09_post_record p = qcm_4d09_post(s,a);
    uint mask = qcm_4d09_coverage_mask(input.pre_uv,pdx,pdy);
    if (mask==0u) { discard; }
    precise float3 color = qcm_4d09_lighting(s,a,p);
    if (frame.environment.w>=1.0 && frame.environment.w<=6.0) {
        color=engine_debug(s,qcm4d09_attributes(a,p),frame.environment.w);
    }
    return EngineFragmentOutput_make(float4(engine_highlight(color), 1.0),mask);
}
EngineFragmentOutput map_4d09_wire(Qcm4d09VertexOutput input, bool front : SV_IsFrontFace) {
    precise float2 dx = ddx(input.pre_uv)*params.coverage_controls.x;
    precise float2 dy = ddy(input.pre_uv)*params.coverage_controls.x;
    uint mask = qcm_4d09_coverage_mask(input.pre_uv,dx,dy);
    if (mask==0u) { discard; }
    return EngineFragmentOutput_make(float4(engine_highlight(((float3)(0.16))), 1.0),mask);
}
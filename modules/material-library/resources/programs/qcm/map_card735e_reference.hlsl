// Exact program IO and complete value records.
struct Card735eVertexInput {
    [[vk::location(0)]] float3 position : TEXCOORD0;
    [[vk::location(9)]] float4 instance0 : TEXCOORD9;
    [[vk::location(10)]] float4 instance1 : TEXCOORD10;
    [[vk::location(11)]] float4 instance2 : TEXCOORD11;
    [[vk::location(12)]] float4 instance3 : TEXCOORD12;
    [[vk::location(19)]] float4 card_source0 : TEXCOORD19;
    [[vk::location(20)]] float4 card_source1 : TEXCOORD20;
    [[vk::location(21)]] float4 card_source2 : TEXCOORD21;
};
struct Card735eVertexOutput {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 world_position : TEXCOORD0;
    [[vk::location(1)]] sample float2 main_uv : TEXCOORD1;
    [[vk::location(2)]] sample float3 raw_geom_n : TEXCOORD2;
    [[vk::location(3)]] float depth : TEXCOORD3;
    [[vk::location(4)]] float2 coverage_uv : TEXCOORD4;
    [[vk::location(5)]] nointerpolation float3 basis0 : TEXCOORD5;
    [[vk::location(6)]] nointerpolation float3 basis1 : TEXCOORD6;
    [[vk::location(7)]] nointerpolation float3 basis2 : TEXCOORD7;
    [[vk::location(8)]] nointerpolation float3 tile_valid : TEXCOORD8;
};
Card735eVertexOutput Card735eVertexOutput_make(float4 position, float3 world_position, float2 main_uv, float3 raw_geom_n, float depth, float2 coverage_uv, float3 basis0, float3 basis1, float3 basis2, float3 tile_valid);
Card735eVertexOutput card735e_invalid_vertex();
Card735eVertexOutput card735e_vertex(Card735eVertexInput input);
Surface card735e_surface(Card735eVertexOutput input, bool front, float delta);
SurfaceLitAttributes evaluate_material(Surface s);
uint evaluate_coverage(Surface s);
EngineFragmentOutput card735e_fragment(Card735eVertexOutput input, bool front : SV_IsFrontFace);
float4 card735e_wire(Card735eVertexOutput input) : SV_Target0;
uint2 map_card735e_reference_texture_dimensions(Texture2D<float4> image,uint mip) { uint w,h,levels; image.GetDimensions(mip,w,h,levels); return uint2(w,h); }
// Own735e singleCARD reference pipeline. No native CB2 writer is invented.
// Source provider publishes +5c CARD controls, +60 halfUV centre and +48 rawQ.
// Positions retain native source units; scene affine A and frame normalization
// are separate, both strictly finite positive uniform orthogonal host domains.


Card735eVertexOutput Card735eVertexOutput_make(float4 position, float3 world_position, float2 main_uv, float3 raw_geom_n, float depth, float2 coverage_uv, float3 basis0, float3 basis1, float3 basis2, float3 tile_valid) { Card735eVertexOutput result_struct = {position, world_position, main_uv, raw_geom_n, depth, coverage_uv, basis0, basis1, basis2, tile_valid}; return result_struct; }

Card735eVertexOutput card735e_invalid_vertex() {
    // Invalid projection never synthesizes ordinaryUV or a normal. Provider
    // must reject scale0/invalid raw source first; dynamic pole becomes no draw.
    return Card735eVertexOutput_make(float4(2.0, 2.0, 2.0, 1.0),((float3)(0.0)),
        ((float2)(0.0)),((float3)(0.0)),0.0,((float2)(0.0)),((float3)(0.0)),
        ((float3)(0.0)),((float3)(0.0)),((float3)(0.0)));
}
Card735eVertexOutput card735e_vertex(Card735eVertexInput input) {
    if (!qcm_card735e_policies() || !qcm_card735e_finite3(input.position)
        || !qcm_card735e_finite4(input.card_source0) || !qcm_card735e_finite4(input.card_source1)
        || !qcm_card735e_finite4(input.card_source2)) {return card735e_invalid_vertex();}
    precise float corner = input.card_source0.x;precise float nibble = input.card_source0.y;
    if (corner<0.0 || corner>15.0 || floor(corner)!=corner || nibble<=0.0 || nibble>15.0
        || floor(nibble)!=nibble || any(input.card_source1.xyz<((float3)(-128.0))) || any(input.card_source1.xyz>((float3)(127.0)))
        || any(floor(input.card_source1.xyz)!=input.card_source1.xyz)
        || any(input.card_source2.xy<((float2)(0.0))) || any(input.card_source2.xy>((float2)(65535.0)))
        || any(floor(input.card_source2.xy)!=input.card_source2.xy)
        || input.card_source1.w!=0.0 || any(input.card_source2.zw!=((float2)(0.0)))) {return card735e_invalid_vertex();}
    qcm_Card735eBasis a = qcm_Card735eBasis_make(input.instance0.xyz,input.instance1.xyz,input.instance2.xyz);
    precise float a_scale = length(a.c0);precise float frame_scale = length(engine_column4(frame.model, 0u).xyz);
    if (!(a_scale>0.0) || !(frame_scale>0.0) || !qcm_card735e_finite4(input.instance3)
        || !qcm_card735e_finite3(a.c0)||!qcm_card735e_finite3(a.c1)||!qcm_card735e_finite3(a.c2)) {
        return card735e_invalid_vertex();
    }
    qcm_Card735eBasis card = qcm_card735e_card_basis(input.card_source1.xyz);
    precise float nibble_scale = (nibble*asfloat(0x3d888889u))*3.0;
    qcm_Card735eBasis b = qcm_Card735eBasis_make(qcm_card735e_apply(a,card.c0*nibble_scale),
        qcm_card735e_apply(a,card.c1*nibble_scale),qcm_card735e_apply(a,card.c2*nibble_scale));
    precise float3 local_centre = float3(input.position.x-input.card_source0.z, input.position.y, input.position.z-input.card_source0.w);
    precise float3 centre = qcm_card735e_apply(a,local_centre)+input.instance3.xyz;
    precise float3 source_eye = engine_source_position(frame.camera_exposure.xyz);
    precise float4 c61 = asfloat(params.c61);precise float4 c62 = asfloat(params.c62);
    qcm_Card735eSelection selection = qcm_card735e_select(b,source_eye-centre,c62.xyz);
    if (!selection.valid || !qcm_card735e_finite3(source_eye)) {return card735e_invalid_vertex();}
    // Exact original own integer mip0 address L808..848: row X+Y*C61.w.
    uint2 table_size = map_card735e_reference_texture_dimensions(card_t49_texture, 0);
    if (table_size.x<16u || table_size.y<uint(c61.w*c61.w)
        || any(engine_texture_metrics.values[5].xy!=((float2)(1.0)))) {return card735e_invalid_vertex();}
    int row = int(selection.tile.x+selection.tile.y*c61.w);
    precise float4 table = card_t49_texture.Load(int3(int2(int(corner), row), 0));
    if (!qcm_card735e_finite4(table) || any(table<((float4)(0.0))) || any(table>((float4)(1.0)))) {
        return card735e_invalid_vertex();
    }
    precise float2 planar = table.rg*2.5-((float2)(1.25));
    precise float signed_depth = table.b*2.0-1.0;
    // Original L858..865 order tile-.125 then+1.25*RG, not reassociated.
    precise float2 uv = ((selection.tile-((float2)(0.125)))+table.rg*1.25)*(1.0/c61.w);
    qcm_Card735eBasis raster = selection.basis;
    precise float height = c61.y*sqrt(raster.c2.x*raster.c2.x+raster.c2.y*raster.c2.y)+abs(c61.x*raster.c2.z);
    precise float3 first = c62.xyz+raster.c0*(c61.x*planar.x);
    precise float3 second = first+raster.c1*(height*planar.y);
    precise float3 card_position = second+raster.c2*(signed_depth*c61.z);
    precise float3 source_position = qcm_card735e_apply(b,card_position)+centre;
    precise float3 world = (mul(frame.model, float4(source_position, 1.0))).xyz;
    // Original PS rotates CARD rows by decoded native instance quaternion.
    // Authored A/a_scale plus frame rotation is an explicit finite pose leaf,
    // not native packedQinstance/CB2 rounding equivalence. Scale not in normals.
    qcm_Card735eBasis pose_rotation = qcm_Card735eBasis_make(a.c0/a_scale,a.c1/a_scale,a.c2/a_scale);
    qcm_Card735eBasis frame_rotation = qcm_Card735eBasis_make(engine_column4(frame.model, 0u).xyz/frame_scale,
        engine_column4(frame.model, 1u).xyz/frame_scale,engine_column4(frame.model, 2u).xyz/frame_scale);
    qcm_Card735eBasis effective = qcm_Card735eBasis_make(qcm_card735e_apply(frame_rotation,qcm_card735e_apply(pose_rotation,card.c0)),
        qcm_card735e_apply(frame_rotation,qcm_card735e_apply(pose_rotation,card.c1)),
        qcm_card735e_apply(frame_rotation,qcm_card735e_apply(pose_rotation,card.c2)));
    precise float3 raw_normal = qcm_card735e_apply(frame_rotation,qcm_card735e_apply(pose_rotation,
        qcm_card735e_raw_normal(input.card_source2.xy)));
    if (!qcm_card735e_finite3(world)||!qcm_card735e_finite3(raw_normal)
        ||!qcm_card735e_finite3(effective.c0)||!qcm_card735e_finite3(effective.c1)
        ||!qcm_card735e_finite3(effective.c2)) {return card735e_invalid_vertex();}
    return Card735eVertexOutput_make(mul(frame.view_projection, float4(world, 1.0)),world,uv,raw_normal,
        signed_depth,uv,effective.c0,effective.c1,effective.c2,float3(selection.tile, 1.0));
}
Surface card735e_surface(Card735eVertexOutput input, bool front, float delta) {
    // Own PS ray virtualposition remains active; missing CB2/CB3 projection
    // maps to a declared source-eye-ray policy, with signed native-unit delta.
    precise float3 source_point = engine_source_position(input.world_position);
    precise float3 source_eye = engine_source_position(frame.camera_exposure.xyz);
    precise float3 source_ray = normalize(source_point-source_eye);
    precise float3 offset = (mul(frame.model, float4(source_ray*delta, 0.0))).xyz;
    precise float3 point_value = input.world_position+offset;
    precise float4 identity = float4(1.0, 0.0, 0.0, 1.0);
    float4 values[8] = {(float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0, (float4)0};
    values[0]=float4(input.raw_geom_n, input.depth);
    values[1]=float4(input.basis0, 0.0);values[2]=float4(input.basis1, 0.0);
    values[3]=float4(input.basis2, 0.0);values[4]=float4(input.coverage_uv, input.tile_valid.xy);
    float2 source_uv_layers[4] = {input.main_uv, ((float2)(0.0)), ((float2)(0.0)), ((float2)(0.0))};
    float4 source_normal_transforms[3] = {identity, identity, identity};
    return engine_stage_surface(point_value, input.raw_geom_n, float4(input.basis0, 1.0), input.main_uv, source_uv_layers, source_normal_transforms, values, ((float4)(1.0)), normalize(frame.camera_exposure.xyz-point_value), front, engine_columns3(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0)), 1.0);
}
// Mandatory engine ABI even with a private fragment entry. The generic entry
// is unselected; custom fragments supply this exact local carrier layout.
SurfaceLitAttributes evaluate_material(Surface s) {
    qcm_Card735eBasis b = qcm_Card735eBasis_make(s.material_values[1].xyz,s.material_values[2].xyz,s.material_values[3].xyz);
    qcm_Card735eLocal local = qcm_card735e_local(s.uv,s.material_values[0].w,b,s.material_values[0].xyz,s.front_facing);
    return qcm_card735e_attributes(local);
}
uint evaluate_coverage(Surface s) {
    precise float4 carrier = s.material_values[4];
    return qcm_card735e_coverage(carrier.xy,carrier.zw,ddx_fine(carrier.xy),ddy_fine(carrier.xy));
}
EngineFragmentOutput card735e_fragment(Card735eVertexOutput input, bool front : SV_IsFrontFace) {
    // Fine derivatives are unconditional before uniform/valid coverage guards.
    precise float2 uv_dx = ddx_fine(input.main_uv);precise float2 uv_dy = ddy_fine(input.main_uv);
    precise float2 coverage_dx = ddx_fine(input.coverage_uv);precise float2 coverage_dy = ddy_fine(input.coverage_uv);
    int original_mip = qcm_card735e_lod(uv_dx,uv_dy,qcm_card735e_dimensions(),params.reference_footprint.y);
    // Sampling level is explicitly capped to the acquired native0 chain.
    // original_mip is not claimed to describe the unacquired runtime residency.
    qcm_Card735eBasis b = qcm_Card735eBasis_make(input.basis0,input.basis1,input.basis2);
    qcm_Card735eLocal local = qcm_card735e_local(input.main_uv,input.depth,b,input.raw_geom_n,front);
    uint mask = qcm_card735e_coverage(input.coverage_uv,input.tile_valid.xy,coverage_dx,coverage_dy);
    if (input.tile_valid.z!=1.0 || !qcm_card735e_policies() || !local.valid || mask==0u) {discard;}
    Surface surface = card735e_surface(input,front,local.depth_delta);
    if (!qcm_card735e_finite3(surface.world_position)||!qcm_card735e_finite3(surface.view_dir)) {discard;}
    SurfaceLitAttributes a = qcm_card735e_attributes(local);precise float3 color = ((float3)(0.0));
    if (frame.environment.w>=1.0 && frame.environment.w<=6.0) {
        color=engine_debug(surface,a,frame.environment.w);
    }else{
        color=qcm_card735e_composite(local,qcm_card735e_buckets(surface,local));
    }
    if (!qcm_card735e_finite3(color)) {discard;}
    return EngineFragmentOutput_make(float4(engine_highlight(color), 1.0),mask);
}
float4 card735e_wire(Card735eVertexOutput input) : SV_Target0 {
    if (input.tile_valid.z!=1.0 || !qcm_card735e_policies()) {discard;}
    return float4(engine_highlight(((float3)(0.08))), 1.0);
}
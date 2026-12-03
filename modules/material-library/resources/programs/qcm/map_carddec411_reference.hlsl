// Exact program IO and complete value records.
struct CardDec411VertexInput {
    [[vk::location(0)]] float3 position : TEXCOORD0;
    [[vk::location(9)]] float4 instance0 : TEXCOORD9;
    [[vk::location(10)]] float4 instance1 : TEXCOORD10;
    [[vk::location(11)]] float4 instance2 : TEXCOORD11;
    [[vk::location(12)]] float4 instance3 : TEXCOORD12;
    [[vk::location(19)]] float4 card_source0 : TEXCOORD19;
    [[vk::location(20)]] float4 card_source1 : TEXCOORD20;
    [[vk::location(21)]] float4 card_source2 : TEXCOORD21;
};
struct CardDec411VertexOutput {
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
    [[vk::location(9)]] float3 pre_geom_n : TEXCOORD9;
};
CardDec411VertexOutput CardDec411VertexOutput_make(float4 position, float3 world_position, float2 main_uv, float3 raw_geom_n, float depth, float2 coverage_uv, float3 basis0, float3 basis1, float3 basis2, float3 tile_valid, float3 pre_geom_n);
CardDec411VertexOutput carddec411_invalid_vertex();
bool carddec411_uniform_positive(qcm_CardDec411Basis b, float3 t);
CardDec411VertexOutput carddec411_vertex(CardDec411VertexInput input);
Surface carddec411_surface(CardDec411VertexOutput input, bool front, float delta);
SurfaceLitAttributes evaluate_material(Surface s);
uint evaluate_coverage(Surface s);
EngineFragmentOutput carddec411_fragment(CardDec411VertexOutput input, bool front : SV_IsFrontFace);
EngineFragmentOutput carddec411_wire(CardDec411VertexOutput input, bool front : SV_IsFrontFace);
uint2 map_carddec411_reference_texture_dimensions(Texture2D<float4> image,uint mip) { uint w,h,levels; image.GetDimensions(mip,w,h,levels); return uint2(w,h); }
// OwnDEC411 singleCARD reference pipeline. No native CB2 writer is invented.
// Source provider publishes +5c CARD controls, +60 halfUV centre and +48 rawQ.
// Positions retain native source units; scene affine A and frame normalization
// are separate, both strictly finite positive uniform orthogonal host domains.


CardDec411VertexOutput CardDec411VertexOutput_make(float4 position, float3 world_position, float2 main_uv, float3 raw_geom_n, float depth, float2 coverage_uv, float3 basis0, float3 basis1, float3 basis2, float3 tile_valid, float3 pre_geom_n) { CardDec411VertexOutput result_struct = {position, world_position, main_uv, raw_geom_n, depth, coverage_uv, basis0, basis1, basis2, tile_valid, pre_geom_n}; return result_struct; }

CardDec411VertexOutput carddec411_invalid_vertex() {
    // Invalid projection never synthesizes ordinaryUV or a normal. Provider
    // must reject scale0/invalid raw source first; dynamic pole becomes no draw.
    return CardDec411VertexOutput_make(float4(2.0, 2.0, 2.0, 1.0),((float3)(0.0)),
        ((float2)(0.0)),((float3)(0.0)),0.0,((float2)(0.0)),((float3)(0.0)),
        ((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),((float3)(0.0)));
}
bool carddec411_uniform_positive(qcm_CardDec411Basis b, float3 t) {
    if (!qcm_carddec411_finite3(b.c0)||!qcm_carddec411_finite3(b.c1)||!qcm_carddec411_finite3(b.c2)
        ||!qcm_carddec411_finite3(t)) {return false;}
    precise float3 lengths = float3(dot(b.c0,b.c0), dot(b.c1,b.c1), dot(b.c2,b.c2));
    precise float tolerance = lengths.x*0.0002;
    return lengths.x>0.0 && all(abs(lengths-((float3)(lengths.x)))<=((float3)(tolerance)))
        && abs(dot(b.c0,b.c1))<=tolerance && abs(dot(b.c0,b.c2))<=tolerance
        && abs(dot(b.c1,b.c2))<=tolerance && dot(b.c0,cross(b.c1,b.c2))>0.0;
}
CardDec411VertexOutput carddec411_vertex(CardDec411VertexInput input) {
    if (!qcm_carddec411_policies() || !qcm_carddec411_finite3(input.position)
        || !qcm_carddec411_finite4(input.card_source0) || !qcm_carddec411_finite4(input.card_source1)
        || !qcm_carddec411_finite4(input.card_source2)) {return carddec411_invalid_vertex();}
    precise float corner = input.card_source0.x;precise float nibble = input.card_source0.y;
    if (corner<0.0 || corner>15.0 || floor(corner)!=corner || nibble<=0.0 || nibble>15.0
        || floor(nibble)!=nibble || any(input.card_source1.xyz<((float3)(-128.0))) || any(input.card_source1.xyz>((float3)(127.0)))
        || any(floor(input.card_source1.xyz)!=input.card_source1.xyz)
        || any(input.card_source2.xy<((float2)(0.0))) || any(input.card_source2.xy>((float2)(65535.0)))
        || any(floor(input.card_source2.xy)!=input.card_source2.xy)
        || input.card_source1.w!=0.0 || any(input.card_source2.zw!=((float2)(0.0)))) {return carddec411_invalid_vertex();}
    qcm_CardDec411Basis a = qcm_CardDec411Basis_make(input.instance0.xyz,input.instance1.xyz,input.instance2.xyz);
    qcm_CardDec411Basis frame_basis = qcm_CardDec411Basis_make(engine_column4(frame.model, 0u).xyz,engine_column4(frame.model, 1u).xyz,engine_column4(frame.model, 2u).xyz);
    if (!carddec411_uniform_positive(a,input.instance3.xyz)
        || !carddec411_uniform_positive(frame_basis,engine_column4(frame.model, 3u).xyz)
        || any(float3(input.instance0.w, input.instance1.w, input.instance2.w)!=((float3)(0.0)))
        || input.instance3.w!=1.0 || any(float3(engine_column4(frame.model, 0u).w, engine_column4(frame.model, 1u).w, engine_column4(frame.model, 2u).w)!=((float3)(0.0)))
        || engine_column4(frame.model, 3u).w!=1.0) {return carddec411_invalid_vertex();}
    precise float a_scale = length(a.c0);precise float frame_scale = length(engine_column4(frame.model, 0u).xyz);
    if (!(a_scale>0.0) || !(frame_scale>0.0) || !qcm_carddec411_finite4(input.instance3)
        || !qcm_carddec411_finite3(a.c0)||!qcm_carddec411_finite3(a.c1)||!qcm_carddec411_finite3(a.c2)) {
        return carddec411_invalid_vertex();
    }
    qcm_CardDec411Basis card = qcm_carddec411_card_basis(input.card_source1.xyz);
    precise float nibble_scale = (nibble*asfloat(0x3d888889u))*3.0;
    qcm_CardDec411Basis b = qcm_CardDec411Basis_make(qcm_carddec411_apply(a,card.c0*nibble_scale),
        qcm_carddec411_apply(a,card.c1*nibble_scale),qcm_carddec411_apply(a,card.c2*nibble_scale));
    precise float3 local_centre = float3(input.position.x-input.card_source0.z, input.position.y, input.position.z-input.card_source0.w);
    precise float3 centre = qcm_carddec411_apply(a,local_centre)+input.instance3.xyz;
    precise float3 source_eye = engine_source_position(frame.camera_exposure.xyz);
    precise float4 c61 = asfloat(params.c61);precise float4 c62 = asfloat(params.c62);
    qcm_CardDec411Selection selection = qcm_carddec411_select(b,source_eye-centre,c62.xyz);
    if (!selection.valid || !qcm_carddec411_finite3(source_eye)) {return carddec411_invalid_vertex();}
    // Exact original own integer mip0 address L808..848: row X+Y*C61.w.
    uint2 table_size = map_carddec411_reference_texture_dimensions(card_t49_texture, 0);
    if (table_size.x<16u || table_size.y<uint(c61.w*c61.w)
        || any(engine_texture_metrics.values[5].xy!=((float2)(1.0)))) {return carddec411_invalid_vertex();}
    int row = int(selection.tile.x+selection.tile.y*c61.w);
    precise float4 table = card_t49_texture.Load(int3(int2(int(corner), row), 0));
    if (!qcm_carddec411_finite4(table) || any(table<((float4)(0.0))) || any(table>((float4)(1.0)))) {
        return carddec411_invalid_vertex();
    }
    precise float2 planar = table.rg*2.5-((float2)(1.25));
    precise float signed_depth = table.b*2.0-1.0;
    // Original L858..865 order tile-.125 then+1.25*RG, not reassociated.
    precise float2 uv = ((selection.tile-((float2)(0.125)))+table.rg*1.25)*(1.0/c61.w);
    qcm_CardDec411Basis raster = selection.basis;
    precise float height = c61.y*sqrt(raster.c2.x*raster.c2.x+raster.c2.y*raster.c2.y)+abs(c61.x*raster.c2.z);
    precise float3 first = c62.xyz+raster.c0*(c61.x*planar.x);
    precise float3 second = first+raster.c1*(height*planar.y);
    precise float3 card_position = second+raster.c2*(signed_depth*c61.z);
    precise float3 source_position = qcm_carddec411_apply(b,card_position)+centre;
    precise float3 world = (mul(frame.model, float4(source_position, 1.0))).xyz;
    // Original PS rotates CARD rows by decoded native instance quaternion.
    // Authored A/a_scale plus frame rotation is an explicit finite pose leaf,
    // not native packedQinstance/CB2 rounding equivalence. Scale not in normals.
    qcm_CardDec411Basis pose_rotation = qcm_CardDec411Basis_make(a.c0/a_scale,a.c1/a_scale,a.c2/a_scale);
    qcm_CardDec411Basis frame_rotation = qcm_CardDec411Basis_make(engine_column4(frame.model, 0u).xyz/frame_scale,
        engine_column4(frame.model, 1u).xyz/frame_scale,engine_column4(frame.model, 2u).xyz/frame_scale);
    qcm_CardDec411Basis effective = qcm_CardDec411Basis_make(qcm_carddec411_apply(frame_rotation,qcm_carddec411_apply(pose_rotation,card.c0)),
        qcm_carddec411_apply(frame_rotation,qcm_carddec411_apply(pose_rotation,card.c1)),
        qcm_carddec411_apply(frame_rotation,qcm_carddec411_apply(pose_rotation,card.c2)));
    precise float3 raw_normal = qcm_carddec411_apply(frame_rotation,qcm_carddec411_apply(pose_rotation,
        qcm_carddec411_raw_normal(input.card_source2.xy)));
    if (!qcm_carddec411_finite3(world)||!qcm_carddec411_finite3(raw_normal)
        ||!qcm_carddec411_finite3(effective.c0)||!qcm_carddec411_finite3(effective.c1)
        ||!qcm_carddec411_finite3(effective.c2)) {return carddec411_invalid_vertex();}
    return CardDec411VertexOutput_make(mul(frame.view_projection, float4(world, 1.0)),world,uv,raw_normal,
        signed_depth,uv,effective.c0,effective.c1,effective.c2,float3(selection.tile, 1.0),
        qcm_carddec411_apply(frame_rotation,qcm_carddec411_apply(pose_rotation,qcm_carddec411_pre_normal(input.card_source2.xy))));
}
Surface carddec411_surface(CardDec411VertexOutput input, bool front, float delta) {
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
    values[5]=float4(input.pre_geom_n, 0.0);
    float2 source_uv_layers[4] = {input.main_uv, ((float2)(0.0)), ((float2)(0.0)), ((float2)(0.0))};
    float4 source_normal_transforms[3] = {identity, identity, identity};
    return engine_stage_surface(point_value, input.raw_geom_n, float4(input.basis0, 1.0), input.main_uv, source_uv_layers, source_normal_transforms, values, ((float4)(1.0)), normalize(frame.camera_exposure.xyz-point_value), front, engine_columns3(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0)), 1.0);
}
// Mandatory engine ABI even with a private fragment entry. The generic entry
// is unselected; custom fragments supply this exact local carrier layout.
SurfaceLitAttributes evaluate_material(Surface s) {
    qcm_CardDec411Basis b = qcm_CardDec411Basis_make(s.material_values[1].xyz,s.material_values[2].xyz,s.material_values[3].xyz);
    qcm_CardDec411Local local = qcm_carddec411_local(s.uv,s.material_values[0].w,b,s.material_values[0].xyz,s.front_facing);
    return qcm_carddec411_attributes(local);
}
uint evaluate_coverage(Surface s) {
    precise float4 carrier = s.material_values[4];
    return qcm_carddec411_coverage(carrier.xy,carrier.zw,ddx_fine(carrier.xy),ddy_fine(carrier.xy));
}
EngineFragmentOutput carddec411_fragment(CardDec411VertexOutput input, bool front : SV_IsFrontFace) {
    // Fine derivatives are unconditional before uniform/valid coverage guards.
    precise float2 uv_dx = ddx_fine(input.main_uv);precise float2 uv_dy = ddy_fine(input.main_uv);
    precise float2 coverage_dx = ddx_fine(input.coverage_uv);precise float2 coverage_dy = ddy_fine(input.coverage_uv);
    int original_mip = qcm_carddec411_lod(uv_dx,uv_dy,qcm_carddec411_dimensions(),params.reference_footprint.y);
    // Sampling level is explicitly capped to the acquired native0 chain.
    // original_mip is not claimed to describe the unacquired runtime residency.
    qcm_CardDec411Basis b = qcm_CardDec411Basis_make(input.basis0,input.basis1,input.basis2);
    qcm_CardDec411Local local = qcm_carddec411_local(input.main_uv,input.depth,b,input.raw_geom_n,front);
    uint mask = qcm_carddec411_coverage(input.coverage_uv,input.tile_valid.xy,coverage_dx,coverage_dy);
    if (input.tile_valid.z!=1.0 || !qcm_carddec411_policies() || !local.valid || mask==0u
        || !qcm_carddec411_finite3(input.pre_geom_n) || !(dot(input.pre_geom_n,input.pre_geom_n)>0.0)) {discard;}
    Surface surface = carddec411_surface(input,front,local.depth_delta);
    if (!qcm_carddec411_finite3(surface.world_position)||!qcm_carddec411_finite3(surface.view_dir)) {discard;}
    SurfaceLitAttributes a = qcm_carddec411_attributes(local);precise float3 color = ((float3)(0.0));
    if (frame.environment.w>=1.0 && frame.environment.w<=6.0) {
        color=engine_debug(surface,a,frame.environment.w);
    }else{
        color=qcm_carddec411_composite(local,qcm_carddec411_buckets(surface,local));
    }
    if (!qcm_carddec411_finite3(color)) {discard;}
    return EngineFragmentOutput_make(float4(engine_highlight(color), 1.0),mask);
}
EngineFragmentOutput carddec411_wire(CardDec411VertexOutput input, bool front : SV_IsFrontFace) {
    qcm_CardDec411Basis b = qcm_CardDec411Basis_make(input.basis0,input.basis1,input.basis2);
    qcm_CardDec411Local local = qcm_carddec411_local(input.main_uv,input.depth,b,input.raw_geom_n,front);
    uint mask = qcm_carddec411_coverage(input.coverage_uv,input.tile_valid.xy,ddx_fine(input.coverage_uv),ddy_fine(input.coverage_uv));
    if (input.tile_valid.z!=1.0 || !qcm_carddec411_policies() || !local.valid || mask==0u
        || !qcm_carddec411_finite3(input.pre_geom_n) || !(dot(input.pre_geom_n,input.pre_geom_n)>0.0)) {discard;}
    Surface surface = carddec411_surface(input,front,local.depth_delta);
    precise float3 color = qcm_carddec411_composite(local,qcm_carddec411_buckets(surface,local));
    if (!qcm_carddec411_finite3(surface.world_position)||!qcm_carddec411_finite3(surface.view_dir)||!qcm_carddec411_finite3(color)) {discard;}
    return EngineFragmentOutput_make(float4(engine_highlight(color), 1.0),mask);
}
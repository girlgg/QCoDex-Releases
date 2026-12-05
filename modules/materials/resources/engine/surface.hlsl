struct EngineFragmentOutput {
    float4 color : SV_Target0;
    uint4 surface_id : SV_Target1;
    uint coverage : SV_Coverage;
#ifdef QCODEX_FRAGMENT_DEPTH
    float depth : SV_Depth;
#endif
};
#ifndef QCODEX_FRAGMENT_DEPTH
EngineFragmentOutput EngineFragmentOutput_make(float4 color,uint coverage) {
    EngineFragmentOutput output;
    output.color = color; output.coverage = coverage;
    output.surface_id = engine_material_visibility();
    return output;
}
#endif
struct Surface {
    float3 world_position;
    float3 model_position;
    /** @brief 实例原点在来源坐标系中的 Y，位于视口归一化之前。 */
    float source_instance_y;
    uint baked_sample;
    float2 lightmap_uv;
#ifdef QCODEX_MAP_VERTEX_SKY_IRRADIANCE
    float4 vertex_irradiance;
    float4 irradiance_highlight;
#endif
    float3 mesh_normal;
    bool mesh_normal_available;
    float4 mesh_tangent;
    bool mesh_tangent_available;
    float4 fragment_position;
    uint sample_index;
    bool sample_index_available;
    float2 center_uv;
    float4 center_color;
    float4 center_clip_position;
    bool center_clip_position_available;
    float3 world_normal;
    float3 raw_world_normal;
    float4 world_tangent;
    float2 uv;
    float2 uv_layers[4];
    float4 normal_transforms[3];
    float3 normal_transform_signs;
    float4 material_values[8];
    float4 color;
    float3 view_dir;
    bool front_facing;
    float3x3 object_to_world;
    float object_scale;
    // Available only for ray-hit geometric inspection; native shader inputs remain unchanged.
    bool triangle_available;
    float3 triangle_world_a;
    float3 triangle_world_b;
    float3 triangle_world_c;
};
EngineFragmentOutput engine_fragment(Surface s);
Surface engine_surface(VertexOutput input, bool front_facing) {
    Surface s = (Surface)0;
    s.world_position = input.world_position; s.model_position = input.model_position; s.baked_sample = input.baked_sample;
    s.source_instance_y = input.source_instance_y;
#ifdef QCODEX_MAP_SURFACE_LIGHTMAP
    s.lightmap_uv = input.lightmap_uv;
#endif
#ifdef QCODEX_MAP_VERTEX_SKY_IRRADIANCE
    s.vertex_irradiance = input.vertex_irradiance;
    s.irradiance_highlight = input.irradiance_highlight;
#endif
    s.mesh_normal = input.mesh_normal; s.mesh_normal_available = true;
    s.mesh_tangent = input.mesh_tangent; s.mesh_tangent_available = true;
    s.fragment_position = input.clip_position;
    s.center_uv = input.uv; s.center_color = input.color;
    // Fragment SV_Position is not a forwarded center clip endpoint.
    s.world_normal = normalize(input.world_normal); s.raw_world_normal = input.world_normal;
    s.world_tangent = input.world_tangent; s.uv = input.uv;
    s.uv_layers[0] = input.uv; s.uv_layers[1] = input.uv1;
    s.uv_layers[2] = input.uv23.xy; s.uv_layers[3] = input.uv23.zw;
    s.normal_transforms[0] = input.uv_normal1; s.normal_transforms[1] = input.uv_normal2; s.normal_transforms[2] = input.uv_normal3;
#ifdef QCODEX_FLAT_NORMAL_TRANSFORM_SIGNS
    s.normal_transform_signs = input.normal_transform_signs;
#endif
    s.color = input.color; s.view_dir = normalize(frame.camera_exposure.xyz - input.world_position); s.front_facing = front_facing;
    s.object_to_world = engine_columns3(input.object_axis_x, input.object_axis_y, input.object_axis_z.xyz);
    s.object_scale = input.object_axis_z.w; return s;
}
Surface engine_surface_at_sample(VertexOutput input, bool front_facing, uint sample_index) {
    Surface s = engine_surface(input, front_facing); s.sample_index = sample_index; s.sample_index_available = true; return s;
}
// Explicit stages only provide the carriers they actually forward. All other
// source/mesh/fragment/center-clip/sample identities remain unavailable.
Surface engine_stage_surface(float3 world_position, float3 world_normal, float4 world_tangent,
    float2 uv, float2 uv_layers[4], float4 normal_transforms[3], float4 material_values[8],
    float4 color, float3 view_dir, bool front_facing, float3x3 object_to_world, float object_scale) {
    Surface s = (Surface)0;
    s.world_position = world_position; s.world_normal = world_normal; s.raw_world_normal = world_normal;
    s.world_tangent = world_tangent; s.uv = uv; s.uv_layers = uv_layers;
    s.normal_transforms = normal_transforms; s.material_values = material_values;
    s.color = color; s.center_color = color; s.center_uv = uv; s.view_dir = view_dir;
    s.front_facing = front_facing; s.object_to_world = object_to_world; s.object_scale = object_scale; return s;
}
float3 engine_highlight(float3 color) { return lerp(color, float3(1.0, 0.45, 0.04), float(draw.state.x) * 0.24); }

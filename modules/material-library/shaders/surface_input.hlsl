struct Surface {
    float3 world_position;
    float3 model_position;
    /** @brief 实例原点在来源坐标系中的 XY，位于视口归一化之前。 */
    float2 source_instance_xy;
    uint baked_sample;
    float2 lightmap_uv;
#ifdef QCODEX_MAP_VERTEX_SKY_IRRADIANCE
    float4 vertex_irradiance;
    float4 irradiance_highlight;
#ifdef QCODEX_VERTEX_SH
    float4 irradiance_blue;
#endif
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

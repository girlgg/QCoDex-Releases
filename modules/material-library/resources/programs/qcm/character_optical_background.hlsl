// Independent e0 destination multiply. This selected preview supplies decoded
// linear view depth; it never pretends to reconstruct native t65 rawFloatZ.
float4 thin_vs_background(uint index : SV_VertexID) : SV_Position {
    static const float2 positions[3] = {float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0)};
    return float4(positions[index], 0.0, 1.0);
}

float4 thin_fs_background(float4 position : SV_Position, uint sample_index : SV_SampleIndex) : SV_Target0 {
    uint flags = 0u; // Declared WB scalar reference algorithm, not a native frame word.
    if (!qcm_vbt_dense_configuration(64u, flags)
        || (flags & 32u) != 0u || frame.light_count.z != 4u || sample_index >= 4u
        || preparation_params.preview_optical_depth_units_scale <= 0.0
        || preparation_params.preview_optical_log_depth_abc.x < 0.0
        || preparation_params.preview_optical_log_depth_abc.y <= 0.0
        || preparation_params.preview_optical_log_depth_abc.z <= 0.0) {
        discard;
    }
    qcm_VbtE0Grid native_grid = qcm_vbt_e0_grid(position.xy, sample_index);
    uint2 grid = engine_preparation_extent.grid.xy;
    if (any(native_grid.integral_pixel >= grid)) { discard; }
    precise float world_depth = engine_scene_view_depth(((int2)(native_grid.depth_load_pixel)));
    precise float z = 1.0;
    if (world_depth < asfloat(0x7f7fffffu)) {
        precise float depth = world_depth * preparation_params.preview_optical_depth_units_scale;
        if (depth * preparation_params.preview_optical_log_depth_abc.x + preparation_params.preview_optical_log_depth_abc.y <= 0.0) { discard; }
        z = qcm_vbt_log_depth(depth, preparation_params.preview_optical_log_depth_abc);
    }
    // Empty opaque scene is the declared infinitely far background endpoint.
    // It samples the actual front integral; it is never an identity substitute.
    qcm_VbtSampleCoordinates coordinates = qcm_vbt_sample_coordinates(native_grid.integral_pixel, z, 64u,
        1.0 / ((float2)(grid)));
    precise float3 integral = engine_preparation_integral.SampleLevel(engine_preparation_volume_sampler, float3(coordinates.uv, coordinates.z), 0.0).rgb;
    precise float3 multiplier = qcm_vbt_destination_multiplier(integral, coordinates.z, 64u, flags);
    if (qcm_vbt_destination_is_identity(multiplier)) { discard; }
    // PreparationFullscreen uses original ZERO/SRC_COLOR/ADD, preserving
    // destination alpha. This is distinct from final dual-source OIT resolve.
    return float4(multiplier, 1.0);
}
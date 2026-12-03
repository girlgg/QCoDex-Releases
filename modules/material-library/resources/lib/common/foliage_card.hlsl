VertexOutput foliage_prepare_color_vertex(VertexInput input, VertexOutput output) {
    // 同原生程序，在显示归一化以前取放置原点或变换后的逐顶点位置。
    float3 tint_position = input.instance3.xyz;
    if (params.vertex_tint_position != 0u || params.volume_tint_enabled != 0u) {
        float4x4 placement = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
        const float3 source_position = mul(placement, float4(input.position, 1.0)).xyz;
        if (params.vertex_tint_position != 0u) {
            tint_position = source_position;
        }
        // 本程序用 model_position 保留显示归一化前的地图模型坐标。
        output.model_position = source_position;
    }
    const float3 coefficients = float3(-542.510498046875, 125.6426010131836, 654.584228515625);
    output.color.x = frac(dot(tint_position, coefficients));
    return output;
}

float4 foliage_color_coverage(Surface surface) {
    float coverage = sample_coverage_mask(surface.uv).r;
    if (params.angle_falloff > 0.0) {
        float facing = abs(dot(normalize(surface.world_normal), normalize(surface.view_dir)));
        coverage *= saturate(facing / params.angle_falloff);
    }
    const float4 base = sample_color(surface.uv);
    const float3 tint = lerp(params.first_tint, params.second_tint, surface.color.x);
    const float tint_weight = params.tint_amount * (params.uniform_tint_weight != 0u ? 1.0 : base.a);
    float3 color = lerp(base.rgb, 2.0 * base.rgb * tint, tint_weight);
    if (params.volume_tint_enabled != 0u) {
        const float sample_value = sample_color_variation(surface.model_position * 0.1).r;
        const float scale = saturate((sample_value - 0.1) * 1.25000012);
        const float weight = scale * scale * (3.0 - 2.0 * scale);
        color = lerp(color, params.volume_tint, weight * params.volume_tint_amount);
    }
    return float4(saturate(color), coverage);
}

struct ReceiverColorContribution {
    float4 smoothness : SV_Target0;
    float4 color : SV_Target1;
    float4 metalness : SV_Target2;
};

VertexOutput receiver_color_vertex(VertexInput input) {
    return placed_prepare_tangent_basis(input, engine_vertex_values(input));
}

UnlitAttributes evaluate_material(Surface surface) {
    UnlitAttributes result = (UnlitAttributes)0;
    return result;
}

/** @brief 写入三个独立的光照前属性。每个通道使用同一原始覆盖率。 */
ReceiverColorContribution receiver_color_fragment(VertexOutput input) {
    const int3 pixel = int3(int2(input.clip_position.xy), 0);
    if (!engine_receiver_valid_at(pixel)) {
        discard;
    }
    const float2 uv = (input.uv + params.uv_transform.xy) * params.uv_transform.zw;
    const float4 packed = sample_surface_mask(uv);
    float3 color = params.tint;
    float coverage = packed.a;
    float smoothness = packed.b;
    if (params.color_mode == 1u) {
        const float4 source_color = sample_authored_color(uv);
        color *= source_color.rgb;
        coverage = source_color.a;
        smoothness = packed.a;
    } else if (params.color_mode == 2u || params.color_mode == 3u) {
        const float3 view = normalize(mul(transpose(frame.model_direction),
            frame.camera_exposure.xyz - input.world_position));
        const float2 warp = sample_view_warp(input.uv).rg;
        const float2 color_uv = lerp(input.uv, view.xy * warp, asfloat(0x3e4ccccd));
        const float3 scale = asfloat(uint3(0x3d84289c, 0x3d60b358, 0x3e0661f8));
        const float3 bias = asfloat(uint3(0x3e59bfe6, 0x3e909349, 0x3e9e533d));
        const float4 source_color = sample_authored_color(color_uv);
        color = source_color.rgb * (1.0 + view.x * scale + bias);
        if (params.color_mode == 3u) {
            coverage = source_color.a;
            smoothness = 1.0;
        } else {
            coverage = sample_coverage(uv).r;
        }
    }
    const float weight = saturate(coverage * params.coverage_scale);
    ReceiverColorContribution output;
    output.smoothness = float4(saturate(smoothness * params.smoothness_scale) * weight, 0.0, 0.0, weight);
    output.color = float4(saturate(color) * weight, weight);
    const float metalness = params.metalness * (params.metalness_from_mask != 0u ? packed.b : 1.0);
    output.metalness = float4(saturate(metalness) * weight, 0.0, 0.0, weight);
    return output;
}

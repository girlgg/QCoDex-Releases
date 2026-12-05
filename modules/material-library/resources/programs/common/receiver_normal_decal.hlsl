VertexOutput receiver_decal_vertex(VertexInput input) {
    return placed_prepare_tangent_basis(input, engine_vertex_values(input));
}

UnlitAttributes evaluate_material(Surface surface) {
    UnlitAttributes result = (UnlitAttributes)0;
    return result;
}

/** @brief 覆层在接收面主轴坐标中混合，当前原始分支取网格法线和 t34 的 BA。 */
float4 receiver_decal_fields(VertexOutput input) {
    const int3 pixel = int3(int2(input.clip_position.xy), 0);
    if (!engine_receiver_valid_at(pixel)) {
        discard;
    }
    const float2 uv = (input.uv + params.uv_transform.xy) * params.uv_transform.zw;
    const float2 sampled = sample_surface_mask(uv).ba;
    const float alpha = saturate(sampled.y * params.coverage_scale);
    const float smoothness = saturate(sampled.x * params.smoothness_scale);
    const float3 receiver = mul(transpose(frame.model_direction), engine_receiver_normal_at(pixel));
    const float3 decal_normal = mul(transpose(frame.model_direction), normalize(input.world_normal));
    const float3x3 basis = receiver_normal_basis(receiver_normal_face(receiver));
    return float4(float3(receiver_normal_encode(decal_normal, basis), smoothness) * alpha, alpha);
}

float4 receiver_decal_fragment(VertexOutput input) : SV_Target0 {
    return receiver_decal_fields(input);
}

struct ReceiverNormalContribution {
    float4 normal : SV_Target0;
    float4 smoothness : SV_Target1;
};

ReceiverNormalContribution receiver_decal_split_fragment(VertexOutput input) {
    const float4 fields = receiver_decal_fields(input);
    ReceiverNormalContribution output;
    output.normal = float4(fields.rg, 0.0, fields.a);
    output.smoothness = float4(fields.b, 0.0, 0.0, fields.a);
    return output;
}

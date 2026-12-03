// 保留各自变换后归一化的切线、副切线和法线。
VertexOutput placed_prepare_tangent_basis(VertexInput input, VertexOutput output) {
    const float4x4 placement = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    const float3x3 direction = (float3x3)mul(frame.model, placement);
    const float3 bitangent = cross(input.normal, input.tangent.xyz) * input.tangent.w;
    output.world_normal = normalize(mul(direction, input.normal));
    output.world_tangent.xyz = normalize(mul(direction, input.tangent.xyz));
    output.uv_normal1.xyz = normalize(mul(direction, bitangent));
    return output;
}

/** @brief 对预先核验的三个显式原始方向分别应用原生放置变换。 */
VertexOutput placed_prepare_explicit_tangent_basis(VertexInput input, VertexOutput output) {
    const float4x4 placement = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    const float3x3 frame_direction = (float3x3)mul(frame.model, placement);
    output.uv_normal1.xyz = normalize(mul(frame_direction, input.uv_normal1.xyz));
    output.uv_normal2.xyz = normalize(mul(frame_direction, input.uv_normal2.xyz));
    output.uv_normal3.xyz = normalize(mul(frame_direction, input.uv_normal3.xyz));
    return output;
}

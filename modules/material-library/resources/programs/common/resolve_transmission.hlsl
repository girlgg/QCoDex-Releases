/** @brief 覆盖当前视口的全屏三角形。 */
float4 fullscreen(uint vertex : SV_VertexID) : SV_Position {
    return float4(float2((vertex << 1) & 2, vertex & 2) * 2.0 - 1.0, 0.0, 1.0);
}

struct TransmissionOutput {
    [[vk::location(0), vk::index(0)]] float4 radiance : SV_Target0;
    [[vk::location(0), vk::index(1)]] float4 attenuation : SV_Target1;
};

/** @brief 双源混合以 1 - src1 调制已有 HDR，空像素及目标 alpha 保持不变。 */
TransmissionOutput resolve_transmission(float4 position : SV_Position, uint sample_index : SV_SampleIndex) {
    float3 depth = engine_load_accumulation_target_0(uint2(position.xy), sample_index).rgb;
    TransmissionOutput result;
    result.radiance = 0.0;
    result.attenuation = float4(1.0 - saturate(exp(-depth)), 0.0);
    return result;
}

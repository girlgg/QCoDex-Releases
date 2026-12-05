// requires: qcm_f323_layered
/** @brief 判断本层是否带已解码的模型 UV 操作数。 */
bool qcm_has_model_layer_uv(uint layer) {
    return params.model_layer_uv[3u * layer + 2u].w != 0.0;
}

/** @brief 对模型采样采用提供方核验的坐标和变换；也承担旧程序的压缩 UV 输入。 */
qcm_F323Uv qcm_local_layer_uv(uint4 words, uint4 r89, Surface s, uint layer, float2 file_uv,
    float2 displacement = 0.0, bool use_material_time = false) {
    const bool override_offset = (words.y & 0x01000000u) != 0u && (params.preview_instance_flags & 4u) != 0u;
    if (override_offset) {
        words.w = f32tof16(params.preview_instance_uv_offset.x)
            | (f32tof16(params.preview_instance_uv_offset.y) << 16u);
    }
    if (qcm_has_model_layer_uv(layer)) {
        const uint row = 3u * layer;
        const float4 scale_angle = params.model_layer_uv[row];
        const float4 offset_stretch = params.model_layer_uv[row + 1u];
        const float4 rates = params.model_layer_uv[row + 2u];
        const float2 source_uv = scale_angle.w != 0.0 ? s.uv_layers[1] : s.uv;
        const float2 offset = override_offset
            ? float2(f16tof32(words.w & 65535u), f16tof32(words.w >> 16u)) : offset_stretch.xy;
        const float time = use_material_time ? frame.map_time.z : params.uv_time;
        return qcm_f323_uv_values(source_uv + displacement, offset, scale_angle.xy, scale_angle.z,
            offset_stretch.zw, rates.xy, rates.z, time);
    }
    return qcm_f323_uv(words, r89, file_uv + displacement, 0u, 0u);
}

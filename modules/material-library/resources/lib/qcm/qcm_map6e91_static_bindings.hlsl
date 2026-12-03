/// @brief 按实际层读取原发光纹素，核验零倍率路径所需的有限样本。
bool qcm_map6e91_emission_ready(uint layer, float2 uv) {
    uint3 rgb;
    bool resident;
    if (layer == 0u) {
        rgb = asuint(sample_l0_emissive(uv).rgb);
        resident = engine_l0_emissive_is_resident();
    } else if (layer == 1u) {
        rgb = asuint(sample_l1_emissive(uv).rgb);
        resident = engine_l1_emissive_is_resident();
    } else if (layer == 2u) {
        rgb = asuint(sample_l2_emissive(uv).rgb);
        resident = engine_l2_emissive_is_resident();
    } else {
        rgb = asuint(sample_l3_emissive(uv).rgb);
        resident = engine_l3_emissive_is_resident();
    }
    return resident && all((rgb & 0x7f800000u) != 0x7f800000u);
}

/// @brief 在已核首层或第三层坐标读取原侧向图、形状和染色。
bool qcm_map6e91_prepare_side(
    float3 rgb, uint4 words, uint4 r86, uint4 r87, float2 uv, uint layer, out SurfaceLitSide side) {
    const bool base = layer == 0u;
    const float4 side_sample = base ? sample_l0_side(uv) : sample_l2_side(uv);
    const bool resident = base ? engine_l0_side_is_resident() : engine_l2_side_is_resident();
    const uint4 side_shape = base ? params.l0_side_shape : params.l2_side_shape;
    const uint4 side_colour = base ? params.l0_r93 : params.l2_r93;
    side = qcm_map_layer_side_local(rgb, words, r86, r87, side_shape, side_colour, side_sample, 1u);
    if ((words.y & 524288u) != 0u) {
        // PS6E91 %1441、%1455–1456 以 X24 选择单位值或原 R78.b，再乘原形状。
        const float shape_scale = (words.x & 16777216u) != 0u ? 1.0 : side_sample.b;
        side.shape *= shape_scale;
    }
    side.presence = (words.y & 65536u) != 0u ? 1.0 : 0.0;
    return resident && qcm_f323_finite3(side.rgb)
        && qcm_f323_finite(side.amount) && qcm_f323_finite(side.shape);
}

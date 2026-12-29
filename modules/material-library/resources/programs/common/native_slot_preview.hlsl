float2 slot_uv(float2 uv, float4 transform, float angle) {
    float2 scaled = uv * transform.xy;
    float c = cos(angle);
    float t = sin(angle);
    return transform.zw + float2(c * scaled.x - t * scaled.y, t * scaled.x + c * scaled.y);
}

float2 slot_primary_uv(float2 uv) {
    return slot_uv(uv, float4(params.uv_scale, params.uv_offset), params.uv_angle);
}

// 原程序在浮点位表示上做近似幂运算。显式处理零进度，避免退化区间产生 NaN。
float slot_curve_power(float x, float exponent) {
    return asfloat(int((float(asint(x)) - 1065292416.0) * exponent + 1065292416.0));
}

float slot_transition(float red, float amount, float3 curve, bool pulse) {
    float center = 1.0 - saturate(amount);
    float width = min(0.5 * curve.x, 0.5 - abs(0.5 - center));
    float v = width > 0.0 ? saturate((red - center + width) / (2.0 * width)) : float(red > center);
    if (pulse) v = 4.0 * v * (1.0 - v);
    return saturate(slot_curve_power(v, curve.y)) * curve.z;
}

// 请求 0 / 5 在主遮罩比较前共享同一辅助权重。负进度表示独立模型没有实体记录。
float slot_coverage_factor(float2 uv, float3 position) {
#ifdef QCODEX_TEXTURE_coverage_transition
    float progress = params.coverage_progress;
    if (progress < 0.0) return 1.0;
    float red = sample_coverage_transition(uv).r;
    float4 curve = params.coverage_curve;
    if (params.coverage_mode == 1u) {
        float distance = saturate(dot(float4(position, 1.0), params.coverage_plane));
        float value = (progress - 1.0 + distance) * curve.x;
        return saturate(value < curve.z ? value * curve.y * red : value);
    }
    float center = params.coverage_reverse != 0u ? progress : 1.0 - progress;
    if (params.coverage_mode == 2u) {
        return saturate(cos(6.2831853 * (center - red)) * curve.x + curve.y);
    }
    return slot_transition(red, 1.0 - center, float3(curve.xy, 1.0), params.coverage_mode == 3u);
#else
    return 1.0;
#endif
}

#ifdef QCODEX_TEXTURE_coverage
// 相机和太阳都在最终 UV 的细导数宽度上求连续覆盖，乘权重后再裁剪。
float slot_footprint_mask(float red, float width) {
    float x = saturate((width - 0.0625 + red * 0.125) / max(2.0 * width, 1e-8));
    return saturate(x * x * (3.0 - 2.0 * x));
}

float slot_coverage(float red, float width, float weight, float cutoff, float factor) {
    const float threshold = 128.0 / 255.0;
    float mask = params.coverage_response == 0u ? float(red >= threshold) : float(red > threshold);
    if (params.coverage_response == 3u) {
        mask = red;
    }
    if (params.coverage_response == 2u) {
        // 原帧的动态分辨率与距离调制在静态视口取单位值。
        mask = slot_footprint_mask(red, width);
    }
    float coverage = saturate(mask * factor * (params.unit_coverage_weight != 0u ? 1.0 : weight));
    if (params.use_coverage == 3u) return coverage * coverage;
    if (params.use_coverage == 2u) return coverage;
    return float(coverage > cutoff);
}

float slot_opacity(float2 uv, float weight, float3 position) {
    float factor = slot_coverage_factor(uv, position);
    if (params.coverage_response == 4u) uv = saturate(uv);
    return slot_coverage(sample_coverage(uv).r, engine_uv_footprint(uv), weight, 128.0 / 255.0, factor);
}
#endif

// RGB 在局部线性域混合，反射标量从同一采样的 alpha 独立派生。
float4 slot_color(float4 texel, uint word, float3 tint, float4 bias, uint mode, float mask) {
    float f0 = saturate((texel.a * float(word & 255u) + float((word >> 8u) & 255u)) / 255.0);
    if (mode == 2u) {
        float3 mapped = saturate(sqrt(texel.rgb) * tint + bias.rgb);
        return lerp(float4(texel.rgb, f0), float4(mapped * mapped, saturate(f0 + bias.a)), mask);
    }
    float3 rgb = mode == 1u ? qcm_layer_masked_nonlinear_tint(texel.rgb, tint, mask)
                            : texel.rgb * lerp(1.0, tint, mask);
    return float4(rgb, f0);
}

float slot_weight(float4 channels, uint operations) {
    uint lane = (operations >> 8u) & 7u;
    float weight = lane == 4u ? 1.0 : channels[lane & 3u];
    return weight;
}

// 层可仅声明色图或 NOG，两者共用主 UV 和同一顶点通道。
void slot_direct_layer(float2 uv, float4 weights, float4 transform, float angle, uint op,
                       out float2 coord, out float weight) {
    coord = slot_uv(uv, transform, angle);
    weight = slot_weight(weights, op);
}

// 局部层的视差在切线平面计算，视角响应与 UV 偏移分别生效。
float2 slot_layer_uv(Surface s, float2 uv, float4 transform, float angle, float3 response, inout float weight) {
    if (response.x != 0.0 || response.y != 0.0 || response.z != 1.0) {
        float3 view = mul(normalize(s.view_dir), mat_tangent_frame(s));
        if (view.z > 0.0 && response.x != 0.0) {
            float2 slope = -view.xy / view.z;
            uv += (10.0 * smoothstep(-5.0, 5.0, slope) - 5.0) * response.x;
        }
        float angular = response.y == 0.0 ? 1.0 : pow(saturate(view.z), response.y);
        weight = saturate(weight * response.z * angular);
    }
    return slot_uv(uv, transform, angle);
}

float2 slot_detail_uv(float2 uv, float4 transform, float angle) {
    float2 rotated = float2(dot(uv, float2(cos(angle), -sin(angle))), dot(uv, float2(sin(angle), cos(angle))));
    return rotated * transform.xy + transform.zw;
}

float slot_detail_weight(float red, float weight, float2 curve) {
    float center = max(1.0 - weight, 1.19e-7);
    float low = saturate(center - curve.x * slot_curve_power(weight, curve.y));
    float high = saturate(center + curve.x * slot_curve_power(center, curve.y));
    float reciprocal = asfloat(2129859010 - asint(high - low));
    return saturate((red - low) * reciprocal);
}

void slot_mix_color(inout float4 base, float4 layer, float w, uint operations) {
    uint mode = operations & 3u;
    if (mode == 0u) {
        base = lerp(base, layer, w);
    } else if (mode == 1u) {
        base.rgb *= lerp(1.0, layer.rgb, w);
    } else if (mode == 2u) {
        float3 k = 1.0 + w * (2.0 * sqrt(layer.rgb) - 1.0);
        base.rgb *= k + (1.0 - k) * base.rgb;
    }
}

// 世界附加层的 UV 通道按来源层号选择，模型沿用自身的 UV 和顶点权重。
float slot_frame(Surface s, uint op) {
    uint index = (op >> 19u) & 3u;
    return index == 0u ? -1.0 : s.color[(index - 1u) & 3u];
}

float2 slot_source_uv(Surface s, uint op) {
    uint index = (op >> 19u) & 3u;
    if (index != 0u) return slot_frame(s, op) < 0.0 ? s.uv : s.uv_layers[index];
    return (op & 8192u) != 0u ? s.uv_layers[1] : s.uv;
}

// 世界 VS 的低 15 位线性映射到 [-π,π)，最高位翻转第二轴。混合前还原到主切线系。
float2 slot_layer_normal(Surface s, float2 xy, uint op) {
    if ((op & 8192u) != 0u && ((op >> 19u) & 3u) == 0u) {
        float4 frame = s.normal_transforms[0];
        return float2(dot(xy, frame.xy), dot(xy, frame.zw));
    }
    float frame = slot_frame(s, op);
    if (frame < 0.0) return xy;
    bool mirrored = frame >= 32768.0;
    float angle = (frame - (mirrored ? 32768.0 : 0.0) - 16384.0) * 0.00019174760382;
    float si, co;
    sincos(angle, si, co);
    float y = mirrored ? -xy.y : xy.y;
    return float2(co * xy.x - si * y, si * xy.x + co * y);
}

float slot_gloss(float b, float c) {
    float s = b + c;
    float q = b * b + c * c;
    float p = b * c;
    return saturate((-0.537868 + 1.201167*s - 0.658834*q - 0.219712*p)
                  / (1.0 - 0.103257*s + 0.254099*q - 0.970829*p));
}

// XY 保持在同一局部基底，所有层结束后再重建 Z。
void slot_mix_nog(inout float4 base, float4 layer, float w, uint operations) {
    uint mode = (operations >> 2u) & 3u;
    if (mode == 3u) {
        return;
    }
    if (operations & 16u) {
        base.xy = mode == 0u ? lerp(base.xy, layer.xy, w) : base.xy + w * layer.xy;
    }
    if (operations & 32u) {
        base.z = lerp(base.z, mode == 0u ? layer.z : min(base.z, layer.z), w);
    }
    if (operations & 64u) {
        base.w = lerp(base.w, mode == 1u ? slot_gloss(base.w, layer.w) : layer.w, w);
    }
}

float4 slot_diffusion(float4 value, uint rgb, float gain, float thickness_gain) {
    float thickness = thickness_gain > 0.0 ? max(value.a * thickness_gain, 1.0 / 255.0) : 0.0;
    return float4((rgb != 0 ? value.rgb : value.ggg) * gain, thickness);
}

// RGB 是单位距离的吸收系数，A 是法向厚度。未启用透射时以 127 标记完全消光。
float4 slot_optical_depth(float2 uv) {
    float4 optical = float4(127.0, 127.0, 127.0, 1.0 / 255.0);
#ifdef QCODEX_TEXTURE_absorption
    float3 t = sample_absorption(uv).rgb * params.absorption_tint;
    optical.rgb = lerp(127.0.xxx, min(-log(max(t, 1e-30)) * params.density, 127.0), float3(t > 0.0));
#endif
#ifdef QCODEX_TEXTURE_optical_thickness
    optical.a = max(sample_optical_thickness(uv).a * params.optical_scale, 1.0 / 255.0);
#endif
    return optical;
}

// E8950 的普通放置标量。原点在地图空间中量化，不随相机和几何 LOD 改变。
float slot_instance_scalar(float2 origin, float4 controls, float value) {
    float2 q = round(origin * 0.25) * 4.0;
#ifdef QCODEX_TEXTURE_instance_grid
    value = sample_instance_grid_level(q * params.instance_mapping.xy + params.instance_mapping.zw, 0.0).r;
#endif
    if (value >= 0.0 && controls.y > 0.0) {
        float h = frac(52.98291778564453 * frac(dot(abs(q * controls.x), float2(0.06711056, 0.00583715))));
        value = frac(value + (h - 0.5) * controls.y);
    }
    return value;
}

#ifdef QCODEX_TEXTURE_instance_palette
// E9477 先校正查表位置，再在首层的静态 tint 和 F0 之前只调整 RGB。
float3 slot_instance_color(Surface s, float3 rgb, float mask) {
    float4 controls = params.instance_controls;
    float value = slot_instance_scalar(s.source_instance_xy, controls, params.instance_default);
    if (value < 0.0) return rgb;
    if (value > controls.w) {
        float3 sun = mul(frame.model_direction, float3(0, 0, 1));
        if (frame.light_count.w != 0u && frame.light_count.x != 0u) sun = lights[0].source.xyz;
        value = saturate(value + controls.z * 0.5 * (1.0 + dot(s.world_normal, sun)));
    }
    float3 target = sample_instance_palette_level(float2(value, 0.5), 0.0).rgb;
    if (!any(target != 0.0)) return rgb;
    float3 p = engine_source_position(s.world_position) - engine_source_position(frame.camera_exposure.xyz);
    float weight = saturate(mask * (1.0 + saturate(dot(p, p) * 5e-7 - 0.125)));
    float3 mapped = qcm_layer_tint(rgb, qcm_native_approx_sqrt(target), params.instance_center, params.instance_gain, 1u);
    return lerp(rgb, mapped, weight);
}
#endif

MaterialAttributes slot_surface(Surface s, out float4 diffusion) {
    diffusion = 0;
    float sheen = 0;
    float2 uv = slot_primary_uv(s.uv);
#ifdef QCODEX_TEXTURE_diffusion
    float4 profile = sample_diffusion(uv);
    diffusion = slot_diffusion(profile, params.diffusion_rgb, params.diffusion_gain, params.thickness_gain);
    sheen = params.sheen_gain * (params.diffusion_rgb != 0u ? 1.0 : profile.r);
#endif
    float mask = 1.0;
#ifdef QCODEX_TEXTURE_tint_mask
    mask = sample_tint_mask(uv).r;
#endif
#ifdef QCODEX_TEXTURE_color
    float4 texel = sample_color(uv);
#endif
#ifdef QCODEX_TEXTURE_instance_palette
    texel.rgb = slot_instance_color(s, texel.rgb, mask);
#endif
#ifdef QCODEX_TEXTURE_color
    float4 color = slot_color(texel, params.reflectance_word, params.tint,
                              params.tint_bias, params.nonlinear_tint, mask);
#else
    float4 color = float4(1.0, 1.0, 1.0, 0.0356144);
#endif
#ifdef QCODEX_TEXTURE_emission
    float3 emission = sample_emission(uv).rgb * params.emission_gain;
#else
    float3 emission = 0.0;
#endif
    float4 layer_weights = s.color;
#ifdef QCODEX_TEXTURE_rgb_weight
    layer_weights.rgb *= sample_rgb_weight(s.uv).rgb;
#endif
    bool has_normal = false;
    float4 packed = float4(0.0, 0.0, 1.0, 0.35);
#ifdef QCODEX_TEXTURE_normal
    cod_Nog nog = cod_decode_nog(sample_normal(uv), params.normal_word);
    float4 curve = params.gloss_curve;
    if (curve.w > 0.0) {
        nog.gloss = lerp(nog.gloss, saturate((nog.gloss - curve.y) * curve.x + curve.z), mask);
    }
    has_normal = true;
    packed = float4(nog.normal_xy, nog.ambient_occlusion, nog.gloss);
#endif

    {
        float2 coord = s.uv;
        float w = s.color.r;
#ifdef QCODEX_TEXTURE_l1_color
        slot_direct_layer(s.uv, layer_weights, params.l1_transform, params.l1_angle, params.l1_operations, coord, w);
#endif
#ifdef QCODEX_TEXTURE_l1_normal
        slot_direct_layer(s.uv, layer_weights, params.l1_transform, params.l1_angle, params.l1_operations, coord, w);
#endif
        if (w < 1.0 / 255.0) w = 0.0;
#ifdef QCODEX_TEXTURE_l1_weight
        uint op = params.l1_operations;
        float2 source_uv = slot_source_uv(s, op);
        w = slot_weight(s.color, op) * sample_l1_weight(slot_frame(s, op) < 0.0 ? s.uv : float2(0,0)).r;
#endif
#ifdef QCODEX_TEXTURE_l1_transition
        w *= slot_transition(sample_l1_transition(s.uv).r, params.l1_transition_amount,
                             params.l1_transition_curve, (op & 0x20000u) != 0u);
#endif
#ifdef QCODEX_TEXTURE_l1_weight
        coord = slot_layer_uv(s, source_uv, params.l1_transform, params.l1_angle, params.l1_view_response, w);
        // 屏幕覆盖取自游戏视图的独立遮罩，缺席时保持未激活。
        if ((op & 0x10000u) != 0u) w = 0.0;
#endif
#ifdef QCODEX_TEXTURE_l1_detail_mask
        float2 detail_uv = (op & 0x40000u) != 0u
            ? slot_detail_uv(source_uv, params.l1_detail_transform, params.l1_detail_angle) : coord;
        float detail = sample_l1_detail_mask(detail_uv).r;
        w = (op & 0x200000u) != 0u ? w * detail : slot_detail_weight(detail, w, params.l1_detail_curve);
#endif
#ifdef QCODEX_TEXTURE_l1_mask
        float red = sample_l1_mask(coord).r;
        w *= (params.l1_operations & 16384u) != 0u ? float(red > 128.0 / 255.0) : red;
#endif
#ifdef QCODEX_TEXTURE_l1_weight
        if ((op & 0x8000u) != 0u && w < 1.0 / 255.0) w = 0.0;
#endif
#ifdef QCODEX_TEXTURE_l1_emission
        float3 radiance = sample_l1_emission(coord).rgb * params.l1_emission_gain;
        if ((params.l1_operations & 3u) == 0u) emission = lerp(emission, radiance, w);
        else emission *= lerp(1.0, radiance, w);
#endif
#ifdef QCODEX_TEXTURE_l1_diffusion
        float4 layer_profile = sample_l1_diffusion(coord);
        float layer_sheen = params.l1_sheen_gain * (params.l1_diffusion_rgb != 0u ? 1.0 : layer_profile.r);
        sheen = lerp(sheen, layer_sheen, w);
        diffusion = lerp(diffusion, slot_diffusion(layer_profile,
            params.l1_diffusion_rgb, params.l1_diffusion_gain, params.l1_thickness_gain), w);
#endif
        float tint_mask = 1.0;
#ifdef QCODEX_TEXTURE_l1_tint_mask
        tint_mask = sample_l1_tint_mask(coord).r;
#endif
#ifdef QCODEX_TEXTURE_l1_color
        float4 layer = slot_color(sample_l1_color(coord), params.l1_reflectance_word,
                                  params.l1_tint, params.l1_tint_bias, (params.l1_operations >> 11u) & 3u, tint_mask);
        slot_mix_color(color, layer, w, params.l1_operations);
#endif
#ifdef QCODEX_TEXTURE_l1_normal
        cod_Nog decoded = cod_decode_nog(sample_l1_normal(coord), params.l1_normal_word);
        has_normal = true;
        slot_mix_nog(packed, float4(slot_layer_normal(s, decoded.normal_xy, params.l1_operations),
            decoded.ambient_occlusion, decoded.gloss), w, params.l1_operations);
#endif
    }

    {
        float2 coord = s.uv;
        float w = s.color.r;
#ifdef QCODEX_TEXTURE_l2_color
        slot_direct_layer(s.uv, layer_weights, params.l2_transform, params.l2_angle, params.l2_operations, coord, w);
#endif
#ifdef QCODEX_TEXTURE_l2_normal
        slot_direct_layer(s.uv, layer_weights, params.l2_transform, params.l2_angle, params.l2_operations, coord, w);
#endif
        if (w < 1.0 / 255.0) w = 0.0;
#ifdef QCODEX_TEXTURE_l2_weight
        uint op = params.l2_operations;
        float2 source_uv = slot_source_uv(s, op);
        w = slot_weight(s.color, op) * sample_l2_weight(slot_frame(s, op) < 0.0 ? s.uv : float2(0,0)).r;
#endif
#ifdef QCODEX_TEXTURE_l2_transition
        w *= slot_transition(sample_l2_transition(s.uv).r, params.l2_transition_amount,
                             params.l2_transition_curve, (op & 0x20000u) != 0u);
#endif
#ifdef QCODEX_TEXTURE_l2_weight
        coord = slot_layer_uv(s, source_uv, params.l2_transform, params.l2_angle, params.l2_view_response, w);
        // 屏幕覆盖取自游戏视图的独立遮罩，缺席时保持未激活。
        if ((op & 0x10000u) != 0u) w = 0.0;
#endif
#ifdef QCODEX_TEXTURE_l2_detail_mask
        float2 detail_uv = (op & 0x40000u) != 0u
            ? slot_detail_uv(source_uv, params.l2_detail_transform, params.l2_detail_angle) : coord;
        float detail = sample_l2_detail_mask(detail_uv).r;
        w = (op & 0x200000u) != 0u ? w * detail : slot_detail_weight(detail, w, params.l2_detail_curve);
#endif
#ifdef QCODEX_TEXTURE_l2_mask
        float red = sample_l2_mask(coord).r;
        w *= (params.l2_operations & 16384u) != 0u ? float(red > 128.0 / 255.0) : red;
#endif
#ifdef QCODEX_TEXTURE_l2_weight
        if ((op & 0x8000u) != 0u && w < 1.0 / 255.0) w = 0.0;
#endif
#ifdef QCODEX_TEXTURE_l2_emission
        float3 radiance = sample_l2_emission(coord).rgb * params.l2_emission_gain;
        if ((params.l2_operations & 3u) == 0u) emission = lerp(emission, radiance, w);
        else emission *= lerp(1.0, radiance, w);
#endif
#ifdef QCODEX_TEXTURE_l2_diffusion
        float4 layer_profile = sample_l2_diffusion(coord);
        float layer_sheen = params.l2_sheen_gain * (params.l2_diffusion_rgb != 0u ? 1.0 : layer_profile.r);
        sheen = lerp(sheen, layer_sheen, w);
        diffusion = lerp(diffusion, slot_diffusion(layer_profile,
            params.l2_diffusion_rgb, params.l2_diffusion_gain, params.l2_thickness_gain), w);
#endif
        float tint_mask = 1.0;
#ifdef QCODEX_TEXTURE_l2_tint_mask
        tint_mask = sample_l2_tint_mask(coord).r;
#endif
#ifdef QCODEX_TEXTURE_l2_color
        float4 layer = slot_color(sample_l2_color(coord), params.l2_reflectance_word,
                                  params.l2_tint, params.l2_tint_bias, (params.l2_operations >> 11u) & 3u, tint_mask);
        slot_mix_color(color, layer, w, params.l2_operations);
#endif
#ifdef QCODEX_TEXTURE_l2_normal
        cod_Nog decoded = cod_decode_nog(sample_l2_normal(coord), params.l2_normal_word);
        has_normal = true;
        slot_mix_nog(packed, float4(slot_layer_normal(s, decoded.normal_xy, params.l2_operations),
            decoded.ambient_occlusion, decoded.gloss), w, params.l2_operations);
#endif
    }

    {
        float2 coord = s.uv;
        float w = s.color.r;
#ifdef QCODEX_TEXTURE_l3_color
        slot_direct_layer(s.uv, layer_weights, params.l3_transform, params.l3_angle, params.l3_operations, coord, w);
#endif
#ifdef QCODEX_TEXTURE_l3_normal
        slot_direct_layer(s.uv, layer_weights, params.l3_transform, params.l3_angle, params.l3_operations, coord, w);
#endif
        if (w < 1.0 / 255.0) w = 0.0;
#ifdef QCODEX_TEXTURE_l3_weight
        uint op = params.l3_operations;
        float2 source_uv = slot_source_uv(s, op);
        w = slot_weight(s.color, op) * sample_l3_weight(slot_frame(s, op) < 0.0 ? s.uv : float2(0,0)).r;
#endif
#ifdef QCODEX_TEXTURE_l3_transition
        w *= slot_transition(sample_l3_transition(s.uv).r, params.l3_transition_amount,
                             params.l3_transition_curve, (op & 0x20000u) != 0u);
#endif
#ifdef QCODEX_TEXTURE_l3_weight
        coord = slot_layer_uv(s, source_uv, params.l3_transform, params.l3_angle, params.l3_view_response, w);
        // 屏幕覆盖取自游戏视图的独立遮罩，缺席时保持未激活。
        if ((op & 0x10000u) != 0u) w = 0.0;
#endif
#ifdef QCODEX_TEXTURE_l3_detail_mask
        float2 detail_uv = (op & 0x40000u) != 0u
            ? slot_detail_uv(source_uv, params.l3_detail_transform, params.l3_detail_angle) : coord;
        float detail = sample_l3_detail_mask(detail_uv).r;
        w = (op & 0x200000u) != 0u ? w * detail : slot_detail_weight(detail, w, params.l3_detail_curve);
#endif
#ifdef QCODEX_TEXTURE_l3_mask
        float red = sample_l3_mask(coord).r;
        w *= (params.l3_operations & 16384u) != 0u ? float(red > 128.0 / 255.0) : red;
#endif
#ifdef QCODEX_TEXTURE_l3_weight
        if ((op & 0x8000u) != 0u && w < 1.0 / 255.0) w = 0.0;
#endif
#ifdef QCODEX_TEXTURE_l3_emission
        float3 radiance = sample_l3_emission(coord).rgb * params.l3_emission_gain;
        if ((params.l3_operations & 3u) == 0u) emission = lerp(emission, radiance, w);
        else emission *= lerp(1.0, radiance, w);
#endif
#ifdef QCODEX_TEXTURE_l3_diffusion
        float4 layer_profile = sample_l3_diffusion(coord);
        float layer_sheen = params.l3_sheen_gain * (params.l3_diffusion_rgb != 0u ? 1.0 : layer_profile.r);
        sheen = lerp(sheen, layer_sheen, w);
        diffusion = lerp(diffusion, slot_diffusion(layer_profile,
            params.l3_diffusion_rgb, params.l3_diffusion_gain, params.l3_thickness_gain), w);
#endif
        float tint_mask = 1.0;
#ifdef QCODEX_TEXTURE_l3_tint_mask
        tint_mask = sample_l3_tint_mask(coord).r;
#endif
#ifdef QCODEX_TEXTURE_l3_color
        float4 layer = slot_color(sample_l3_color(coord), params.l3_reflectance_word,
                                  params.l3_tint, params.l3_tint_bias, (params.l3_operations >> 11u) & 3u, tint_mask);
        slot_mix_color(color, layer, w, params.l3_operations);
#endif
#ifdef QCODEX_TEXTURE_l3_normal
        cod_Nog decoded = cod_decode_nog(sample_l3_normal(coord), params.l3_normal_word);
        has_normal = true;
        slot_mix_nog(packed, float4(slot_layer_normal(s, decoded.normal_xy, params.l3_operations),
            decoded.ambient_occlusion, decoded.gloss), w, params.l3_operations);
#endif
    }

    MaterialAttributes a = (MaterialAttributes)0;
    a.diffuse = params.split_reflectance != 0u ? iw24_primary_diffuse(color.rgb, color.a) : color.rgb;
    float luminance = dot(a.diffuse, float3(0.2126, 0.7152, 0.0722));
    float3 tint = luminance > 0.0 ? a.diffuse / luminance : 0.0;
    a.sheen = 0.5 * sheen * (1.0 + tint);
    a.emission = emission;
    a.f0 = params.split_reflectance != 0u ? iw24_primary_f0(color.rgb, color.a) : color.aaa;
    bool reverse = !s.front_facing && params.backface_normal != 0u;
    a.normal = normalize(reverse ? -s.world_normal : s.world_normal);
    if (has_normal) {
        float len2 = dot(packed.xy, packed.xy);
        float z = params.folded_normal != 0u ? 1.0 - 0.6 * len2 : sqrt(saturate(1.0 - len2));
        // 原切线框架保持不变，在局部空间分别处理背面 XY 与 Z 的符号。
        float2 xy = reverse && params.backface_normal == 2u ? -packed.xy : packed.xy;
        a.normal = mat_apply_normal(s, normalize(float3(xy, reverse ? -z : z)), 1.0);
    }
    a.occlusion = packed.z;
    a.roughness = 1.0 - saturate(packed.w);
    a.opacity = params.extinction_mode != 0u && params.unit_coverage_weight == 0u ? saturate(s.color.a) : 1.0;
#ifdef QCODEX_TEXTURE_coverage
    if (params.use_coverage != 0u) {
        a.opacity = slot_opacity(uv, s.color.a, s.model_position);
    }
#endif
    return a;
}

MaterialAttributes evaluate_material(Surface s) {
    float4 unused;
    return slot_surface(s, unused);
}

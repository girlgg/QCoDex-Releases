// requires: qcm_character_values, qcm_character_local
// Source: PSda2f938bcbf4b00bfbc405d42c9d96a5f23b41eb37953565c813d3ca5d73c749.
// Scope: its executed unit first layer, MAYHEM prefix.z15/16 clear and17 set, direct
// four-cell normal/AO atlas, RGB MFP and sampled thickness. The provider owns
// source qualification, native source27 values, samples and object-frame inputs.
// This library does not select a programme or replace a missing source value.

/** @brief 原生四权重与取样门；权重保留符号及总和，不逐项裁剪或预归一化。 */
struct qcm_Da2fAtlasPlan {
    float4 weights;
    float sum;
    float residual;
    float2 uv[4];
    bool enabled;
    bool valid;
};

/** @brief 同一层的独立输出；transport_presence 与屏幕发布 presence 不混用。 */
struct qcm_Da2fLocal {
    qcm_CharacterLocal layer;
    float3 mean_free_path;
    float thickness;
    float3 diffuse;
    float3 f0;
    float3 transport_base;
    float transport_presence;
    float publishing_presence;
    bool valid;
};

/** @brief 两条原生角度投影；调用方继续消费各自的照明、可见性和 Fresnel 项。 */
struct qcm_Da2fTransportProjection {
    float3 view;
    float3 light;
    bool valid;
};

/**
 * @brief da2f 当前 basic 颜色/S/G/N/AO 叶；本源 tint-mask 位关闭，原操作数为 1。
 * @param[in] rotation 真实本层 UV/法线旋转的两行，不由 object-frame 或缺失值推定。
 */
qcm_CharacterLocal qcm_da2f_layer_local(float4 colour, float4 normal,
    uint tint_word, uint s_word, uint g_word, uint luminance_word, float4 rotation) {
    return qcm_character_basic_local(colour, normal, tint_word,
        s_word, g_word, luminance_word, rotation, 1.0);
}

/** @brief 保留原 UV 加法后乘半，不取 frac、saturate 或修改单元边界。 */
float2 qcm_da2f_atlas_uv(float2 layer_uv, uint cell) {
    return (layer_uv + float2(float(cell & 1u), float(cell >> 1u))) * 0.5;
}

/**
 * @brief 在访问 atlas 之前求原生门与四个坐标。
 * @note weights 必须来自真实 VS uniform/per-vertex Load4 路径；零初始化的
 *       失败输出仅由 valid 标记，不可当作原生四权重。
 */
qcm_Da2fAtlasPlan qcm_da2f_atlas_plan(float2 layer_uv, float4 weights) {
    qcm_Da2fAtlasPlan result = (qcm_Da2fAtlasPlan)0;
    result.weights = weights;
    result.valid = qcm_character_finite2(layer_uv) && qcm_character_finite4(weights);
    precise float first_sum = weights.y + weights.x;
    precise float second_sum = first_sum + weights.z;
    precise float sum = second_sum + weights.w;
    precise float residual = saturate(1.0 - sum);
    result.sum = sum;
    result.residual = residual;
    result.valid = result.valid && qcm_character_finite(first_sum)
        && qcm_character_finite(second_sum) && qcm_character_finite(sum)
        && qcm_character_finite(residual);
    // Keep the actual saturated residual test. sum>0 is not equivalent after
    // float rounding, and no per-component positive-domain assumption is made.
    for (uint cell = 0u; cell < 4u; ++cell) {
        result.uv[cell] = qcm_da2f_atlas_uv(layer_uv, cell);
        result.valid = result.valid && qcm_character_finite2(result.uv[cell]);
    }
    result.enabled = result.valid && residual < 1.0;
    return result;
}

/** @brief 原 atlas GA 八面体叶；不把这次归一化当作四权重归一化。 */
float3 qcm_da2f_atlas_normal(float4 sampled) {
    precise float g = sampled.g * 2.0 + -1.0;
    precise float a = sampled.a * 2.0 + -1.0;
    precise float x = (g + a) * 0.5;
    precise float y = (g - a) * 0.5;
    precise float z = (1.0 - abs(x)) - abs(y);
    precise float3 decoded = float3(x, y, z);
    return decoded * rsqrt(dot(decoded, decoded));
}

/**
 * @brief 折叠本层的原生 MAYHEM Nxy/AO；不改 C、S、G、MFP 或厚度。
 * @param[in] sampled 仅 plan.enabled 时需要的四个真实 R12/s11 样本。
 */
qcm_CharacterLocal qcm_da2f_atlas_fold(qcm_CharacterLocal base,
    qcm_Da2fAtlasPlan plan, float4 sampled[4]) {
    if (!plan.valid) {
        return qcm_character_local_failure(qcm_character_NONFINITE);
    }
    if (!plan.enabled) {
        return base;
    }
    precise float2 normal_sum = float2(0.0, 0.0);
    precise float occlusion_sum = 0.0;
    for (uint cell = 0u; cell < 4u; ++cell) {
        if (!qcm_character_finite4(sampled[cell])) {
            return qcm_character_local_failure(qcm_character_NONFINITE);
        }
        precise float3 normal = qcm_da2f_atlas_normal(sampled[cell]);
        normal_sum += normal.xy * plan.weights[cell];
        occlusion_sum += plan.weights[cell] * sampled[cell].b;
        if (!qcm_character_finite3(normal) || !qcm_character_finite2(normal_sum)
            || !qcm_character_finite(occlusion_sum)) {
            return qcm_character_local_failure(qcm_character_NONFINITE);
        }
    }
    precise float inverse = 1.0 / max(plan.sum, 1.0);
    base.normal_xy = base.normal_xy * plan.residual + normal_sum * inverse;
    base.visibility_b = base.visibility_b * plan.residual + occlusion_sum * inverse;
    if (!qcm_character_finite2(base.normal_xy) || !qcm_character_finite(base.visibility_b)) {
        return qcm_character_local_failure(qcm_character_NONFINITE);
    }
    return base;
}

/** @brief 真正的材质漫反射 C/S 分离，禁止从最终光栅 RGB 反求。 */
float3 qcm_da2f_material_diffuse(float3 colour, float reflectance) {
    precise float metal = saturate(reflectance + -0.10000000149011612)
        * 1.1111111640930176;
    return saturate(saturate(1.0 - metal) * colour);
}

/** @brief da2f 自身的 RGB Fresnel F0 分离，保留原 S 的 min 分支。 */
float3 qcm_da2f_material_f0(float3 colour, float reflectance) {
    precise float metal = saturate(reflectance + -0.10000000149011612)
        * 1.1111111640930176;
    precise float dielectric = min(reflectance, 0.10000000149011612);
    return saturate(metal * colour + dielectric);
}

/** @brief 原 RGB MFP 与采样厚度；byte2/scale 已由提供方从真实本层输入取得。 */
float4 qcm_da2f_mfp_thickness(float4 sampled, uint mfp_byte2, float thickness_scale) {
    precise float scale = float(mfp_byte2) * 0.007843137718737125;
    return float4(sampled.rgb * scale,
        max(sampled.a * thickness_scale, 0.003921568859368563));
}

/** @brief PS4803..4846 的单通道核；保留原两指数及求和次序。 */
float qcm_da2f_transport_base_lane(float diffuse_colour, float mean_free_path, float thickness) {
    precise float offset = diffuse_colour + -0.33000001311302185;
    precise float squared = offset * offset;
    precise float fourth = squared * squared;
    float q = (fourth * 100.0 + 3.5) / max(mean_free_path, 0.00006103515625);
    precise float first_scale = thickness * -1.4426950216293335;
    precise float second_scale = thickness * -0.48089835047721863;
    precise float first_argument = q * first_scale;
    precise float second_argument = q * second_scale;
    precise float response = exp2(second_argument) * 0.75 + exp2(first_argument) * 0.25;
    return response;
}

/** @brief 原生 B 的角度幂；B=0 的 exp2(log2(0)*positive)=0 端点不加 floor。 */
float qcm_da2f_transport_project_lane(float base, float path_cosine) {
    float inverse = 1.0 / max(path_cosine, 0.0010000000474974513);
    return max(exp2(log2(base) * inverse), 0.0);
}

/**
 * @brief 当前 da2f 单层局部组合入口，直接消费 atlas、RGB MFP 与厚度核。
 * @note 不含原生 overlay/实例替换或完整主灯响应；当前 provider source27 门
 *       继续拒绝缺来源调用。mfp_byte2=12、thickness_scale=7 是目标真实记录值，
 *       不是这里为缺失来源补出的默认值。
 */
qcm_Da2fLocal qcm_da2f_local_current(qcm_CharacterLocal base,
    qcm_Da2fAtlasPlan plan, float4 atlas_samples[4], float4 mfp_sample,
    uint mfp_byte2, float thickness_scale) {
    qcm_Da2fLocal result = (qcm_Da2fLocal)0;
    result.layer = qcm_da2f_atlas_fold(base, plan, atlas_samples);
    float4 material = qcm_da2f_mfp_thickness(mfp_sample, mfp_byte2, thickness_scale);
    result.mean_free_path = material.rgb;
    result.thickness = material.a;
    result.diffuse = qcm_da2f_material_diffuse(base.layer_rgb, base.alpha_scalar2149);
    result.f0 = qcm_da2f_material_f0(base.layer_rgb, base.alpha_scalar2149);
    result.transport_base = float3(
        qcm_da2f_transport_base_lane(result.diffuse.r, material.r, material.a),
        qcm_da2f_transport_base_lane(result.diffuse.g, material.g, material.a),
        qcm_da2f_transport_base_lane(result.diffuse.b, material.b, material.a));
    // These are different proven unit-first recurrence events. In particular,
    // EXEC16-clear screen publishing does not remove material transport.
    result.transport_presence = 1.0;
    result.publishing_presence = 0.0;
    result.valid = result.layer.computed == 1u && result.layer.issues == 0u
        && mfp_byte2 <= 255u && qcm_character_finite4(mfp_sample)
        && qcm_character_finite(thickness_scale) && qcm_character_finite4(material)
        && qcm_character_finite3(result.diffuse) && qcm_character_finite3(result.f0)
        && qcm_character_finite3(result.transport_base);
    return result;
}

/** @brief 从真实本层样本、常量和四权重计划直达完整局部组合值。 */
qcm_Da2fLocal qcm_da2f_material_current(float4 colour, float4 normal,
    uint tint_word, uint s_word, uint g_word, uint luminance_word, float4 rotation,
    qcm_Da2fAtlasPlan plan, float4 atlas_samples[4], float4 mfp_sample,
    uint mfp_byte2, float thickness_scale) {
    qcm_CharacterLocal base = qcm_da2f_layer_local(colour, normal,
        tint_word, s_word, g_word, luminance_word, rotation);
    return qcm_da2f_local_current(base, plan, atlas_samples, mfp_sample,
        mfp_byte2, thickness_scale);
}

/**
 * @brief 保留 Nv 与 abs(raw NdotL) 的独立原生门；未合成未恢复的照明。
 * @note 当前目标 prefix.y bit22 关闭，两条分支均原样 carry B。门开启时的
 *       单通道幂已独立核验；调用方仍须传真实光源分支的门，不能只检查材质位。
 */
qcm_Da2fTransportProjection qcm_da2f_transport_project(
    qcm_Da2fLocal local, float view_cosine, float raw_light_cosine,
    bool view_projection_enabled, bool light_projection_enabled) {
    qcm_Da2fTransportProjection result = (qcm_Da2fTransportProjection)0;
    result.view = local.transport_base;
    result.light = local.transport_base;
    result.valid = local.valid;
    if (view_projection_enabled) {
        result.view = float3(
            qcm_da2f_transport_project_lane(local.transport_base.r, view_cosine),
            qcm_da2f_transport_project_lane(local.transport_base.g, view_cosine),
            qcm_da2f_transport_project_lane(local.transport_base.b, view_cosine));
        result.valid = result.valid && qcm_character_finite(view_cosine)
            && qcm_character_finite3(result.view);
    }
    if (light_projection_enabled) {
        float light_cosine = abs(raw_light_cosine);
        result.light = float3(
            qcm_da2f_transport_project_lane(local.transport_base.r, light_cosine),
            qcm_da2f_transport_project_lane(local.transport_base.g, light_cosine),
            qcm_da2f_transport_project_lane(local.transport_base.b, light_cosine));
        result.valid = result.valid && qcm_character_finite(raw_light_cosine)
            && qcm_character_finite3(result.light);
    }
    return result;
}

/**
 * @brief da2f 自身的两个照明累加量，不由最终 HDR 反求。
 * @note diffuse_coefficient 在原 primary 路径最终与 Cd 相乘；non_diffuse
 *       包含镜面及其它独立项。这里不重命名为原游戏完整光源或 ray BSDF。
 */
struct qcm_Da2fLightResponse {
    float3 diffuse_coefficient;
    float3 non_diffuse;
    bool valid;
};

/**
 * @brief 原 sample-light 的 bit22-clear 消费者：保留真实背向 B 系数。
 * @param[in] directional 原 13044 的正向角度/可见性项，不是 abs(NdotL)。
 * @param[in] diffuse_fit 原 13119..13121 的 RGB fit，包含本源实际启用项。
 * @param[in] analytic_distribution 原 13565：各 lobe 的 DV 经各自灯宽修正
 *            再按 0.15 混合。不得把灯宽因子当作材质固有量或 ray 权重。
 * @param[in] fresnel 原 13211..13213 已选定的真实 RGB Fresnel。
 * @note 提供方必须核 prefix.y bit22 关闭；其它分支的 13397/98/99 不等价。
 *       所有参数均是明确 producer 的语义边界，本函数不补原生 frame 默认值。
 */
qcm_Da2fLightResponse qcm_da2f_direct_coefficients_current(
    qcm_Da2fLocal local, qcm_Da2fTransportProjection projection,
    float raw_light_cosine, float directional, float3 diffuse_fit,
    float light_diffuse_remainder, float side_grazing_weight, float3 side_rgb,
    float analytic_distribution, float3 fresnel, float view_multiscatter) {
    qcm_Da2fLightResponse result = (qcm_Da2fLightResponse)0;
    result.valid = local.valid && projection.valid
        && qcm_character_finite(raw_light_cosine) && qcm_character_finite(directional)
        && qcm_character_finite3(diffuse_fit) && qcm_character_finite(light_diffuse_remainder)
        && qcm_character_finite(side_grazing_weight) && qcm_character_finite3(side_rgb)
        && qcm_character_finite(analytic_distribution) && qcm_character_finite3(fresnel)
        && qcm_character_finite(view_multiscatter) && qcm_character_finite3(projection.light);
    if (!result.valid) {
        return result;
    }
    precise float remain = 1.0 - side_grazing_weight;
    precise float back_cosine = saturate(-raw_light_cosine);
    precise float3 back = projection.light * back_cosine;
    precise float diffuse_scale = (light_diffuse_remainder * directional) * remain;
    result.diffuse_coefficient = back + diffuse_scale * diffuse_fit;
    precise float magnitude = remain * analytic_distribution;
    precise float3 single = magnitude * fresnel;
    precise float3 multi = (view_multiscatter * local.f0) * single;
    precise float3 reflected = (multi + single) + side_grazing_weight * side_rgb;
    result.non_diffuse = reflected * directional;
    result.valid = qcm_character_finite3(result.diffuse_coefficient)
        && qcm_character_finite3(result.non_diffuse);
    return result;
}

/** @brief 原 12768..12779 的 view B 调制；与背向 direct 项独立。 */
float3 qcm_da2f_view_transport_modulation(qcm_Da2fLocal local,
    qcm_Da2fTransportProjection projection, float side_grazing_weight,
    float view_diffuse_remainder) {
    precise float remain = 1.0 - side_grazing_weight;
    precise float energy = remain * view_diffuse_remainder;
    precise float3 transmitted = projection.view * energy;
    return (transmitted + -1.0) * local.transport_presence + 1.0;
}

/**
 * @brief 原 direct channel cap 先于 presence；不反向推断原光源物理单位。
 * @param[in] incident 已由调用方提供的实际光源 RGB（原 12969..12971）。
 * @param[in] visibility 原 13015..13017 独立 RGB 可见性。
 */
qcm_Da2fLightResponse qcm_da2f_apply_light(qcm_Da2fLightResponse response,
    float3 incident, float3 visibility, float transport_presence) {
    response.valid = response.valid && qcm_character_finite3(incident)
        && qcm_character_finite3(visibility) && qcm_character_finite(transport_presence);
    if (!response.valid) {
        return response;
    }
    precise float3 illumination = incident * visibility;
    response.diffuse_coefficient = min(response.diffuse_coefficient * illumination, 32255.0)
        * transport_presence;
    response.non_diffuse = min(response.non_diffuse * illumination, 32255.0)
        * transport_presence;
    response.valid = qcm_character_finite3(response.diffuse_coefficient)
        && qcm_character_finite3(response.non_diffuse);
    return response;
}

/**
 * @brief 非 monochrome、原 primary 合并开启分支的 Cd 两次平方根消费。
 * @note 原 15299/15300..15362/15474..15489 的运算顺序与 caps 保留。
 *       response 必须是已累加的同帧两通道；不会补 scene/SG/emission 等缺项。
 */
float3 qcm_da2f_primary_rgb(qcm_Da2fLightResponse response,
    float3 diffuse_colour, float instance_gain) {
    precise float3 coefficient = instance_gain * response.diffuse_coefficient;
    precise float3 non_diffuse = instance_gain * response.non_diffuse;
    precise float3 root_colour = sqrt(diffuse_colour);
    precise float3 d0 = min(coefficient * root_colour, 32255.0);
    precise float3 other = min(non_diffuse, 32255.0);
    return other + d0 * root_colour;
}

/** @brief 自身 direct 数学组合入口；明确的语义 producer 继续由调用方供应。 */
qcm_Da2fLightResponse qcm_da2f_direct_current(
    qcm_Da2fLocal local, qcm_Da2fTransportProjection projection,
    float raw_light_cosine, float directional, float3 diffuse_fit,
    float light_diffuse_remainder, float side_grazing_weight, float3 side_rgb,
    float analytic_distribution, float3 fresnel, float view_multiscatter,
    float3 incident, float3 visibility) {
    qcm_Da2fLightResponse response = qcm_da2f_direct_coefficients_current(
        local, projection, raw_light_cosine, directional, diffuse_fit,
        light_diffuse_remainder, side_grazing_weight, side_rgb,
        analytic_distribution, fresnel, view_multiscatter);
    return qcm_da2f_apply_light(response, incident, visibility, local.transport_presence);
}

// requires: qcm_skin_sss
// Current FF25 MP screen resolve PS764, numerical core only.
// DXBC SHA256 764ed1a383d234cd8aa45fb96d80db1e6db8c1da9505da4562fcfe310c39f6ad.
// Only CDF, inverse CDF and depth rejection reuse the eight independently
// matched qcm_skin_sss roots. No F586 caller, grid or normalization is reused.
// All result payloads require issues==0. Zeros on failure are transport only.
// The caller owns resource/view/lease qualification and must propagate failure.

/** @brief 当前 764 的显式逻辑格点；sample_index 为真实相位，不能替换常数 2。
 * @note logical_extent / inverse_extent 对应同帧 cb2[7].xy / .zw。
 * 工作台单采样合同可显式提供两倍物理尺寸及相位 0；这不证明原生单采样选择。
 * 物理尺寸、相位数量和实际 Texture2D / Texture2DMS 类型由调用方分别核验。
 */
struct qcm_MfpResolveGrid {
    uint2 logical_extent;
    float2 inverse_extent;
    uint2 physical_pixel;
    uint sample_index;
};

/** @brief 调用方明确提供的采样数、半径及深度拒绝尺度；不内置原生 CVar 值。 */
struct qcm_MfpResolveControls {
    float sample_count;
    float radius_scale;
    float depth_rejection_scale;
};

/** @brief 已从真实线性 RGBA8_UNORM / RG8_UNORM 视图加载的量化 P/G。
 * @note P.rgb 是 sqrt(C)，P.a / G.xy 是 halfM；不能传未量化浮点附件冒充。
 */
struct qcm_MfpResolveProfile {
    float4 p;
    float2 g;
};

/** @brief 单个中心样本的数值状态；深度和投影宽度使用一致的来源单位。
 * @note enabled 仅表示原始 G 字节门，不表示整条执行链已具备资格。
 */
struct qcm_MfpResolveState {
    uint issues;
    bool enabled;
    uint2 logical_extent;
    float2 center_uv;
    float center_depth;
    float3 sqrt_color;
    float3 mfp;
    float3 shape;
    float2 inverse_projection;
    float3 inner_mass;
    float3 interval_mass;
    float3 channel_probability;
    uint sample_count;
    float inverse_count;
    float depth_inverse;
};

/** @brief 未饱和深度 UV、原始整数 diffuse 地址及拒绝前权重。
 * @note diffuse_sample 恒为源程序实际的 0；中心加载仍用实际 sample_index。
 * 深度适配器须明确说明与原生编码深度 SampleLevel(LOD=1) 的差异。
 * zero_contribution为true时仅weight与该标记有效，调用方必须跳过坐标和资源读取。
 */
struct qcm_MfpResolveSample {
    uint issues;
    bool zero_contribution;
    float2 depth_uv;
    uint2 diffuse_pixel;
    uint diffuse_sample;
    float3 weight;
};

/** @brief 按原循环顺序累计 A / WB / W0；count 只核验调用方完整遍历。 */
struct qcm_MfpResolveAccumulation {
    uint issues;
    uint count;
    float3 weighted_diffuse;
    float3 rejected_weight;
    float3 ideal_weight;
};

/** @brief 当前数值核的独立 diffuse；原始 RT0 分离和合成由实际 pass 负责。 */
struct qcm_MfpResolveResult {
    uint issues;
    bool enabled;
    float3 diffuse;
};

// PS %70..82, %109..111. The literal two and phase bits are source operations.
uint2 qcm_mfp_resolve_full_pixel(qcm_MfpResolveGrid grid) {
    return uint2((grid.physical_pixel.x << 1u) | (grid.sample_index & 1u),
        (grid.physical_pixel.y << 1u) + (grid.sample_index >> 1u));
}

/** @brief 返回实际使用的 q0 噪声地址；phase 是明确提供的 scene41.z 等价量。
 * @note 保留 float/int 转换及 fmod；不把 phase 默认为 frame ordinal，也不替换纹理。
 */
uint qcm_mfp_resolve_noise_address(qcm_MfpResolveGrid grid, float phase, out int3 address) {
    address = int3(0, 0, 0);
    uint2 full_pixel = qcm_mfp_resolve_full_pixel(grid);
    // The source fptosi requires a representable rounded float coordinate.
    if (grid.sample_index > 3u || any(grid.physical_pixel > 0x3fffffffu)
        || any(float2(full_pixel) >= 2147483648.0)
        || !qcm_skin_sss_finite(phase) || phase < 0.0) {
        return qcm_skin_sss_issue_coordinate;
    }
    precise float2 pixel_float = float2(int2(float2(full_pixel)));
    address = int3(int2(fmod(pixel_float, 128.0)), uint(fmod(phase, 64.0)));
    return 0u;
}

/** @brief 从当前量化附件、正深度、真实相机 tanHalfFov 和显式控制量准备数值核。
 * @param[in] positive_depth 已解释为正值的中心深度；不解析 native37.y 私有编码。
 * @param[in] tan_half_fov 实际相机横纵半视场角正切，不采用常量或画质推断。
 */
qcm_MfpResolveState qcm_mfp_resolve_prepare(qcm_MfpResolveProfile profile,
    qcm_MfpResolveGrid grid, float positive_depth, float2 tan_half_fov,
    qcm_MfpResolveControls controls) {
    qcm_MfpResolveState result = (qcm_MfpResolveState)0;
    result.logical_extent = grid.logical_extent;
    if (!qcm_skin_sss_finite4(profile.p) || !qcm_skin_sss_finite2(profile.g)
        || any(profile.p < 0.0) || any(profile.p > 1.0)
        || any(profile.g < 0.0) || any(profile.g > 1.0)) {
        result.issues = qcm_skin_sss_issue_typed_sample;
        return result;
    }
    uint2 full_pixel = qcm_mfp_resolve_full_pixel(grid);
    if (any(grid.logical_extent == 0u) || grid.sample_index > 3u
        || any(grid.physical_pixel > 0x3fffffffu)
        || any(float2(grid.logical_extent) >= 2147483648.0)
        || any(full_pixel >= grid.logical_extent)
        || !qcm_skin_sss_finite2(grid.inverse_extent) || any(grid.inverse_extent <= 0.0)) {
        result.issues = qcm_skin_sss_issue_coordinate;
        return result;
    }
    precise float2 center = float2(full_pixel) + 0.5;
    result.center_uv = grid.inverse_extent * center;
    result.enabled = max(profile.g.x, profile.g.y) >= asfloat(0x3b808081u);
    if (!result.enabled) {
        return result;
    }
    if (!qcm_skin_sss_finite(positive_depth) || positive_depth <= 0.0
        || !qcm_skin_sss_finite2(tan_half_fov) || any(tan_half_fov <= 0.0)
        || !qcm_skin_sss_finite(controls.sample_count)
        || !qcm_skin_sss_finite(controls.radius_scale)
        || !qcm_skin_sss_finite(controls.depth_rejection_scale)) {
        result.issues = qcm_skin_sss_issue_footprint;
        return result;
    }
    result.center_depth = positive_depth;
    result.sqrt_color = profile.p.rgb;
    // PS %232..269: fourth power and both source denominator clamps.
    precise float3 mfp = max(asfloat(0x38d1b717u), float3(profile.p.a, profile.g) * 2.0);
    result.mfp = mfp;
    precise float3 color = profile.p.rgb * profile.p.rgb;
    precise float3 centered_color = color + asfloat(0xbea8f5c3u);
    precise float3 square = centered_color * centered_color;
    precise float3 fourth = square * square;
    precise float3 numerator = fourth * 100.0 + 3.5;
    precise float3 shape = numerator / max(mfp, asfloat(0x38800000u));
    result.shape = shape;
    precise float2 projection = tan_half_fov * positive_depth;
    precise float2 inverse_projection = 1.0 / projection;
    result.inverse_projection = inverse_projection;
    precise float area = grid.inverse_extent.y * grid.inverse_extent.x;
    precise float projected_area_x = area * projection.x;
    precise float projected_area = projected_area_x * projection.y;
    precise float inner_radius = sqrt(projected_area) * 0.5;
    precise float outer_radius = controls.radius_scale * projection.x;
    qcm_skin_sss_RGB inner = qcm_skin_sss_cdf(shape, inner_radius);
    qcm_skin_sss_RGB outer = qcm_skin_sss_cdf(shape, outer_radius);
    result.issues = inner.issues | outer.issues;
    if (result.issues != 0u) {
        return result;
    }
    precise float3 inner_mass = saturate(inner.rgb);
    precise float3 interval_mass = saturate(min(1.0, outer.rgb) - inner_mass);
    result.inner_mass = inner_mass;
    result.interval_mass = interval_mass;
    precise float sum_rg = mfp.y + mfp.x;
    precise float sum_mfp = sum_rg + mfp.z;
    precise float3 channel_probability = sum_mfp > asfloat(0x38d1b717u)
        ? mfp / sum_mfp : float3(asfloat(0x3eaaaaabu), asfloat(0x3eaaaaabu), asfloat(0x3eaaaaabu));
    result.channel_probability = channel_probability;
    precise float max_interval = max(result.interval_mass.x,
        max(result.interval_mass.y, result.interval_mass.z));
    precise float count_value = max_interval * controls.sample_count;
    // Source fptoui and signed sitofp / nuw nsw loop have this admitted domain.
    if (!qcm_skin_sss_finite(count_value) || count_value < 0.0 || count_value >= 2147483648.0
        || !qcm_skin_sss_finite3(shape) || !qcm_skin_sss_finite2(result.inverse_projection)
        || !qcm_skin_sss_finite2(result.center_uv)) {
        result.issues = qcm_skin_sss_issue_conversion;
        return result;
    }
    result.sample_count = uint(count_value);
    precise float inverse_count = result.sample_count != 0u ? 1.0 / float(result.sample_count) : 0.0;
    result.inverse_count = inverse_count;
    precise float max_mfp = max(mfp.x, max(mfp.y, mfp.z));
    precise float depth_scale = max_mfp * controls.depth_rejection_scale;
    precise float depth_inverse = depth_scale > asfloat(0x38d1b717u) ? 1.0 / depth_scale : 0.0;
    result.depth_inverse = depth_inverse;
    if (!qcm_skin_sss_finite(depth_scale) || !qcm_skin_sss_finite(result.depth_inverse)) {
        result.issues = qcm_skin_sss_issue_depth;
    }
    return result;
}

/** @brief 生成第 index 个原始邻点及权重；noise 是来源 q0 的实际 R8_UNORM 样本。
 * @note 不修补 inverse-CDF 端点，不双线性采样 diffuse，不把邻点 sample 改为当前相位。
 */
qcm_MfpResolveSample qcm_mfp_resolve_sample(qcm_MfpResolveState state, uint index, float noise) {
    qcm_MfpResolveSample result = (qcm_MfpResolveSample)0;
    result.issues = state.issues;
    if (result.issues != 0u) {
        return result;
    }
    if (!state.enabled || index >= state.sample_count) {
        result.issues = qcm_skin_sss_issue_inactive_call;
        return result;
    }
    if (!qcm_skin_sss_finite(noise) || noise < 0.0 || noise > 1.0) {
        result.issues = qcm_skin_sss_issue_noise;
        return result;
    }
    precise float index_float = float(int(index));
    precise float golden = index_float * asfloat(0x3fcf1bbdu);
    precise float angle = (frac(golden) + noise) * asfloat(0x40c90fdbu);
    precise float selector = frac(golden + noise);
    precise float cumulative_rg = state.channel_probability.y + state.channel_probability.x;
    uint channel = selector < state.channel_probability.x ? 0u : (selector < cumulative_rg ? 1u : 2u);
    precise float stratum = (index_float + noise) * state.inverse_count;
    precise float radial_mass = stratum * state.interval_mass[channel];
    precise float remaining_mass = 1.0 - state.inner_mass[channel];
    precise float inverse_argument = remaining_mass - radial_mass;
    // Current764 %422=+0 -> %442=+Inf -> %449/454/459=+0;
    // %478=0, %481 selects0, and %527/529/531 are exactly+0.
    // Its resource coordinates are nonfinite but contribute no weight in the
    // finite nonnegative D0 / finite positive-depth domain. Do not invent a
    // finite radius or repair the actual R8 noise / inverse-CDF argument.
    if (asuint(inverse_argument) == 0u) {
        result.zero_contribution = true;
        return result;
    }
    qcm_skin_sss_Scalar radius = qcm_skin_sss_inverse_cdf(inverse_argument, state.shape[channel]);
    result.issues = radius.issues;
    if (result.issues != 0u) {
        return result;
    }
    precise float ra = radius.value * asfloat(0xbfb8aa3bu);
    precise float rb = radius.value * asfloat(0xbef6384fu);
    precise float3 exp_a = exp2(ra * state.shape);
    precise float3 exp_b = exp2(rb * state.shape);
    precise float3 exponent_sum = exp_b + exp_a;
    precise float3 inverse_mass = select(state.interval_mass > 0.0, 1.0 / state.interval_mass, 0.0);
    precise float3 density_q = exponent_sum * state.shape;
    precise float3 density = density_q * asfloat(0x3d22f983u);
    precise float3 normalized_density = density * inverse_mass;
    precise float pdf = dot(state.channel_probability, normalized_density);
    precise float inverse_pdf = pdf > 0.0 ? 1.0 / pdf : 0.0;
    precise float2 direction = float2(cos(angle), sin(angle));
    precise float2 inverse_projected_direction = direction * state.inverse_projection;
    precise float2 displacement = inverse_projected_direction * radius.value;
    precise float2 depth_uv = displacement + state.center_uv;
    result.depth_uv = depth_uv;
    if (!qcm_skin_sss_finite2(depth_uv)) {
        result.issues = qcm_skin_sss_issue_coordinate;
        return result;
    }
    precise float2 diffuse_full_float = saturate(result.depth_uv) * float2(state.logical_extent);
    uint2 diffuse_full = min(uint2(diffuse_full_float), state.logical_extent - 1u);
    result.diffuse_pixel = diffuse_full >> 1u;
    result.diffuse_sample = 0u;
    precise float per_sample = state.inverse_count * asfloat(0x3d22f983u);
    precise float inverse_pdf_per_sample = inverse_pdf * per_sample;
    precise float3 weight_q = inverse_pdf_per_sample * state.shape;
    precise float3 weight = weight_q * exponent_sum;
    result.weight = weight;
    if (!qcm_skin_sss_finite(pdf) || !qcm_skin_sss_finite3(result.weight) || any(result.weight < 0.0)) {
        result.issues = qcm_skin_sss_issue_pdf;
    }
    return result;
}

/** @brief 初始化源程序的九个零累积器；不是材质、深度或控制量默认值。 */
qcm_MfpResolveAccumulation qcm_mfp_resolve_begin() {
    return (qcm_MfpResolveAccumulation)0;
}

/** @brief 当前764端点的零贡献迭代；保留原九项加零及count+1，不消费未定义坐标。
 * @note 只接受sample明确标记的零权重；不把任意inverse失败改成成功。
 */
qcm_MfpResolveAccumulation qcm_mfp_resolve_zero_step(qcm_MfpResolveState state,
    qcm_MfpResolveAccumulation accumulation, qcm_MfpResolveSample sample_value) {
    accumulation.issues |= state.issues | sample_value.issues;
    if (accumulation.issues != 0u) {
        return accumulation;
    }
    if (!state.enabled || !sample_value.zero_contribution || any(sample_value.weight != 0.0)
        || accumulation.count >= state.sample_count) {
        accumulation.issues = qcm_skin_sss_issue_inactive_call;
        return accumulation;
    }
    precise float3 weighted_diffuse = 0.0 + accumulation.weighted_diffuse;
    precise float3 rejected_weight = 0.0 + accumulation.rejected_weight;
    precise float3 ideal_weight = 0.0 + accumulation.ideal_weight;
    accumulation.weighted_diffuse = weighted_diffuse;
    accumulation.rejected_weight = rejected_weight;
    accumulation.ideal_weight = ideal_weight;
    accumulation.count += 1u;
    return accumulation;
}

/** @brief 累加实际 D0 邻点及已解释正深度；调用顺序必须与原 index 循环一致。 */
qcm_MfpResolveAccumulation qcm_mfp_resolve_accumulate(qcm_MfpResolveState state,
    qcm_MfpResolveAccumulation accumulation, qcm_MfpResolveSample sample_value,
    float3 sample_diffuse, float positive_neighbor_depth) {
    accumulation.issues |= state.issues | sample_value.issues;
    if (accumulation.issues != 0u) {
        return accumulation;
    }
    if (!state.enabled || sample_value.zero_contribution || accumulation.count >= state.sample_count
        || !qcm_skin_sss_finite3(sample_diffuse) || any(sample_diffuse < 0.0)
        || !qcm_skin_sss_finite(positive_neighbor_depth) || positive_neighbor_depth <= 0.0) {
        accumulation.issues = qcm_skin_sss_issue_accumulation;
        return accumulation;
    }
    qcm_skin_sss_Scalar rejection = qcm_skin_sss_depth_rejection(
        state.center_depth, positive_neighbor_depth, state.depth_inverse);
    accumulation.issues = rejection.issues;
    if (accumulation.issues != 0u) {
        return accumulation;
    }
    precise float3 rejected = rejection.value * sample_value.weight;
    precise float3 weighted = rejected * sample_diffuse;
    precise float3 weighted_diffuse = weighted + accumulation.weighted_diffuse;
    precise float3 rejected_weight = rejected + accumulation.rejected_weight;
    precise float3 ideal_weight = sample_value.weight + accumulation.ideal_weight;
    accumulation.weighted_diffuse = weighted_diffuse;
    accumulation.rejected_weight = rejected_weight;
    accumulation.ideal_weight = ideal_weight;
    accumulation.count += 1u;
    if (!qcm_skin_sss_finite3(accumulation.weighted_diffuse)
        || !qcm_skin_sss_finite3(accumulation.rejected_weight)
        || !qcm_skin_sss_finite3(accumulation.ideal_weight)) {
        accumulation.issues = qcm_skin_sss_issue_accumulation;
    }
    return accumulation;
}

/** @brief 当前 764 尾部；分母过小回退真实 center_diffuse，N=0 仍走质量区间运算。
 * @note 不调用旧 normalize，不提前把 N=0 替换成无条件中心值。
 */
qcm_MfpResolveResult qcm_mfp_resolve_finish(qcm_MfpResolveState state,
    qcm_MfpResolveAccumulation accumulation, float3 center_diffuse) {
    qcm_MfpResolveResult result = (qcm_MfpResolveResult)0;
    result.issues = state.issues | accumulation.issues;
    result.enabled = state.enabled;
    if (result.issues != 0u) {
        return result;
    }
    if (!qcm_skin_sss_finite3(center_diffuse) || any(center_diffuse < 0.0)
        || accumulation.count != state.sample_count) {
        result.issues = qcm_skin_sss_issue_accumulation;
        return result;
    }
    if (!state.enabled) {
        result.diffuse = center_diffuse;
        return result;
    }
    precise float3 scale = select(accumulation.ideal_weight > asfloat(0x38d1b717u),
        state.interval_mass / accumulation.ideal_weight, 0.0);
    precise float3 denominator = scale * accumulation.rejected_weight;
    precise float3 normalized = accumulation.weighted_diffuse / denominator;
    precise float3 mean = select(denominator > asfloat(0x38d1b717u), normalized, center_diffuse);
    precise float3 inner_diffuse = state.inner_mass * center_diffuse;
    precise float3 interval_diffuse = mean * state.interval_mass;
    precise float3 numerator = interval_diffuse + inner_diffuse;
    precise float3 mass = state.interval_mass + state.inner_mass;
    precise float3 quotient = numerator / mass;
    result.diffuse = select(mass > asfloat(0x38d1b717u), quotient, 0.0);
    if (!qcm_skin_sss_finite3(result.diffuse)) {
        result.issues = qcm_skin_sss_issue_accumulation;
    }
    return result;
}

// requires: qcm_skin_sss
// Current FF25 MP44fec MFP publication, not the old F586 write rule.
// PS SHA256 44fecabeae0e189c5c24802b9997de1840b7b84c3d33af1251b203926c87c753.
// No resources, native CVar defaults, source37 depth decode or frame policy.
// issues!=0 means that no output value/address may be consumed.

/** @brief 已解释到当前原式边界的材质输入，不把最终受光 RGB 当作 C。
 * @note native_color 对应 PS5398..5400；mfp 对应4841..4843，presence 对应3540。
 * aggregate_wet 对应独立循环2475，不是 opacity、天气混合量或 layer0 标志。
 * 无 scene 请求只有在提供方明确建立同一语义边界后才可传 local fold 的 diffuse。
 */
struct qcm_MfpPublishMaterial {
    float3 native_color;
    float3 mfp;
    float presence;
    float aggregate_wet;
};

/** @brief 同一实际光栅帧的尺度与明确 controls；不含推断的原生当前配置。
 * @note reciprocal_clip_w 是源坐标实际 SV_Position.w；不是正深度或欧氏距离。
 * inverse_logical_width 对应 source3.z，tan_y_times_aspect 对应 scene147.z。
 * n 与 b 以原 CPU producer 的 float(n*b) 构造 scene286.y；不采用注册默认值。
 */
struct qcm_MfpPublishFrame {
    float reciprocal_clip_w;
    float inverse_logical_width;
    float tan_y_times_aspect;
    float n;
    float b;
};

/** @brief 原 u6/u7 量化前载荷与实际写入谓词。
 * @note g 始终写入，包括关闭时的0；p 仅在 write_p 为真时写入，不能擅自清零。
 * p/g 随后必须写真实线性 RGBA8_UNORM/RG8_UNORM 附件完成硬件量化。
 * publish_128 对应6440。此 PS 的3647.bit7经所有构造路径证明恒0，故它也是
 * 原12099中的唯一bit7来源；其余调试/通道/最终输出门仍由实际 pass 处理。
 * sqrt_color 保持未UNORM量化的sqrt(C)，供原11975..77对应的D0乘数；不能从
 * 随后Load(P).rgb反取这个值。它在不写P时也有效。
 */
struct qcm_MfpPublishResult {
    uint issues;
    bool write_p;
    uint publish_128;
    float3 sqrt_color;
    float4 p;
    float2 g;
};

/** @brief 逐式执行当前6387..6452，返回发布谓词及量化前 P/G。
 * @note 保留 bit-affine 倒数，不替换为1/max(M)；保留逐RGB最小半M和湿润门。
 * 范围为有限、非负来源 M/C 及正透视投影尺度，不修补浮点异常或填补缺失输入。
 */
qcm_MfpPublishResult qcm_mfp_publish(qcm_MfpPublishMaterial material,
    qcm_MfpPublishFrame frame) {
    qcm_MfpPublishResult result = (qcm_MfpPublishResult)0;
    if (!qcm_skin_sss_finite3(material.native_color) || any(material.native_color < 0.0)
        || !qcm_skin_sss_finite3(material.mfp) || any(material.mfp < 0.0)
        || !qcm_skin_sss_finite(material.presence) || material.presence < 0.0
        || !qcm_skin_sss_finite(material.aggregate_wet)) {
        result.issues = qcm_skin_sss_issue_typed_sample;
        return result;
    }
    if (!qcm_skin_sss_finite(frame.reciprocal_clip_w) || frame.reciprocal_clip_w <= 0.0
        || !qcm_skin_sss_finite(frame.inverse_logical_width) || frame.inverse_logical_width <= 0.0
        || !qcm_skin_sss_finite(frame.tan_y_times_aspect) || frame.tan_y_times_aspect <= 0.0
        || !qcm_skin_sss_finite(frame.n) || !qcm_skin_sss_finite(frame.b)) {
        result.issues = qcm_skin_sss_issue_footprint;
        return result;
    }
    precise float3 m = material.mfp * material.presence;
    precise float peak = max(m.x, max(m.y, m.z));
    if (!qcm_skin_sss_finite3(m)) {
        result.issues = qcm_skin_sss_issue_nonfinite;
        return result;
    }
    // PS6396..6398 is signed bit arithmetic, not a floating reciprocal.
    precise float reciprocal_peak = asfloat(2129859010 - asint(peak));
    precise float clip_scaled = frame.reciprocal_clip_w * asfloat(0x3fe02757u);
    precise float pixel_scaled = clip_scaled * frame.inverse_logical_width;
    precise float projection_scaled = pixel_scaled * frame.tan_y_times_aspect;
    precise float q = projection_scaled * reciprocal_peak;
    precise float first_exponent = q * asfloat(0xbfb8aa3bu);
    precise float second_exponent = q * asfloat(0xbef6384fu);
    precise float first = exp2(first_exponent) * 0.25;
    precise float second = exp2(second_exponent) * 0.75;
    precise float response = saturate(second + first);
    precise float counted_response = frame.n * response;
    precise float n_times_b = frame.n * frame.b;
    precise float residual = 1.0 - n_times_b;
    precise float scale = saturate(residual + counted_response);
    precise float3 scaled_m = scale * m;
    precise float scaled_peak = max(scaled_m.x, max(scaled_m.y, scaled_m.z));
    bool positive = scaled_peak > 0.0;
    bool wet = material.aggregate_wet >= 1.0;
    bool publish = !wet && positive;
    if (!qcm_skin_sss_finite(q) || !qcm_skin_sss_finite(first_exponent)
        || !qcm_skin_sss_finite(second_exponent) || !qcm_skin_sss_finite(n_times_b)
        || !qcm_skin_sss_finite(counted_response) || !qcm_skin_sss_finite3(scaled_m)) {
        result.issues = qcm_skin_sss_issue_nonfinite;
        return result;
    }
    precise float3 half_m = 0.0;
    if (publish) {
        precise float3 half_scaled = scaled_m * 0.5;
        half_m = max(half_scaled, asfloat(0x3b808081u));
    }
    result.write_p = publish;
    result.publish_128 = publish ? 128u : 0u;
    precise float3 sqrt_color = sqrt(material.native_color);
    result.sqrt_color = sqrt_color;
    result.g = half_m.yz;
    if (publish) {
        result.p = float4(sqrt_color, half_m.x);
    }
    return result;
}

/** @brief 仅计算原 u6/u7 的实际整数写地址，纹理绑定及 extent 由真实调用方核验。
 * @param[in] source_position 原 SV_Position.xy，不先截断成 uint pixel。
 * @param[in] scale source146.x；原式在 float 乘法后才转换到 uint。
 * @param[in] negative_log2_scale source146.y；保持 uint(-y)&31 的实际移位规则。
 * @param[in] sample_index 实际 SV_SampleIndex，不推断 native session 的 sample route。
 */
uint qcm_mfp_publish_address(float2 source_position, float scale,
    float negative_log2_scale, uint sample_index, out uint3 address) {
    address = uint3(0u, 0u, 0u);
    if (!qcm_skin_sss_finite2(source_position) || any(source_position < 0.0)
        || !qcm_skin_sss_finite(scale) || scale < 1.0
        || !qcm_skin_sss_finite(negative_log2_scale)) {
        return qcm_skin_sss_issue_coordinate;
    }
    precise float2 scaled = scale * source_position;
    precise float shift_float = -negative_log2_scale;
    if (!qcm_skin_sss_finite2(scaled) || any(scaled >= 4294967296.0)
        || shift_float < 0.0 || shift_float >= 4294967296.0) {
        return qcm_skin_sss_issue_conversion;
    }
    uint2 scaled_pixel = uint2(scaled);
    uint shift = uint(shift_float) & 31u;
    address = uint3(scaled_pixel >> shift, sample_index);
    return 0u;
}

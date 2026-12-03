// requires: qcm_skin_sss
// Explicit source-local workbench frame adapter. These inputs are actual
// QCoDex camera/model/recording values, never observed native scene constants.

static const uint qcm_mfp_status_owner = 1u;
static const uint qcm_mfp_status_d0_valid = 2u;
static const uint qcm_mfp_status_selected = 1u << 24u;
static const uint qcm_mfp_status_resolve_invalid = 0x80000000u;
static const uint qcm_mfp_issue_frame = 8192u;
static const uint qcm_mfp_issue_missing_donor = 16384u;
static const uint qcm_mfp_issue_status = 32768u;
static const uint qcm_mfp_issue_sample_contract = 65536u;
static const uint qcm_mfp_issue_depth_adapter = 131072u;

/** @brief 同一实际工作台帧的已解释尺度、透视FOV、远平面及显式phase策略。
 * @note source_scale单位为display/source；主调用方限定均匀model尺度与对称透视相机。
 * far_source_depth只由实际inverseVP远平面解释，绝不填静态远值。
 */
struct qcm_MfpWorkbenchFrame {
    uint issues;
    float source_scale;
    float2 tan_half_fov;
    float far_source_depth;
    float phase;
};

/** @brief status按物理像素固定保留4个真实sample位置，单采样只使用第0项。 */
uint qcm_mfp_status_index(uint2 pixel, uint sample_index, uint physical_width) {
    return (pixel.y * physical_width + pixel.x) * 4u + sample_index;
}

/** @brief 只读取producer问题；bit24是选中状态，顶6位是独立resolve结果。 */
uint qcm_mfp_source_issues(uint status) {
    return (status & 0x02fffffcu) >> 2u;
}

/** @brief 保存首个实际resolve问题的bit编号+1；不向邻点传播resolve失败。
 * @note producer问题占bits2..23与25，选中状态占bit24，resolve问题编号占26..30，bit31为失败。
 */
uint qcm_mfp_resolve_issue_status(uint issues) {
    return qcm_mfp_status_resolve_invalid | ((firstbitlow(issues) + 1u) << 26u);
}

/** @brief 将实际1/4sample深度图的子格位置与sample ID关联，不改变核的literal2格点。
 * @note 调用前必须已核验sample_count为1/4且sample_index在范围内。
 */
uint2 qcm_mfp_sample_depth_pixel(uint2 pixel, uint sample_index, uint sample_count) {
    uint2 shape = engine_sample_grid_shape(sample_count);
    return pixel * shape + uint2(sample_index % shape.x, sample_index / shape.x);
}

/** @brief 从实际frame矩阵和record序号构造工作台adapter；失败的payload不可使用。
 * @param[in] phase_policy 必须是显式策略1；原生scene41.z当前值没有在此被观测。
 */
qcm_MfpWorkbenchFrame qcm_mfp_workbench_frame(uint phase_policy) {
    qcm_MfpWorkbenchFrame result = (qcm_MfpWorkbenchFrame)0;
    if (phase_policy != 1u) {
        result.issues = qcm_mfp_issue_frame;
        return result;
    }
    precise float scale = length(engine_column4(frame.model, 0u).xyz);
    precise float view_w = length(frame.view_projection[3].xyz);
    precise float view_x = length(frame.view_projection[0].xyz);
    precise float view_y = length(frame.view_projection[1].xyz);
    if (!qcm_skin_sss_finite(scale) || scale <= 0.0
        || !qcm_skin_sss_finite(view_w) || view_w <= 0.0
        || !qcm_skin_sss_finite(view_x) || view_x <= 0.0
        || !qcm_skin_sss_finite(view_y) || view_y <= 0.0) {
        result.issues = qcm_mfp_issue_frame;
        return result;
    }
    result.source_scale = scale;
    result.tan_half_fov = float2(view_w / view_x, view_w / view_y);
    precise float4 far_h = mul(frame.inverse_view_projection, float4(0.0, 0.0, 0.0, 1.0));
    if (!qcm_skin_sss_finite4(far_h) || far_h.w == 0.0) {
        result.issues = qcm_mfp_issue_frame;
        return result;
    }
    precise float3 far_world = far_h.xyz / far_h.w;
    precise float positive_far = engine_view_depth(far_world);
    precise float far_source = positive_far / scale;
    if (!qcm_skin_sss_finite3(far_world) || !qcm_skin_sss_finite(far_source) || far_source <= 0.0
        || !qcm_skin_sss_finite2(result.tan_half_fov) || any(result.tan_half_fov <= 0.0)) {
        result.issues = qcm_mfp_issue_frame;
        return result;
    }
    result.far_source_depth = far_source;
    // Explicit policy1 retains the complete origin hash even though the
    // current recorder supplies the actual full-viewport origin(0,0).
    precise float ordinal = float(frame.frame_sequence.x & 4095u);
    precise float origin_x = float(frame.frame_sequence.z * 2u) * 8192454.5;
    precise float origin_y = float(frame.frame_sequence.w * 2u) * 1516171.875;
    precise float origin_sum = origin_x + origin_y;
    precise float origin_phase = frac(origin_sum) * 575485.3125;
    result.phase = ordinal + origin_phase;
    if (!qcm_skin_sss_finite(result.phase)) {
        result.issues = qcm_mfp_issue_frame;
    }
    return result;
}

/** @brief 正display view-depth转source长度；仅exact FLT_MAX无覆盖值用实际远平面替换。 */
qcm_skin_sss_Scalar qcm_mfp_workbench_source_depth(qcm_MfpWorkbenchFrame adapter, float display_depth) {
    qcm_skin_sss_Scalar result = {adapter.issues, 0.0};
    if (result.issues != 0u) {
        return result;
    }
    if (asuint(display_depth) == 0x7f7fffffu) {
        result.value = adapter.far_source_depth;
        return result;
    }
    if (!qcm_skin_sss_finite(display_depth) || display_depth <= 0.0) {
        result.issues = qcm_mfp_issue_depth_adapter;
        return result;
    }
    result.value = display_depth / adapter.source_scale;
    if (!qcm_skin_sss_finite(result.value) || result.value <= 0.0) {
        result.issues = qcm_mfp_issue_depth_adapter;
    }
    return result;
}

/** @brief 既有无效shader输入的显式占位色；只用于非零issue，不是材质fallback。 */
float4 qcm_mfp_issue_colour(uint issues) {
    bool missing = (issues & (qcm_skin_sss_issue_missing_input | qcm_mfp_issue_missing_donor)) != 0u;
    return float4(missing ? float3(1.0, 0.45, 0.05) : float3(1.0, 0.08, 0.8), 1.0);
}

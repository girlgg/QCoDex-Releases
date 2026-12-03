// requires: qcm_mfp_workbench
// Prefix reads actual per-sample positive display depth. No owner coverage is
// required yet. Exactly-uncovered depth uses the actual camera far plane;
// every actual sample is converted to source length before averaging.

/** @brief 物理分辨率正深度准备；邻域采用本工作台的平均sample、linear LOD0适配。 */
[numthreads(8, 8, 1)]
void cs_mfp_positive_depth(uint3 gid : SV_DispatchThreadID) {
    uint2 extent = engine_preparation_extent.viewport.xy;
    if (any(gid.xy >= extent)) {
        return;
    }
    uint samples = frame.light_count.z;
    qcm_MfpWorkbenchFrame adapter = qcm_mfp_workbench_frame(preparation_params.preview_mfp_phase_policy);
    uint issues = adapter.issues;
    uint width, height, depth_width, depth_height, status_count, status_stride;
    engine_preparation_mfp_half_depth.GetDimensions(width, height);
    engine_scene_sample_depth.GetDimensions(depth_width, depth_height);
    engine_preparation_mfp_status.GetDimensions(status_count, status_stride);
    if (any(engine_preparation_extent.grid.xy != extent) || any(extent == 0u)
        || any(frame.viewport.xy != extent) || (samples != 1u && samples != 4u)
        || width != extent.x || height != extent.y
        || status_stride != 4u || status_count / 4u != extent.x * extent.y || (status_count & 3u) != 0u
        || !qcm_skin_sss_finite4(preparation_params.preview_mfp_controls)) {
        issues |= qcm_mfp_issue_sample_contract;
    }
    uint2 shape = engine_sample_grid_shape(samples);
    if (any(uint2(depth_width, depth_height) != extent * shape)) {
        issues |= qcm_mfp_issue_sample_contract;
    }
    precise float average_depth = 0.0;
    if (issues == 0u) {
        for (uint sample_index = 0u; sample_index < samples; ++sample_index) {
            uint2 depth_pixel = qcm_mfp_sample_depth_pixel(gid.xy, sample_index, samples);
            float display_depth = engine_scene_sample_depth.Load(int3(depth_pixel, 0)).r;
            qcm_skin_sss_Scalar depth = qcm_mfp_workbench_source_depth(adapter, display_depth);
            issues |= depth.issues;
            if (issues != 0u) {
                break;
            }
            // Divide each term before adding so finite large depths do not
            // overflow merely because the sample count is four.
            precise float term = depth.value / float(samples);
            average_depth = average_depth + term;
        }
        if (!qcm_skin_sss_finite(average_depth) || average_depth <= 0.0) {
            issues |= qcm_mfp_issue_depth_adapter;
        }
    }
    if (gid.x < width && gid.y < height) {
        engine_preparation_mfp_half_depth[gid.xy] = issues == 0u ? average_depth : 0.0;
    }
    // Invalid zero depth is diagnostic transport only. Root's owner/MRT
    // writers preserve these high bits when adding their low status flags.
    if (issues != 0u && status_stride == 4u) {
        for (uint sample_index = 0u; sample_index < 4u; ++sample_index) {
            uint word = qcm_mfp_status_index(gid.xy, sample_index, extent.x);
            if (word < status_count) {
                InterlockedOr(engine_preparation_mfp_status[word], issues << 2u);
            }
        }
    }
}

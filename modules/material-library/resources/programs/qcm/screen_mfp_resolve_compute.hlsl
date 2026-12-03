// requires: qcm_mfp_resolve, qcm_mfp_workbench
// Four actual MRTs: nonDiffuse/full normal, D0, typed RGBA8 P, typed RG8 G.
// Generated engine_load_accumulation_target_N selects real Texture2D or
// Texture2DMS declarations for the current frame, never an MS alias of 1sample.

uint mfp_resolve_resources(uint2 extent, uint samples) {
    uint issues = 0u;
    uint3 a = engine_accumulation_target_0_dimensions();
    uint3 b = engine_accumulation_target_1_dimensions();
    uint3 c = engine_accumulation_target_2_dimensions();
    uint3 d = engine_accumulation_target_3_dimensions();
    uint count, stride, depth_w, depth_h, depth_mips, scene_w, scene_h;
    engine_preparation_mfp_status.GetDimensions(count, stride);
    engine_preparation_mfp_half_depth.GetDimensions(0u, depth_w, depth_h, depth_mips);
    engine_scene_sample_depth.GetDimensions(scene_w, scene_h);
    if (any(extent == 0u) || any(engine_preparation_extent.grid.xy != extent)
        || any(frame.viewport.xy != extent) || (samples != 1u && samples != 4u)
        || any(a.xy != extent) || a.z != samples || any(b != a) || any(c != a) || any(d != a)
        || stride != 4u || count / 4u != extent.x * extent.y || (count & 3u) != 0u
        || depth_w != extent.x || depth_h != extent.y || depth_mips != 1u
        || any(uint2(scene_w, scene_h) != extent * engine_sample_grid_shape(samples))) {
        issues |= qcm_mfp_issue_sample_contract;
    }
    uint4 depth_view = engine_preparation_mfp_half_depth_view_info();
    uint4 output_view = engine_preparation_mfp_resolved_view_info();
    if (any(depth_view.xy != extent) || depth_view.z != 1u || depth_view.w != 1u
        || any(output_view.xy != extent) || output_view.z != 4u || output_view.w != 1u) {
        issues |= qcm_skin_sss_issue_missing_input;
    }
    uint noise_w, noise_h, noise_layers, noise_mips;
    engine_resolve_mfp_noise_texture.GetDimensions(0u, noise_w, noise_h, noise_layers, noise_mips);
    uint4 noise_view = engine_resolve_mfp_noise_view_info();
    if (noise_w != 128u || noise_h != 128u || noise_layers != 64u || noise_mips != 1u
        || any(noise_view.xy != uint2(128u, 128u)) || noise_view.z != 64u || noise_view.w != 1u
        || !engine_resolve_mfp_noise_is_resident() || !engine_resolve_mfp_noise_has_source_mip(0u)) {
        issues |= qcm_skin_sss_issue_missing_input;
    }
    return issues;
}

/** @brief 邻点只取真实D0 sample0；无donor的有覆盖场景不得冒充清零diffuse。 */
uint mfp_resolve_neighbor(uint2 pixel, uint samples, uint width, out float3 diffuse) {
    diffuse = 0.0;
    uint status;
    // Resolve may concurrently OR bit31 into this same word. Read atomically
    // without changing it, then discard that independently written bit.
    InterlockedOr(engine_preparation_mfp_status[qcm_mfp_status_index(pixel, 0u, width)], 0u, status);
    uint issues = qcm_mfp_source_issues(status);
    if (issues != 0u) {
        return issues;
    }
    if ((status & qcm_mfp_status_d0_valid) == 0u) {
        uint2 depth_pixel = qcm_mfp_sample_depth_pixel(pixel, 0u, samples);
        float actual_depth = engine_scene_sample_depth.Load(int3(depth_pixel, 0)).r;
        if (asuint(actual_depth) != 0x7f7fffffu) {
            return qcm_mfp_issue_missing_donor;
        }
        // This is the explicit empty-scene RT1 clear policy, verified by the
        // real loaded value. It is not a missing material donor fallback.
        diffuse = engine_load_accumulation_target_1(pixel, 0u).rgb;
        if (!qcm_skin_sss_finite3(diffuse) || any(diffuse != 0.0)) {
            return qcm_mfp_issue_status;
        }
        return 0u;
    }
    diffuse = engine_load_accumulation_target_1(pixel, 0u).rgb;
    if (!qcm_skin_sss_finite3(diffuse) || any(diffuse < 0.0)) {
        return qcm_skin_sss_issue_accumulation;
    }
    return 0u;
}

/** @brief 每个owner真实sample调用当前纯核；无P分支直接保留target0的正常颜色。 */
float4 mfp_resolve_owner(uint2 pixel, uint sample_index, uint samples,
    uint status, qcm_MfpWorkbenchFrame adapter, out uint issues) {
    issues = qcm_mfp_source_issues(status);
    float3 non_diffuse = engine_load_accumulation_target_0(pixel, sample_index).rgb;
    if (!qcm_skin_sss_finite3(non_diffuse) || any(non_diffuse < 0.0)) {
        issues |= qcm_skin_sss_issue_accumulation;
    }
    float2 g = engine_load_accumulation_target_3(pixel, sample_index).rg;
    if (!qcm_skin_sss_finite2(g) || any(g < 0.0) || any(g > 1.0)) {
        issues |= qcm_skin_sss_issue_typed_sample;
    }
    if (issues != 0u) {
        return qcm_mfp_issue_colour(issues);
    }
    if ((status & qcm_mfp_status_d0_valid) == 0u) {
        issues = qcm_mfp_issue_missing_donor;
        return qcm_mfp_issue_colour(issues);
    }
    if (max(g.x, g.y) < asfloat(0x3b808081u)) {
        return float4(non_diffuse, 1.0);
    }
    qcm_MfpResolveProfile profile;
    profile.p = engine_load_accumulation_target_2(pixel, sample_index);
    profile.g = g;
    uint2 extent = engine_preparation_extent.viewport.xy;
    qcm_MfpResolveGrid grid;
    grid.logical_extent = extent * 2u;
    grid.inverse_extent = 1.0 / float2(grid.logical_extent);
    grid.physical_pixel = pixel;
    grid.sample_index = sample_index;
    uint2 center_depth_pixel = qcm_mfp_sample_depth_pixel(pixel, sample_index, samples);
    qcm_skin_sss_Scalar center_depth = qcm_mfp_workbench_source_depth(adapter,
        engine_scene_sample_depth.Load(int3(center_depth_pixel, 0)).r);
    issues |= center_depth.issues;
    if (issues != 0u) {
        return qcm_mfp_issue_colour(issues);
    }
    qcm_MfpResolveControls controls;
    controls.sample_count = resolve_params.preview_mfp_controls.x;
    controls.radius_scale = resolve_params.preview_mfp_controls.z;
    controls.depth_rejection_scale = resolve_params.preview_mfp_controls.w;
    qcm_MfpResolveState state = qcm_mfp_resolve_prepare(profile, grid,
        center_depth.value, adapter.tan_half_fov, controls);
    issues |= state.issues;
    int3 noise_address;
    issues |= qcm_mfp_resolve_noise_address(grid, adapter.phase, noise_address);
    if (issues != 0u) {
        return qcm_mfp_issue_colour(issues);
    }
    float noise = engine_resolve_mfp_noise_texture.Load(int4(noise_address, 0)).r;
    qcm_MfpResolveAccumulation accumulation = qcm_mfp_resolve_begin();
    for (uint index = 0u; index < state.sample_count; ++index) {
        qcm_MfpResolveSample sample_value = qcm_mfp_resolve_sample(state, index, noise);
        issues |= sample_value.issues;
        if (issues != 0u) {
            break;
        }
        if (sample_value.zero_contribution) {
            accumulation = qcm_mfp_resolve_zero_step(state, accumulation, sample_value);
            issues |= accumulation.issues;
            if (issues != 0u) {
                break;
            }
            continue;
        }
        float3 neighbor_diffuse;
        issues |= mfp_resolve_neighbor(sample_value.diffuse_pixel, samples, extent.x, neighbor_diffuse);
        float neighbor_depth = engine_preparation_mfp_half_depth.SampleLevel(
            engine_preparation_mfp_depth_sampler, sample_value.depth_uv, 0.0).r;
        if (!qcm_skin_sss_finite(neighbor_depth) || neighbor_depth <= 0.0) {
            issues |= qcm_mfp_issue_depth_adapter;
        }
        if (issues != 0u) {
            break;
        }
        accumulation = qcm_mfp_resolve_accumulate(state, accumulation, sample_value,
            neighbor_diffuse, neighbor_depth);
        issues |= accumulation.issues;
        if (issues != 0u) {
            break;
        }
    }
    if (issues != 0u) {
        return qcm_mfp_issue_colour(issues);
    }
    float3 center_diffuse = engine_load_accumulation_target_1(pixel, sample_index).rgb;
    qcm_MfpResolveResult result = qcm_mfp_resolve_finish(state, accumulation, center_diffuse);
    issues |= result.issues;
    if (issues != 0u) {
        return qcm_mfp_issue_colour(issues);
    }
    precise float3 composed = non_diffuse + result.diffuse * profile.p.rgb;
    if (!qcm_skin_sss_finite3(composed)) {
        issues |= qcm_skin_sss_issue_accumulation;
        return qcm_mfp_issue_colour(issues);
    }
    return float4(composed, 1.0);
}

/** @brief 每物理像素独立处理真实1/4sample，四层全部覆盖写以免沿用旧帧值。 */
[numthreads(8, 8, 1)]
void cs_mfp_resolve(uint3 gid : SV_DispatchThreadID) {
    uint2 extent = engine_preparation_extent.viewport.xy;
    if (any(gid.xy >= extent)) {
        return;
    }
    uint output_w, output_h, output_layers, status_count, status_stride;
    engine_preparation_mfp_resolved.GetDimensions(output_w, output_h, output_layers);
    engine_preparation_mfp_status.GetDimensions(status_count, status_stride);
    if (gid.x >= output_w || gid.y >= output_h) {
        return;
    }
    uint samples = frame.light_count.z;
    qcm_MfpWorkbenchFrame adapter = qcm_mfp_workbench_frame(resolve_params.preview_mfp_phase_policy);
    uint common_issues = adapter.issues | mfp_resolve_resources(extent, samples);
    if (!qcm_skin_sss_finite4(resolve_params.preview_mfp_controls)) {
        common_issues |= qcm_skin_sss_issue_nonfinite;
    }
    for (uint sample_index = 0u; sample_index < min(output_layers, 4u); ++sample_index) {
        float4 source = 0.0;
        uint word = qcm_mfp_status_index(gid.xy, sample_index, extent.x);
        if (sample_index < samples && word < status_count) {
            uint status;
            InterlockedOr(engine_preparation_mfp_status[word], 0u, status);
            if ((status & qcm_mfp_status_owner) != 0u) {
                uint issues = common_issues | qcm_mfp_source_issues(status);
                if (issues == 0u) {
                    source = mfp_resolve_owner(gid.xy, sample_index, samples, status, adapter, issues);
                    if (issues == 0u && (status & qcm_mfp_status_selected) != 0u) {
                        // The same linear-HDR highlight as engine_highlight,
                        // applied after diffusion. Alpha remains the owner bit.
                        source.rgb = lerp(source.rgb,float3(1.0,0.45,0.04),0.24);
                    }
                } else {
                    source = qcm_mfp_issue_colour(issues);
                }
                if (issues != 0u) {
                    // Neighbors consume producer D0, not this pixel's resolve
                    // result. Keep their input issues immutable during dispatch.
                    InterlockedOr(engine_preparation_mfp_status[word], qcm_mfp_resolve_issue_status(issues));
                }
            }
        } else if (sample_index < samples) {
            source = qcm_mfp_issue_colour(qcm_mfp_issue_sample_contract);
        }
        engine_preparation_mfp_resolved[uint3(gid.xy, sample_index)] = source;
    }
}

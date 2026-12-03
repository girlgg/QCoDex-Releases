// requires: qcm_mask_color_scalar
// Native ace2 coverage operations with file-owned UV operands.
// Compose after unchanged qcm_mask.wgsl and qcm_mask_color_scalar.wgsl.
// No resources, entry point, derivatives, native buffer lookup, defaults or role writes.
// Provided/qualified endpoints permit explicitly labelled original-semantic PREVIEW.
// They never establish original GPU capture or original live heap/SamplerState/quad.
// Every caller must require computed==1u && issues==0u before consuming payloads.

struct qcm_mask96_Origin { bool provided; uint value; bool qualified; };
qcm_mask96_Origin qcm_mask96_Origin_make(bool provided, uint value, bool qualified) { qcm_mask96_Origin result_struct = {provided, value, qualified}; return result_struct; }struct qcm_mask96_ProfileInputs {
    qcm_mask_BoolInput file_record;
    qcm_mask_WordsInput r8;
    qcm_mask_WordsInput r85;
    qcm_mask_WordsInput r86;
    qcm_mask_WordsInput r88;
    qcm_mask_WordsInput r89;
    qcm_mask_WordsInput r95;
};
qcm_mask96_ProfileInputs qcm_mask96_ProfileInputs_make(qcm_mask_BoolInput file_record, qcm_mask_WordsInput r8, qcm_mask_WordsInput r85, qcm_mask_WordsInput r86, qcm_mask_WordsInput r88, qcm_mask_WordsInput r89, qcm_mask_WordsInput r95) { qcm_mask96_ProfileInputs result_struct = {file_record, r8, r85, r86, r88, r89, r95}; return result_struct; }struct qcm_mask96_Profile {
    uint issues; uint computed; uint r8_x; uint r8_y; uint selector;
    uint uv_scale_angle; uint uv_offset;
    uint execution; uint4 r86; uint4 r88; uint4 r89; uint4 r95;
};
qcm_mask96_Profile qcm_mask96_Profile_make(uint issues, uint computed, uint r8_x, uint r8_y, uint selector, uint uv_scale_angle, uint uv_offset, uint execution, uint4 r86, uint4 r88, uint4 r89, uint4 r95) { qcm_mask96_Profile result_struct = {issues, computed, r8_x, r8_y, selector, uv_scale_angle, uv_offset, execution, r86, r88, r89, r95}; return result_struct; }struct qcm_mask96_ColorInputs {
    // 0 missing; 1 uniform original VS producer; 2 original center endpoint.
    qcm_mask_U32Input route;
    qcm_mask96_Origin origin;
    // Original PS P228 %68, exact word after t24 indirections; not material raw.
    qcm_mask_U32Input dynamic_word;
    qcm_mask96_Origin dynamic_origin;
    qcm_mask_color_VertexInputs vertex;
    qcm_mask_BoolInput identical_producer_across_primitive;
    qcm_mask_ScalarInput center;
    qcm_mask_BoolInput center_endpoint_qualified;
    qcm_mask_BoolInput original_center_interpolation;
};
qcm_mask96_ColorInputs qcm_mask96_ColorInputs_make(qcm_mask_U32Input route, qcm_mask96_Origin origin, qcm_mask_U32Input dynamic_word, qcm_mask96_Origin dynamic_origin, qcm_mask_color_VertexInputs vertex, qcm_mask_BoolInput identical_producer_across_primitive, qcm_mask_ScalarInput center, qcm_mask_BoolInput center_endpoint_qualified, qcm_mask_BoolInput original_center_interpolation) { qcm_mask96_ColorInputs result_struct = {route, origin, dynamic_word, dynamic_origin, vertex, identical_producer_across_primitive, center, center_endpoint_qualified, original_center_interpolation}; return result_struct; }struct qcm_mask96_PlanInputs {
    // Each category: origin1 authored original semantics, origin2 current-preview
    // producer. qualification includes same-fragment/quad association, never native.
    qcm_mask96_Origin varying_origin;
    qcm_mask96_Origin frame_origin;
    qcm_mask96_Origin derivative_origin;
    qcm_mask_Vec2Input texcoords;
    qcm_mask_BoolInput pre_vs_texcoords_qualified;
    qcm_mask_ScalarInput scene504_w_time;
    qcm_mask_Vec3Input ip_xyw;
    qcm_mask_BoolInput original_ip_qualified;
    qcm_mask_Vec2Input camera6_xy;
    qcm_mask_ScalarInput camera7_x;
    qcm_mask_ScalarInput scene39_z;
    qcm_mask_ScalarInput scene39_w;
    qcm_mask_Vec2Input fine_dx;
    qcm_mask_Vec2Input fine_dy;
    qcm_mask_BoolInput fine_derivatives_qualified;
    qcm_mask_ScalarInput camera7_z;
    qcm_mask_U32Input raw_camera7_w;
    qcm_mask_U32Input actual_frame_sample_count;
    qcm_mask96_Origin sample_count_origin;
};
qcm_mask96_PlanInputs qcm_mask96_PlanInputs_make(qcm_mask96_Origin varying_origin, qcm_mask96_Origin frame_origin, qcm_mask96_Origin derivative_origin, qcm_mask_Vec2Input texcoords, qcm_mask_BoolInput pre_vs_texcoords_qualified, qcm_mask_ScalarInput scene504_w_time, qcm_mask_Vec3Input ip_xyw, qcm_mask_BoolInput original_ip_qualified, qcm_mask_Vec2Input camera6_xy, qcm_mask_ScalarInput camera7_x, qcm_mask_ScalarInput scene39_z, qcm_mask_ScalarInput scene39_w, qcm_mask_Vec2Input fine_dx, qcm_mask_Vec2Input fine_dy, qcm_mask_BoolInput fine_derivatives_qualified, qcm_mask_ScalarInput camera7_z, qcm_mask_U32Input raw_camera7_w, qcm_mask_U32Input actual_frame_sample_count, qcm_mask96_Origin sample_count_origin) { qcm_mask96_PlanInputs result_struct = {varying_origin, frame_origin, derivative_origin, texcoords, pre_vs_texcoords_qualified, scene504_w_time, ip_xyw, original_ip_qualified, camera6_xy, camera7_x, scene39_z, scene39_w, fine_dx, fine_dy, fine_derivatives_qualified, camera7_z, raw_camera7_w, actual_frame_sample_count, sample_count_origin}; return result_struct; }struct qcm_mask96_Plan {
    uint issues; uint computed;
    qcm_mask_Address address; qcm_mask_Taps taps;
    qcm_mask_color_CenterScalar color;
};
qcm_mask96_Plan qcm_mask96_Plan_make(uint issues, uint computed, qcm_mask_Address address, qcm_mask_Taps taps, qcm_mask_color_CenterScalar color) { qcm_mask96_Plan result_struct = {issues, computed, address, taps, color}; return result_struct; }struct qcm_mask96_ViewInputs {
    // Bound shader dimensions and source mip correspondence come from the GPU.
    qcm_mask_WordsInput noise_shape;
    qcm_mask_BoolInput actual_view_identity_qualified;
    qcm_mask_BoolInput own_ace2_code35_default_provenance;
    // Explicit authored s11 G=linear/M=0/WRAP base-only policy; s3 original
    // static MIN_MAG_LINEAR_MIP_POINT/CLAMP and actual gather component mapping.
    qcm_mask_U32Input sampler_policy; // only1, no inferred original live G/M/B.
    qcm_mask96_Origin sampler_origin;
    qcm_mask_BoolInput sampler_configuration_qualified;
};
qcm_mask96_ViewInputs qcm_mask96_ViewInputs_make(qcm_mask_WordsInput noise_shape, qcm_mask_BoolInput actual_view_identity_qualified, qcm_mask_BoolInput own_ace2_code35_default_provenance, qcm_mask_U32Input sampler_policy, qcm_mask96_Origin sampler_origin, qcm_mask_BoolInput sampler_configuration_qualified) { qcm_mask96_ViewInputs result_struct = {noise_shape, actual_view_identity_qualified, own_ace2_code35_default_provenance, sampler_policy, sampler_origin, sampler_configuration_qualified}; return result_struct; }struct qcm_mask96_Samples {
    qcm_mask_Vec4Input actual_gather;
    qcm_mask_BoolInput gather_at_plan_address_qualified;
    qcm_mask_Vec4Input samples_r;
    qcm_mask_BoolInput sample_bias_at_plan_taps_qualified;
    qcm_mask96_Origin actual_sample_origin;
};
qcm_mask96_Samples qcm_mask96_Samples_make(qcm_mask_Vec4Input actual_gather, qcm_mask_BoolInput gather_at_plan_address_qualified, qcm_mask_Vec4Input samples_r, qcm_mask_BoolInput sample_bias_at_plan_taps_qualified, qcm_mask96_Origin actual_sample_origin) { qcm_mask96_Samples result_struct = {actual_gather, gather_at_plan_address_qualified, samples_r, sample_bias_at_plan_taps_qualified, actual_sample_origin}; return result_struct; }struct qcm_mask96_Coverage {
    uint issues; uint computed; uint mask_bits;
    float minimum; uint minimum_metadata_bit; uint zero_coverage_discard;
};
qcm_mask96_Coverage qcm_mask96_Coverage_make(uint issues, uint computed, uint mask_bits, float minimum, uint minimum_metadata_bit, uint zero_coverage_discard) { qcm_mask96_Coverage result_struct = {issues, computed, mask_bits, minimum, minimum_metadata_bit, zero_coverage_discard}; return result_struct; }uint qcm_mask96_origin_issues(qcm_mask96_Origin input) {
    if (!input.provided || input.value == 0u) { return qcm_mask_issue_missing; }
    if (input.value != 1u && input.value != 2u) { return qcm_mask_issue_profile; }
    if (!input.qualified) { return qcm_mask_issue_qualification; }
    return 0u;
}

qcm_mask96_Profile qcm_mask96_profile_failure(uint issues) {
    return qcm_mask96_Profile_make(issues,0u,0u,0u,0u,0u,0u,0u,
        ((uint4)(0u)),((uint4)(0u)),((uint4)(0u)),((uint4)(0u)));
}

qcm_mask96_Profile qcm_mask96_m8_profile(qcm_mask96_ProfileInputs input) {
    uint issues = qcm_mask_qualification_issues(input.file_record);
    if (issues != 0u) { return qcm_mask96_profile_failure(issues); }
    if (!input.r8.provided || !input.r85.provided || !input.r86.provided || !input.r88.provided || !input.r89.provided || !input.r95.provided) {
        return qcm_mask96_profile_failure(qcm_mask_issue_missing);
    }
    uint raw_selector = (input.r85.value.x >> 4u) & 7u;
    uint selector = select(raw_selector>5u, 0u, raw_selector);
    // Kind6 needs a live producer which this authored coverage path does not supply.
    if ((input.r8.value.x & 0x00200000u) != 0u) {
        return qcm_mask96_profile_failure(qcm_mask_issue_profile);
    }
    return qcm_mask96_Profile_make(0u,1u,input.r8.value.x,input.r8.value.y,selector,
        input.r85.value.z,input.r85.value.w,input.r85.value.y,
        input.r86.value,input.r88.value,input.r89.value,input.r95.value);
}

qcm_mask_color_CenterScalar qcm_mask96_m8_color(qcm_mask96_Profile profile, qcm_mask96_ColorInputs input) {
    uint issues = profile.issues | qcm_mask96_origin_issues(input.origin);
    if ((profile.r8_y & 32u) != 0u) { issues |= qcm_mask96_origin_issues(input.dynamic_origin); }
    if (profile.computed != 1u) { issues = issues | qcm_mask_issue_qualification; }
    if (!input.route.provided || ((profile.r8_y & 32u) != 0u && !input.dynamic_word.provided)) { issues = issues | qcm_mask_issue_missing; }
    if (issues != 0u) { return qcm_mask_color_CenterScalar_make(issues, false, 0.0); }
    if (input.route.value == 0u) { return qcm_mask_color_CenterScalar_make(qcm_mask_issue_missing, false, 0.0); }
    if (input.route.value != 1u && input.route.value != 2u) {
        return qcm_mask_color_CenterScalar_make(qcm_mask_issue_profile, false, 0.0);
    }
    // P232-259: low8->uint is exact for 0..255. R8.y&32 is actually set.
    // Reject active PS dynamic fade, rather than fabricating its t8/frame inputs.
    uint p74 = input.dynamic_word.value & 255u;
    if ((profile.r8_y & 32u) != 0u && (p74 & 6u) == 6u) {
        return qcm_mask_color_CenterScalar_make(qcm_mask_color_issue_dynamic_fade_pending, false, 0.0);
    }
    // Construction is justified by OWN exact profile plus inactive %92, not by
    // borrowing a shared m9 exact-identity qualification or changing shared API.
    qcm_mask_color_Profile color_profile = qcm_mask_color_Profile_make(0u, true, profile.r8_x, profile.selector);
    qcm_mask_BoolInput neutral_ps = qcm_mask_BoolInput_make(true, true);
    if (input.route.value == 1u) {
        qcm_mask_color_VertexScalar vertex = qcm_mask_color_vertex_scalar(color_profile, input.vertex);
        return qcm_mask_color_uniform_center_endpoint(vertex,
            input.identical_producer_across_primitive,
            input.original_center_interpolation, neutral_ps);
    }
    return qcm_mask_color_center_endpoint(color_profile,
        qcm_mask_color_CenterInputs_make(input.center, input.center_endpoint_qualified,
            input.original_center_interpolation, neutral_ps));
}

// V757-791: optional original selected packed TEXCOORD word (%162) producer.
// Caller supplies the original-semantic word after lookup, or an explicitly
// qualified current preview native packed-UV word; no locator/address is invented.
// Vertex result must use perspective/default-center interpolation before PS UV.
qcm_mask_UV qcm_mask96_m8_vertex_uv(qcm_mask96_Profile profile, qcm_mask_U32Input packed_uv, qcm_mask96_Origin origin) {
    uint issues = profile.issues | qcm_mask96_origin_issues(origin);
    if (profile.computed != 1u) { issues = issues | qcm_mask_issue_qualification; }
    if (!packed_uv.provided) { issues = issues | qcm_mask_issue_missing; }
    if (issues != 0u) { return qcm_mask_uv_failure(issues); }
    precise float2 p542_p544 = float2(f16tof32((packed_uv.value) & 65535u), f16tof32((packed_uv.value) >> 16u));
    if (!qcm_mask_finite2(p542_p544)) { return qcm_mask_uv_failure(qcm_mask_issue_nonfinite); }
    // Original preVS transform uses the actual file-derived packed R85 fields.
    uint packed_scale = profile.uv_scale_angle;
    precise float scale_x = float2(f16tof32(((packed_scale << 4u) & 32752u) & 65535u), f16tof32(((packed_scale << 4u) & 32752u) >> 16u)).x;
    precise float scale_y = float2(f16tof32(((packed_scale >> 7u) & 32752u) & 65535u), f16tof32(((packed_scale >> 7u) & 32752u) >> 16u)).x;
    precise float angle = float2(f16tof32(((packed_scale >> 22u) << 5u) & 65535u), f16tof32(((packed_scale >> 22u) << 5u) >> 16u)).x;
    precise float2 offset = float2(f16tof32((profile.uv_offset) & 65535u), f16tof32((profile.uv_offset) >> 16u));
    if (!qcm_mask_finite2(float2(scale_x, scale_y)) || !qcm_mask_finite(angle) || !qcm_mask_finite2(offset)) { return qcm_mask_uv_failure(qcm_mask_issue_nonfinite); }
    precise float p565 = sin(angle);
    precise float p566 = cos(angle);
    precise float p567 = -0.0 - p565;
    precise float p568 = scale_x * p542_p544.x;
    precise float p569 = scale_y * p542_p544.y;
    precise float p570 = p566 * p568;
    precise float p571 = mad(p567, p569, p570);
    precise float p572 = p565 * p568;
    precise float p573 = mad(p566, p569, p572);
    precise float p574 = p571 + offset.x;
    precise float p575 = p573 + offset.y;
    precise float2 value = float2(p574, p575);
    if (!qcm_mask_finite2(value)) { return qcm_mask_uv_failure(qcm_mask_issue_numeric_domain); }
    return qcm_mask_UV_make(0u, true, value);
}

// Original ace2 P306-405: per-axis scale, scroll/rotation, atlas and final clamp.
// The preVS already applies the earlier layer affine transform.
qcm_mask_UV qcm_mask96_m8_uv(qcm_mask96_Profile profile, qcm_mask_Vec2Input texcoords, qcm_mask_BoolInput original_texcoords_qualified, qcm_mask_ScalarInput scene504_w_time) {
    uint issues = profile.issues | qcm_mask_vec2_issues(texcoords) |
        qcm_mask_qualification_issues(original_texcoords_qualified) |
        qcm_mask_scalar_issues(scene504_w_time);
    if (profile.computed != 1u) { return qcm_mask_uv_failure(issues | qcm_mask_issue_qualification); }
    if (issues != 0u) { return qcm_mask_uv_failure(issues); }
    precise float2 scale = float2(f16tof32((profile.r89.w) & 65535u), f16tof32((profile.r89.w) >> 16u));
    precise float2 scroll = float2(f16tof32((profile.r89.z) & 65535u), f16tof32((profile.r89.z) >> 16u));
    precise float turn = float2(f16tof32((profile.r89.y) & 65535u), f16tof32((profile.r89.y) >> 16u)).y;
    uint2 tiles = uint2((profile.r86.x>>16u)&255u, profile.r86.x>>24u);
    precise float atlas_phase = float2(f16tof32((profile.r95.x) & 65535u), f16tof32((profile.r95.x) >> 16u)).x;
    precise float atlas_speed = float2(f16tof32((profile.r88.w) & 65535u), f16tof32((profile.r88.w) >> 16u)).y;
    if (!qcm_mask_finite2(scale) || !qcm_mask_finite2(scroll) || !qcm_mask_finite(turn)) {
        return qcm_mask_uv_failure(qcm_mask_issue_nonfinite);
    }
    precise float p340 = scene504_w_time.value * scroll.x;
    precise float p341 = frac(p340);
    precise float p342 = scene504_w_time.value * scroll.y;
    precise float p343 = frac(p342);
    precise float p344 = scene504_w_time.value * turn;
    precise float p345 = frac(p344);
    precise float p346 = p345 * asfloat(0x40c90fdbu);
    precise float p347 = sin(p346);
    precise float p348 = cos(p346);
    precise float p349 = -0.0 - p347;
    precise float p350 = texcoords.value.x + (-0.5);
    precise float p351 = texcoords.value.y + (-0.5);
    precise float p352 = scale.x * p350;
    precise float p353 = scale.y * p351;
    precise float p354 = p352 + 0.5;
    precise float p355 = p353 + 0.5;
    precise float p356 = p348 * p354;
    precise float p357 = mad(p349, p355, p356);
    precise float p358 = p347 * p354;
    precise float p359 = mad(p348, p355, p358);
    precise float p360 = p357 + p341;
    precise float p361 = p359 + p343;
    precise float2 value = float2(p360, p361);
    if (any(tiles>((uint2)(1u)))) {
        if (any(tiles==((uint2)(0u))) || !qcm_mask_finite(atlas_phase) || !qcm_mask_finite(atlas_speed)) {
            return qcm_mask_uv_failure(qcm_mask_issue_numeric_domain);
        }
        precise float2 dimensions = ((float2)(tiles));
        precise float frame = floor(dimensions.x*dimensions.y*frac(scene504_w_time.value*atlas_speed+atlas_phase));
        precise float row = frame/dimensions.x;
        // Native FRem then Round_ni, independently of the earlier UV fraction.
        precise float column = frac(row)*dimensions.x;
        value = (frac(value)+float2(column, floor(row)))/dimensions;
    }
    if ((profile.execution&0x40000000u)!=0u) { value=clamp(value,((float2)(0.0)),((float2)(1.0))); }
    if (!qcm_mask_finite2(value)) {
        return qcm_mask_uv_failure(qcm_mask_issue_numeric_domain);
    }
    return qcm_mask_UV_make(0u, true, value);
}

qcm_mask96_Plan qcm_mask96_plan_failure(uint issues) {
    return qcm_mask96_Plan_make(issues, 0u, qcm_mask_address_failure(issues),
        qcm_mask_taps_failure(issues), qcm_mask_color_CenterScalar_make(issues, false, 0.0));
}

qcm_mask96_Plan qcm_mask96_m8_plan(qcm_mask96_Profile profile, qcm_mask_color_CenterScalar color, qcm_mask96_PlanInputs input) {
    uint issues = profile.issues | color.issues |
        qcm_mask96_origin_issues(input.varying_origin) |
        qcm_mask96_origin_issues(input.frame_origin) |
        qcm_mask96_origin_issues(input.derivative_origin) |
        qcm_mask96_origin_issues(input.sample_count_origin);
    if (profile.computed != 1u || !color.valid) { issues = issues | qcm_mask_issue_qualification; }
    if (!input.actual_frame_sample_count.provided) { issues = issues | qcm_mask_issue_missing; }
    if (issues != 0u) { return qcm_mask96_plan_failure(issues); }
    // Four literal original loop iterations produce coverage bits0..3. This is
    // the current preview bridge's sample4 obligation, not a recovered native PSO.
    if (input.actual_frame_sample_count.value != 4u) { return qcm_mask96_plan_failure(qcm_mask_issue_profile); }
    qcm_mask_UV uv = qcm_mask96_m8_uv(profile, input.texcoords,
        input.pre_vs_texcoords_qualified, input.scene504_w_time);
    qcm_mask_Profile core_profile = qcm_mask_Profile_make(profile.issues, profile.computed == 1u);
    qcm_mask_Address address = qcm_mask_gather_address(core_profile, input.ip_xyw,
        input.original_ip_qualified, input.camera6_xy, input.camera7_x,
        input.scene39_z, input.scene39_w);
    qcm_mask_Taps taps = qcm_mask_four_tap_coordinates(uv, input.fine_dx, input.fine_dy,
        input.fine_derivatives_qualified, input.camera7_z, input.raw_camera7_w);
    issues = issues | uv.issues | address.issues | taps.issues;
    if (!uv.valid || !address.valid || !taps.valid) { issues = issues | qcm_mask_issue_qualification; }
    if (issues != 0u) { return qcm_mask96_plan_failure(issues); }
    return qcm_mask96_Plan_make(0u, 1u, address, taps, color);
}

uint qcm_mask96_view_issues(qcm_mask96_ViewInputs input) {
    uint issues = qcm_mask_qualification_issues(input.actual_view_identity_qualified) |
        qcm_mask_qualification_issues(input.own_ace2_code35_default_provenance) |
        qcm_mask_qualification_issues(input.sampler_configuration_qualified) |
        qcm_mask96_origin_issues(input.sampler_origin);
    if (!input.noise_shape.provided || !input.sampler_policy.provided) {
        issues = issues | qcm_mask_issue_missing;
    }
    if (issues != 0u) { return issues; }
    // Native gather addresses use the code35 producer's 128x128x64 domain.
    if (any(input.noise_shape.value.xyz != uint3(128u, 128u, 64u)) ||
        input.sampler_policy.value != 1u) { return qcm_mask_issue_profile; }
    return 0u;
}

qcm_mask96_Coverage qcm_mask96_coverage_failure(uint issues) {
    return qcm_mask96_Coverage_make(issues, 0u, 0u, 0.0, 0u, 0u);
}

qcm_mask96_Coverage qcm_mask96_m8_coverage(qcm_mask96_Plan plan, qcm_mask96_ViewInputs views, qcm_mask96_Samples input) {
    uint issues = plan.issues | qcm_mask96_view_issues(views) |
        qcm_mask96_origin_issues(input.actual_sample_origin);
    if (plan.computed != 1u) { issues = issues | qcm_mask_issue_qualification; }
    if (issues != 0u) { return qcm_mask96_coverage_failure(issues); }
    // Samples must be real current preview native-view reads at this SAME plan.
    // origin1 is not accepted as a substitute for any gather/SampleBias result.
    if (input.actual_sample_origin.value != 2u) {
        return qcm_mask96_coverage_failure(qcm_mask_issue_qualification);
    }
    qcm_mask_Thresholds thresholds = qcm_mask_thresholds(plan.address, input.actual_gather,
        input.gather_at_plan_address_qualified);
    qcm_mask_Result mask = qcm_mask_four_sample_result_general_scalar(plan.taps, thresholds,
        input.samples_r, input.sample_bias_at_plan_taps_qualified, plan.color);
    if (!mask.valid || mask.issues != 0u) {
        return qcm_mask96_coverage_failure(mask.issues | qcm_mask_issue_qualification);
    }
    return qcm_mask96_Coverage_make(0u, 1u, mask.coverage, mask.minimum,
        mask.minimum_metadata_bit, select(mask.zero_coverage_discard, 1u, 0u));
}
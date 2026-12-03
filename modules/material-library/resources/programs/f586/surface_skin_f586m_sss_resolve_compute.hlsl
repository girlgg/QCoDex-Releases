uint3 f586_query_2d(Texture2D<float4> image, uint mip) { uint w,h,levels; image.GetDimensions(mip,w,h,levels); return uint3(w,h,levels); }
uint4 f586_query_array(Texture2DArray<float4> image, uint mip) { uint w,h,layers,levels; image.GetDimensions(mip,w,h,layers,levels); return uint4(w,h,layers,levels); }
uint3 f586_query_ms(Texture2DMS<float4> image) { uint w,h,samples; image.GetDimensions(w,h,samples); return uint3(w,h,samples); }
uint f586_status_count() { uint count,stride; engine_preparation_skin_status.GetDimensions(count,stride); return count; }
// requires: qcm_skin_sss
// Exact main547b CORE caller; not the original full-screen fog/post shader.
// Original PS SHA256 547b938866eb8ae3e7c220cd7b5c4873b76c9f86771dcca52d0bfce0de3b11e4.
// Generated group1: accumulation_target_0..3, ResolveParams, actual sss_noise.
// Additional multisampled targets2/3 are default-route RGBA8/RG8 auxiliary
// transport only for qualified full hair writers. Skin keeps its own arrays.
// Generated group3 b2..5: skin_status RO words, skin_albedo/skin_aux arrays,
// skin_raw_depth one-mip R32Float. b0 carries viewport/grid dimensions.
// Native depth/runtime/camera/owner inputs are NOT recovered: b8 actual sample
// depth and the explicit preview calibration are separately authored inputs.
// A nonzero public result has no usable RGB; the fragment emits a diagnostic.

static const uint qcm_skin_sss_resolve_covered = 0x80000000u;
static const uint qcm_skin_sss_resolve_d_valid = 0x40000000u;
static const uint qcm_skin_sss_resolve_donor_covered = 0x20000000u;
// Full auxiliary writers use a separate material-owned role. The role
// records eligibility; normal MRT replacement selects the entire color tuple.
static const uint qcm_skin_sss_resolve_hair_covered = 0x10000000u;
static const uint qcm_skin_sss_resolve_issue_mask = 0x0fffffffu;

struct qcm_SkinSssResolveResult {
    uint issues;
    bool covered;
    float3 rgb;
};
qcm_SkinSssResolveResult qcm_SkinSssResolveResult_make(uint issues, bool covered, float3 rgb) { qcm_SkinSssResolveResult result_struct = {issues, covered, rgb}; return result_struct; }


// Private continuation interval. Only this caller relaxes the former whole-
// channel endpoint restriction. Shared qcm_skin_sss and old-nine callers keep
// their complete bytes. Actual sample/inverse finite domains remain mandatory.
qcm_skin_sss_Interval f586m_sss_interval(qcm_skin_sss_Profile profile, qcm_skin_sss_Footprint footprint, float count_control, float depth_reject_scale) {
    uint result_issues = 0u;
    float3 result_p0 = ((float3)(0.0));
    float3 result_p1 = ((float3)(0.0));
    float3 result_delta = ((float3)(0.0));
    float3 result_channel_weight = ((float3)(0.0));
    uint result_count = 0u;
    float result_inverse_count = 0.0;
    float result_scale_per_sample = 0.0;
    float result_depth_inverse = 0.0;
    result_issues = profile.issues | footprint.issues;
    if (!profile.enabled) { result_issues |= qcm_skin_sss_issue_inactive_call; }
    if (!qcm_skin_sss_finite(count_control) || !qcm_skin_sss_finite(depth_reject_scale)) {
        result_issues |= qcm_skin_sss_issue_nonfinite;
    }
    if (result_issues != 0u) { return qcm_skin_sss_Interval_make(result_issues, result_p0, result_p1, result_delta, result_channel_weight, result_count, result_inverse_count, result_scale_per_sample, result_depth_inverse); }
    qcm_skin_sss_RGB c0 = qcm_skin_sss_cdf(profile.q, footprint.inner_radius);
    qcm_skin_sss_RGB c1 = qcm_skin_sss_cdf(profile.q, footprint.outer_radius);
    result_issues |= c0.issues | c1.issues;
    if (result_issues != 0u) { return qcm_skin_sss_Interval_make(result_issues, result_p0, result_p1, result_delta, result_channel_weight, result_count, result_inverse_count, result_scale_per_sample, result_depth_inverse); }
    result_p0 = clamp(c0.rgb, ((float3)(0.0)), ((float3)(1.0)));
    result_p1 = min(((float3)(1.0)), c1.rgb);
    result_delta = clamp(result_p1 - result_p0, ((float3)(0.0)), ((float3)(1.0)));
    precise float max_delta = max(result_delta.x, max(result_delta.y, result_delta.z));
    precise float count_value = max_delta * count_control;
    if (!qcm_skin_sss_finite(count_value) || count_value < 0.0 ||
        count_value >= asfloat(0x4f000000u)) {
        result_issues |= qcm_skin_sss_issue_conversion;
        return qcm_skin_sss_Interval_make(result_issues, result_p0, result_p1, result_delta, result_channel_weight, result_count, result_inverse_count, result_scale_per_sample, result_depth_inverse);
    }
    result_count = uint(count_value);
    precise float inverse_count = 1.0 / float(result_count);
    result_inverse_count = select(result_count != 0u, inverse_count, 0.0);
    result_scale_per_sample = result_inverse_count * asfloat(0x3d22f983u);
    precise float msum = (profile.mfp.y + profile.mfp.x) + profile.mfp.z;
    if (msum > asfloat(0x38d1b717u)) {
        result_channel_weight = profile.mfp / msum;
    } else {
        result_channel_weight = ((float3)(asfloat(0x3eaaaaabu)));
    }
    precise float max_mfp = max(profile.mfp.x, max(profile.mfp.y, profile.mfp.z));
    precise float ds = max_mfp * depth_reject_scale;
    if (!qcm_skin_sss_finite(msum) || !qcm_skin_sss_finite3(result_channel_weight) ||
        !qcm_skin_sss_finite(ds)) {
        result_issues |= qcm_skin_sss_issue_nonfinite;
        return qcm_skin_sss_Interval_make(result_issues, result_p0, result_p1, result_delta, result_channel_weight, result_count, result_inverse_count, result_scale_per_sample, result_depth_inverse);
    }
    precise float inverse_ds = 1.0 / ds; // Original div-before-select, including its zero guard.
    result_depth_inverse = select(ds > asfloat(0x38d1b717u), inverse_ds, 0.0);
    // Original PS552-563 admits p1==1. Check the selected sample's actual v
    // in the unchanged phase/inverse helpers; do not reject all channels here.
    // This retains p1<0 rejection and never repairs noise, u, v or an endpoint.
    if (any(result_p1 < ((float3)(0.0)))) {
        result_issues |= qcm_skin_sss_issue_cdf_endpoint;
    }
    if (!qcm_skin_sss_finite(result_depth_inverse) || !qcm_skin_sss_finite(result_inverse_count)) {
        result_issues |= qcm_skin_sss_issue_nonfinite;
    }
    return qcm_skin_sss_Interval_make(result_issues, result_p0, result_p1, result_delta, result_channel_weight, result_count, result_inverse_count, result_scale_per_sample, result_depth_inverse);
}

// Physical aux allocation may be grid-sized; original logical LOAD addresses
// remain viewport pixel and actual sample layer. No physical rescaling of aux.
uint qcm_skin_sss_resolve_resources() {
    uint2 viewport = engine_preparation_extent.viewport.xy;
    uint2 grid = engine_preparation_extent.grid.xy;
    if (any(viewport == ((uint2)(0u))) || any(grid == ((uint2)(0u)))
        || any(grid >= ((uint2)(0x01000000u)))
        || any(viewport > ((uint2)(0x3fffffffu)))) {
        return qcm_skin_sss_issue_coordinate;
    }
    if (any(grid != viewport * 2u) || grid.x > 0xffffffffu / grid.y) {
        return qcm_skin_sss_issue_coordinate;
    }
    if (frame.light_count.z != 4u
        || f586_query_ms(accumulation_target_0).z != 4u
        || f586_query_ms(accumulation_target_1).z != 4u
        || f586_query_ms(accumulation_target_2).z != 4u
        || f586_query_ms(accumulation_target_3).z != 4u
        || any(f586_query_ms(accumulation_target_0).xy != viewport)
        || any(f586_query_ms(accumulation_target_1).xy != viewport)
        || any(f586_query_ms(accumulation_target_2).xy != viewport)
        || any(f586_query_ms(accumulation_target_3).xy != viewport)
        || any(f586_query_2d(engine_scene_sample_depth, 0u).xy != grid)
        || any(f586_query_2d(engine_preparation_skin_raw_depth, 0u).xy != grid)
        || f586_query_2d(engine_preparation_skin_raw_depth, 0u).z != 1u
        || any(f586_query_array(engine_preparation_skin_albedo, 0).xy < viewport)
        || any(f586_query_array(engine_preparation_skin_aux, 0).xy < viewport)
        // Actual full-view layers come from renderer-created textures. The
        // pinned HLSL writer mislowers D2Array textureNumLayers as mip count.
        // Required counts remain checked, including the native noise view.
        || engine_preparation_skin_albedo_view_info().z != 4u
        || engine_preparation_skin_aux_view_info().z != 4u
        || f586_query_array(engine_preparation_skin_albedo, 0u).w != 1u
        || f586_query_array(engine_preparation_skin_aux, 0u).w != 1u
        || f586_status_count() != grid.x * grid.y
        || any(f586_query_array(engine_resolve_sss_noise_texture, 0).xy != ((uint2)(128u)))
        || engine_resolve_sss_noise_view_info().z != 64u
        || f586_query_array(engine_resolve_sss_noise_texture, 0u).w != 1u) {
        return qcm_skin_sss_issue_missing_input;
    }
    return 0u;
}

// Whole-caller prerequisites precede ANY uncovered KEEP. An ineligible
// producer may leave status0; that does not turn missing authored inputs into
// a valid untouched originalTarget0 result. Ready1 is a declared preview
// qualification, never proof of original-frame heap/descriptor/owner recovery.
uint qcm_skin_sss_resolve_prerequisites() {
    uint issues = qcm_skin_sss_resolve_resources();
    if (resolve_params.f586m_profile != 1u || resolve_params.f586m_sss_enable != 1u
        || !engine_resolve_sss_noise_has_source_mip(0u) || !engine_resolve_sss_noise_has_source_mip_chain()) {
        issues |= qcm_skin_sss_issue_missing_input;
    }
    if (resolve_params.sss_core_ready != 1.0
        || resolve_params.preview_owner_domain_ready != 1.0) {
        issues |= qcm_skin_sss_issue_missing_input;
    }
    precise float units = resolve_params.preview_depth_units_per_world;
    precise float codec_scale = resolve_params.preview_codec_scale;
    precise float empty_world = resolve_params.preview_empty_depth_world;
    precise float2 span_world = resolve_params.preview_plane_span_world;
    if (!qcm_skin_sss_finite(units) || units <= 0.0
        || !qcm_skin_sss_finite(codec_scale) || codec_scale <= 0.0
        || !qcm_skin_sss_finite(empty_world) || empty_world <= 0.0
        || !qcm_skin_sss_finite2(span_world) || any(span_world <= ((float2)(0.0)))) {
        issues |= qcm_skin_sss_issue_footprint;
    }
    if (issues == 0u) {
        precise float2 span_units = span_world * units;
        precise float empty_units = empty_world * units;
        precise float scaled_empty = empty_units / codec_scale;
        precise float raw_empty = scaled_empty - 1.0;
        if (!qcm_skin_sss_finite2(span_units) || any(span_units <= ((float2)(0.0)))
            || !qcm_skin_sss_finite(empty_units) || empty_units <= 0.0
            || !qcm_skin_sss_finite(scaled_empty) || scaled_empty <= 0.0
            || !qcm_skin_sss_finite(raw_empty) || raw_empty < -1.0) {
            issues |= qcm_skin_sss_issue_footprint;
        } else {
            qcm_skin_sss_Scalar empty_decoded = qcm_skin_sss_decode_depth(raw_empty, codec_scale);
            issues |= empty_decoded.issues;
            if (empty_decoded.issues == 0u && empty_decoded.value <= 0.0) {
                issues |= qcm_skin_sss_issue_depth;
            }
        }
    }
    if (!qcm_skin_sss_finite(resolve_params.scene273_x)
        || !qcm_skin_sss_finite(resolve_params.scene273_z)
        || !qcm_skin_sss_finite(resolve_params.scene273_w)
        || !qcm_skin_sss_finite(resolve_params.f586m_scene39_z)
        || !qcm_skin_sss_finite(resolve_params.preview_empty_domain_ready)) {
        issues |= qcm_skin_sss_issue_nonfinite;
    }
    if (resolve_params.scene273_z < 0.0) { issues |= qcm_skin_sss_issue_footprint; }
    if (resolve_params.f586m_scene39_z < 0.0) { issues |= qcm_skin_sss_issue_noise; }
    if (resolve_params.preview_empty_domain_ready != 0.0
        && resolve_params.preview_empty_domain_ready != 1.0) {
        issues |= qcm_skin_sss_issue_missing_input;
    }
    // Unsupported t81 classification cannot masquerade as uncovered either.
    qcm_skin_sss_Classification classification = qcm_skin_sss_classification(resolve_params.f586m_scene24_x, false, 0.0, 0.0);
    issues |= classification.issues;
    return issues;
}

uint qcm_skin_sss_resolve_word(uint2 grid_pixel) {
    return engine_preparation_skin_status[
        grid_pixel.y * engine_preparation_extent.grid.x + grid_pixel.x];
}

qcm_skin_sss_Scalar qcm_skin_sss_resolve_center_depth(uint2 grid_pixel) {
    uint invalid_issues = 0u;
    float invalid_value = 0.0;
    uint2 extent = f586_query_2d(engine_preparation_skin_raw_depth, 0u).xy;
    if (any(grid_pixel >= extent) || any(extent >= ((uint2)(0x01000000u)))) {
        invalid_issues = qcm_skin_sss_issue_coordinate;
        return qcm_skin_sss_Scalar_make(invalid_issues, invalid_value);
    }
    precise float raw = engine_preparation_skin_raw_depth.Load(int3(((int2)(grid_pixel)), 0)).r;
    // This selected preview prefix supplies only the unchanged affine codec.
    // Unsupported source values are rejected, never clamped into that branch.
    if (!qcm_skin_sss_finite(raw) || raw < -1.0) {
        invalid_issues = qcm_skin_sss_issue_depth;
        return qcm_skin_sss_Scalar_make(invalid_issues, invalid_value);
    }
    return qcm_skin_sss_decode_depth(raw, resolve_params.preview_codec_scale);
}

// Original sample.uv enters UNCLAMPED. The following CLAMP address lowering
// belongs to the declared s3 preview SamplerState, not an edit of the original UV.
// Original requested LOD1 is bounded to mip0 by this explicit ONE-mip view.
// Four loads/filter RAW then original decode; never nearest/MS-average depth.
// Fractional weights/F32 grouping are disclosed preview lowering, not native
// SamplerState/GPU bit equivalence. Shape/conversion domain matches the frozen plan.
qcm_skin_sss_Scalar qcm_skin_sss_resolve_neighbor_depth(float2 unclamped_uv) {
    uint invalid_issues = 0u;
    float invalid_value = 0.0;
    uint2 extent = f586_query_2d(engine_preparation_skin_raw_depth, 0u).xy;
    if (!qcm_skin_sss_finite2(unclamped_uv) || any(extent == ((uint2)(0u)))
        || any(extent >= ((uint2)(0x01000000u)))) {
        invalid_issues = qcm_skin_sss_issue_coordinate;
        return qcm_skin_sss_Scalar_make(invalid_issues, invalid_value);
    }
    precise float2 address_uv = clamp(unclamped_uv, ((float2)(0.0)), ((float2)(1.0)));
    precise float2 texel = address_uv * ((float2)(extent)) - ((float2)(0.5));
    precise float2 base_f = floor(texel);
    precise float2 fraction = texel - base_f;
    int2 base = ((int2)(base_f));
    int2 last = ((int2)(extent)) - ((int2)(1));
    int2 a = clamp(base, ((int2)(0)), last);
    int2 b = clamp(base + ((int2)(1)), ((int2)(0)), last);
    precise float r00 = engine_preparation_skin_raw_depth.Load(int3(a, 0)).r;
    precise float r10 = engine_preparation_skin_raw_depth.Load(int3(int2(b.x, a.y), 0)).r;
    precise float r01 = engine_preparation_skin_raw_depth.Load(int3(int2(a.x, b.y), 0)).r;
    precise float r11 = engine_preparation_skin_raw_depth.Load(int3(b, 0)).r;
    if (!qcm_skin_sss_finite(r00) || !qcm_skin_sss_finite(r10)
        || !qcm_skin_sss_finite(r01) || !qcm_skin_sss_finite(r11)
        || r00 < -1.0 || r10 < -1.0 || r01 < -1.0 || r11 < -1.0) {
        invalid_issues = qcm_skin_sss_issue_depth;
        return qcm_skin_sss_Scalar_make(invalid_issues, invalid_value);
    }
    precise float top = r00 * (1.0 - fraction.x) + r10 * fraction.x;
    precise float bottom = r01 * (1.0 - fraction.x) + r11 * fraction.x;
    precise float raw = top * (1.0 - fraction.y) + bottom * fraction.y;
    if (!qcm_skin_sss_finite(raw) || raw < -1.0) {
        invalid_issues = qcm_skin_sss_issue_depth;
        return qcm_skin_sss_Scalar_make(invalid_issues, invalid_value);
    }
    return qcm_skin_sss_decode_depth(raw, resolve_params.preview_codec_scale);
}

// PS714-726: neighbor D is FIXED sample0. Its status/empty proof uses that
// exact sample cell, never the generated UV's sample parity or filtered depth.
// There is deliberately NO zero-weight pruning without proven finite scene D.
qcm_skin_sss_RGB qcm_skin_sss_resolve_neighbor_diffuse(qcm_skin_sss_NeighborAddress address) {
    uint result_issues = 0u;
    float3 result_rgb = ((float3)(0.0));
    result_issues = address.issues;
    uint2 viewport = engine_preparation_extent.viewport.xy;
    if (address.diffuse_sample != 0u || any(address.diffuse_pixel >= viewport)) {
        result_issues |= qcm_skin_sss_issue_coordinate;
    }
    if (result_issues != 0u) { return qcm_skin_sss_RGB_make(result_issues, result_rgb); }
    uint2 g = address.diffuse_pixel * 2u;
    uint word = qcm_skin_sss_resolve_word(g);
    result_issues |= word & qcm_skin_sss_resolve_issue_mask;
    if (result_issues != 0u) { return qcm_skin_sss_RGB_make(result_issues, result_rgb); }
    bool covered = (word & qcm_skin_sss_resolve_covered) != 0u;
    bool hair = (word & qcm_skin_sss_resolve_hair_covered) != 0u;
    bool donor = (word & qcm_skin_sss_resolve_donor_covered) != 0u;
    bool d_valid = (word & qcm_skin_sss_resolve_d_valid) != 0u;
    bool proved_empty = false;
    if (!covered && !hair && !donor && !d_valid && resolve_params.preview_empty_domain_ready == 1.0
        && resolve_params.preview_owner_domain_ready == 1.0) {
        precise float2 pair = engine_scene_sample_depth.Load(int3(((int2)(g)), 0)).rg;
        // Existing forward-Z empty policy needs explicit no-valid-far-plane
        // geometry/owner qualification; this pair alone is not native proof.
        proved_empty = asuint(pair.x) == 0x7f7fffffu
            && asuint(pair.y) == 0u;
    }
    // A single completed role is required; mixed owners never become valid D.
    uint roles = uint(covered) + uint(hair) + uint(donor);
    if (!((roles == 1u) && d_valid) && !proved_empty) {
        result_issues |= qcm_skin_sss_issue_missing_input;
        return qcm_skin_sss_RGB_make(result_issues, result_rgb);
    }
    result_rgb = accumulation_target_1.Load(((int2)(address.diffuse_pixel)), 0).rgb;
    if (!qcm_skin_sss_finite3(result_rgb) || any(result_rgb < ((float3)(0.0)))) {
        result_issues |= qcm_skin_sss_issue_typed_sample;
    }
    // Empty D is the actual declared MRT clear, not a fabricated missing D.
    if (proved_empty && any(result_rgb != ((float3)(0.0)))) {
        result_issues |= qcm_skin_sss_issue_missing_input;
    }
    return qcm_skin_sss_RGB_make(result_issues, result_rgb);
}

qcm_SkinSssResolveResult qcm_skin_sss_resolve_at(float2 position, uint sample_index) {
    uint result_issues = 0u;
    bool result_covered = false;
    float3 result_rgb = ((float3)(0.0));
    result_issues = qcm_skin_sss_resolve_prerequisites();
    if (result_issues != 0u) { return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb); }
    uint2 grid_extent = engine_preparation_extent.grid.xy;
    precise float2 grid_f = ((float2)(grid_extent));
    precise float4 stable6 = float4(grid_f, ((float2)(1.0)) / grid_f);
    qcm_skin_sss_Grid grid = qcm_skin_sss_grid_from_position(position, sample_index, stable6);
    result_issues |= grid.issues;
    if (result_issues != 0u) { return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb); }
    uint2 pixel = ((uint2)(position)); // original conversion already qualified
    uint word = qcm_skin_sss_resolve_word(grid.pixel);
    bool skin = (word & qcm_skin_sss_resolve_covered) != 0u;
    bool hair = (word & qcm_skin_sss_resolve_hair_covered) != 0u;
    result_covered = skin || hair;
    bool donor = (word & qcm_skin_sss_resolve_donor_covered) != 0u;
    result_issues |= word & qcm_skin_sss_resolve_issue_mask;
    if (result_issues != 0u) { return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb); }
    if (!result_covered) {
        // A qualified independent-D donor is never a skin aux/profile owner.
        // Keep its ordinary HDR, but reject orphan or incomplete role states.
        if (donor != ((word & qcm_skin_sss_resolve_d_valid) != 0u)) {
            result_issues |= qcm_skin_sss_issue_missing_input;
        }
        return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb); // exact KEEP existing HDR, never valid missing D
    }
    if (donor || (skin && hair)) {
        result_issues |= qcm_skin_sss_issue_missing_input;
        return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb);
    }
    if ((word & qcm_skin_sss_resolve_d_valid) == 0u) {
        result_issues |= qcm_skin_sss_issue_missing_input;
        return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb);
    }
    precise float3 center_t0 = accumulation_target_0.Load(((int2)(pixel)), int(sample_index)).rgb;
    precise float3 center_d = accumulation_target_1.Load(((int2)(pixel)), int(sample_index)).rgb;
    if (!qcm_skin_sss_finite3(center_t0) || !qcm_skin_sss_finite3(center_d)) {
        result_issues |= qcm_skin_sss_issue_nonfinite;
    }
    if (any(center_d < ((float3)(0.0)))) { result_issues |= qcm_skin_sss_issue_typed_sample; }
    if (result_issues != 0u) { return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb); }
    float4 albedo = (float4)0;
    float2 aux = (float2)0;
    if (hair) {
        // The producer must have emitted S, D and both native-typed aux values
        // in the SAME qualified invocation and actual sample coverage. These
        // are one-pixel/shift0 authored preview views, not the native UAV heap.
        albedo = accumulation_target_2.Load(((int2)(pixel)), int(sample_index));
        aux = accumulation_target_3.Load(((int2)(pixel)), int(sample_index)).rg;
    } else {
        albedo = engine_preparation_skin_albedo.Load(int4(((int2)(pixel)), int(sample_index), 0));
        aux = engine_preparation_skin_aux.Load(int4(((int2)(pixel)), int(sample_index), 0)).rg;
    }
    // This caller has no t81/scene348 input. On an active original t81 branch
    // the pure helper reports missing-input; unused operands are never sampled.
    qcm_skin_sss_Classification classification = qcm_skin_sss_classification(resolve_params.f586m_scene24_x, false, 0.0, 0.0);
    qcm_skin_sss_Profile profile = qcm_skin_sss_profile(albedo, aux, classification);
    result_issues |= profile.issues;
    if (result_issues != 0u) { return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb); }
    qcm_skin_sss_RGB empty_scattered = qcm_skin_sss_RGB_make(0u, ((float3)(0.0)));
    if (!profile.enabled) {
        // Original disabled phi/select gives Target0 ONLY, even if producer
        // Target0 already contains diffuse. Unused scattered payload stays unused.
        qcm_skin_sss_Finish finished = qcm_skin_sss_finish(profile, empty_scattered, center_d, center_t0);
        result_issues |= finished.issues;
        if (result_issues == 0u) { result_rgb = finished.core_rgb; }
        return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb);
    }
    precise float units = resolve_params.preview_depth_units_per_world;
    precise float2 span_world = resolve_params.preview_plane_span_world;
    qcm_skin_sss_Scalar center_depth = qcm_skin_sss_resolve_center_depth(grid.pixel);
    result_issues |= center_depth.issues;
    if (result_issues != 0u) { return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb); }
    if (center_depth.value <= 0.0) {
        result_issues |= qcm_skin_sss_issue_depth;
        return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb);
    }
    // Explicit orthographic preview substitution for unknown native cb1[0].zw.
    // Preserve the divide then multiply within the original footprint helper.
    precise float2 span_units = span_world * units;
    precise float2 per_object_zw = span_units / center_depth.value;
    qcm_skin_sss_Footprint footprint = qcm_skin_sss_footprint(stable6, per_object_zw,
        center_depth.value, resolve_params.scene273_z);
    qcm_skin_sss_Interval interval = f586m_sss_interval(profile, footprint,
        resolve_params.scene273_x, resolve_params.scene273_w);
    result_issues |= footprint.issues | interval.issues;
    if (result_issues != 0u) { return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb); }
    qcm_skin_sss_NoiseAddress noise_address = qcm_skin_sss_noise_address(grid, resolve_params.f586m_scene39_z);
    result_issues |= noise_address.issues;
    if (result_issues != 0u) { return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb); }
    precise float noise = engine_resolve_sss_noise_texture.Load(int4(noise_address.pixel, int(noise_address.layer), 0)).r;
    if (!qcm_skin_sss_finite(noise) || noise < 0.0 || noise > 1.0) {
        result_issues |= qcm_skin_sss_issue_noise;
        return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb);
    }
    qcm_skin_sss_Accumulation initial_accumulation = qcm_skin_sss_begin();
    uint accumulation_issues = initial_accumulation.issues;
    float3 accumulation_weighted_rgb = initial_accumulation.weighted_rgb;
    float3 accumulation_rejected_norm = initial_accumulation.rejected_norm;
    float3 accumulation_ideal_norm = initial_accumulation.ideal_norm;
    for (uint index = 0u; index < interval.count; index += 1u) {
        qcm_skin_sss_Sample sampled = qcm_skin_sss_sample(profile, footprint, interval, grid.uv, index, noise);
        result_issues |= sampled.issues;
        if (result_issues != 0u) { return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb); }
        qcm_skin_sss_NeighborAddress neighbor_address = qcm_skin_sss_neighbor_address(sampled, stable6.xy);
        qcm_skin_sss_RGB neighbor_d = qcm_skin_sss_resolve_neighbor_diffuse(neighbor_address);
        result_issues |= neighbor_address.issues | neighbor_d.issues;
        if (result_issues != 0u) { return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb); }
        qcm_skin_sss_Scalar neighbor_depth = qcm_skin_sss_resolve_neighbor_depth(sampled.uv);
        result_issues |= neighbor_depth.issues;
        if (result_issues != 0u) { return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb); }
        qcm_skin_sss_Scalar rejection = qcm_skin_sss_depth_rejection(center_depth.value,
            neighbor_depth.value, interval.depth_inverse);
        result_issues |= rejection.issues;
        if (result_issues != 0u) { return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb); }
        qcm_skin_sss_Accumulation accumulated = qcm_skin_sss_accumulate(qcm_skin_sss_Accumulation_make(accumulation_issues, accumulation_weighted_rgb, accumulation_rejected_norm, accumulation_ideal_norm), sampled, rejection, neighbor_d.rgb);
        accumulation_issues = accumulated.issues;
        accumulation_weighted_rgb = accumulated.weighted_rgb;
        accumulation_rejected_norm = accumulated.rejected_norm;
        accumulation_ideal_norm = accumulated.ideal_norm;
        result_issues |= accumulation_issues;
        if (result_issues != 0u) { return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb); }
    }
    // count0 retains original p0/delta/mass normalization, not centerD shortcut.
    qcm_skin_sss_RGB scattered = qcm_skin_sss_normalize(interval, qcm_skin_sss_Accumulation_make(accumulation_issues, accumulation_weighted_rgb, accumulation_rejected_norm, accumulation_ideal_norm), center_d);
    qcm_skin_sss_Finish finished = qcm_skin_sss_finish(profile, scattered, center_d, center_t0);
    result_issues |= scattered.issues | finished.issues;
    if (result_issues == 0u) { result_rgb = finished.core_rgb; }
    return qcm_SkinSssResolveResult_make(result_issues, result_covered, result_rgb);
}

// Exact inverse of original grid_from_position for the declared MS4/2x2 grid.
// F32 storage preserves RGB; A transports the original source alpha. The thin
// material consumer expands that alpha to the existing dual-source attenuation.
[numthreads(8, 8, 1)]
void cs_skin_sss_resolve(uint3 gid : SV_DispatchThreadID) {
    if (any(gid.xy >= engine_preparation_extent.grid.xy)) { return; }
    // Exact zero dual-source source/attenuation KEEP, before prerequisites or loads.
    // Profile0 and enable0 cannot inherit SSS error coloring or stale results.
    if (resolve_params.f586m_profile == 0u || resolve_params.f586m_sss_enable == 0u) {
        engine_preparation_skin_resolved[((int2)(gid.xy))] = (((float4)(0.0)));
        return;
    }
    uint2 pixel = gid.xy >> ((uint2)(1u));
    uint sample_value = (gid.x & 1u) | ((gid.y & 1u) << 1u);
    qcm_SkinSssResolveResult resolved = qcm_skin_sss_resolve_at(((float2)(pixel)) + ((float2)(0.5)), sample_value);
    precise float4 source = ((float4)(0.0));
    if (resolved.issues != 0u) {
        bool missing = (resolved.issues & qcm_skin_sss_issue_missing_input) != 0u;
        source = float4(select(missing, float3(1.0, 0.45, 0.05), float3(1.0, 0.08, 0.8)), 1.0);
    } else if (resolved.covered) {
        source = float4(resolved.rgb, 1.0);
    }
    // Every valid grid texel is overwritten each frame, including uncovered
    // and error results. No prior-frame storage or default fill is consumed.
    engine_preparation_skin_resolved[((int2)(gid.xy))] = (source);
}
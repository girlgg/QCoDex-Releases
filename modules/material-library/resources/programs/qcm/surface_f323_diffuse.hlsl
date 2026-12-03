uint3 f323_query_2d(Texture2D<float4> image, uint mip) {
    uint width, height, levels; image.GetDimensions(mip, width, height, levels);
    return uint3(width, height, levels);
}
uint f323_status_count() { uint count, stride; engine_preparation_skin_status.GetDimensions(count, stride); return count; }
uint f323_status_or(uint word, uint flags) { uint previous; InterlockedOr(engine_preparation_skin_status[word], flags, previous); return previous; }
// ACE2 companion coverage consumes center-interpolated inputs and the actual
// material mask / code-source35 bindings. Strict execution requires explicit
// frame, fade, scalar, locator and SamplerState inputs; native scheduling is pending.
// Default stage opt-in0 keeps the ordinary Linear cutout. Enabled-stage failures
// remain a diagnostic primary and cannot supply a Target1 contribution.
qcm_mask_Result layered_mask(Surface s) {
    if (frame.light_count.y==0u || !engine_mask_is_resident() || !engine_mask_noise_is_resident()) {
        return qcm_mask_result_failure(qcm_mask_issue_qualification);
    }
    bool provided = params.mask_frame_ready == 1.0;
    bool center = s.center_clip_position_available && s.sample_index_available;
    qcm_mask_Profile profile = qcm_mask_m9_profile(qcm_mask_ProfileInputs_make(
        qcm_mask_BoolInput_make(true, true),
        qcm_mask_BoolInput_make(provided, center),
        qcm_mask_BoolInput_make(provided, params.mask_fade_qualification == 1u),
        qcm_mask_WordsInput_make(true, params.c8), qcm_mask_WordsInput_make(true, params.r85),
        qcm_mask_WordsInput_make(true, params.r86), qcm_mask_WordsInput_make(true, params.r89)));
    qcm_mask_UV uv = qcm_mask_m9_uv(profile, qcm_mask_Vec2Input_make(provided, s.center_uv),
        qcm_mask_BoolInput_make(provided, center), qcm_mask_ScalarInput_make(provided, params.mask_time));
    // Fine derivatives and all implicit/gather samples execute before discard.
    // Invalid results carry issues; their uncomputed coordinates are only safe
    // resource-call placeholders and are never consumed as a valid material.
    precise float2 fine_x = ddx_fine(uv.value);
    precise float2 fine_y = ddy_fine(uv.value);
    qcm_mask_Taps taps = qcm_mask_four_tap_coordinates(uv,
        qcm_mask_Vec2Input_make(provided, fine_x), qcm_mask_Vec2Input_make(provided, fine_y),
        qcm_mask_BoolInput_make(provided, center), qcm_mask_ScalarInput_make(provided, params.mask_derivative_scale),
        qcm_mask_U32Input_make(provided, params.mask_packed_offsets));
    qcm_mask_Address address = qcm_mask_gather_address(profile,
        qcm_mask_Vec3Input_make(provided, float3(s.center_clip_position.xy, s.center_clip_position.w)),
        qcm_mask_BoolInput_make(provided, center), qcm_mask_Vec2Input_make(provided, params.mask_screen_scale),
        qcm_mask_ScalarInput_make(provided, params.mask_coordinate_scale),
        qcm_mask_ScalarInput_make(provided, params.mask_noise_phase),
        qcm_mask_ScalarInput_make(provided, params.mask_noise_gate));
    // DXIL ResRet lane0..3 and WGSL gather xyzw have the same tap order.
    // Original gather executes even for a nonpositive threshold gate.
    precise float4 gathered = mask_noise_texture.GatherRed(mask_noise_sampler, float3(engine_physical_uv(address.gather_uv, engine_texture_metrics.values[6]), float(int(address.layer_u32))));
    qcm_mask_Thresholds thresholds = qcm_mask_thresholds(address,
        qcm_mask_Vec4Input_make(true, gathered),
        qcm_mask_BoolInput_make(provided, true));
    precise float m0 = mask_texture.SampleBias(mask_sampler, engine_physical_uv(taps.uv0, engine_texture_metrics.values[5]), 0.0).r;
    precise float m1 = mask_texture.SampleBias(mask_sampler, engine_physical_uv(taps.uv1, engine_texture_metrics.values[5]), 0.0).r;
    precise float m2 = mask_texture.SampleBias(mask_sampler, engine_physical_uv(taps.uv2, engine_texture_metrics.values[5]), 0.0).r;
    precise float m3 = mask_texture.SampleBias(mask_sampler, engine_physical_uv(taps.uv3, engine_texture_metrics.values[5]), 0.0).r;
    qcm_mask_Result result = qcm_mask_four_sample_result(taps, thresholds,
        qcm_mask_Vec4Input_make(true, float4(m0, m1, m2, m3)),
        qcm_mask_BoolInput_make(provided, params.mask_sampler_qualification == 1u),
        qcm_mask_ScalarInput_make(params.mask_color_locator_zero_ready == 1.0, 1.0),
        qcm_mask_BoolInput_make(provided, params.mask_color_locator_zero_ready == 1.0));
    // The original nonzero locator endpoint is authored as one U32 word
    // shared across this primitive. It is not synthesized from absent mesh color.
    // Uniform producer transport supplies a constant original center endpoint;
    // active VS depth fade and PS dynamic fade remain unsupported qualifications.
    if (params.mask_color_producer_ready != 0.0) {
        if (params.mask_color_producer_ready != 1.0) {
            return qcm_mask_result_failure(qcm_mask_issue_qualification);
        }
        bool authored = params.mask_color_producer_ready == 1.0;
        qcm_mask_color_Profile color_profile = qcm_mask_color_profile(qcm_mask_color_ProfileInputs_make(
            qcm_mask_BoolInput_make(true, true),
            qcm_mask_WordsInput_make(true, params.c8), qcm_mask_WordsInput_make(true, params.r85)));
        qcm_mask_color_VertexScalar vertex = qcm_mask_color_vertex_scalar(color_profile, qcm_mask_color_VertexInputs_make(
            qcm_mask_U32Input_make(authored, params.mask_color_locator),
            qcm_mask_BoolInput_make(authored, true),
            qcm_mask_U32Input_make(authored, params.mask_packed_color_word),
            qcm_mask_BoolInput_make(authored, true)));
        qcm_mask_color_CenterScalar scalar = qcm_mask_color_uniform_center_endpoint(vertex,
            qcm_mask_BoolInput_make(authored, true), qcm_mask_BoolInput_make(provided, center),
            qcm_mask_BoolInput_make(provided, params.mask_fade_qualification == 1u));
        result = qcm_mask_four_sample_result_general_scalar(taps, thresholds,
            qcm_mask_Vec4Input_make(true, float4(m0, m1, m2, m3)),
            qcm_mask_BoolInput_make(provided, params.mask_sampler_qualification == 1u), scalar);
    }
    if (frame.light_count.z != 4u || !s.sample_index_available || s.sample_index >= 4u) {
        return qcm_mask_result_failure(result.issues | qcm_mask_issue_qualification);
    }
    return result;
}

uint evaluate_coverage(Surface s, SurfaceLitAttributes a) {
    precise float legacy_x = ddx(a.opacity);
    precise float legacy_y = ddy(a.opacity);
    uint legacy = engine_coverage(a.opacity, legacy_x, legacy_y, params.engine_alpha_cutoff);
    if (params.coverage_kind == 0u) { return legacy; }
    if (params.coverage_kind != 1u) { return 0u; }
    if (params.native_coverage_enable == 0u) { return legacy; }
    qcm_mask_Result native = layered_mask(s);
    if (params.native_coverage_enable != 1u || params.mask_preview_ready != 1.0 || !native.valid || native.issues != 0u) {
        // Failure is a visible diagnostic, not successful zero coverage.
        return 15u;
    }
    return native.coverage;
}

// F323 one-layer ordinary D caller. All readiness defaults are
// unavailable; primary surface_lit remains the existing preview approximation.
// The independent D evaluates native local inputs and original response kernels.
struct LayeredDiffuseLocal {
    uint issues; float3 color; float reflectance; float smoothness;
    float2 xy; float3 normal; float3 geometric; float occlusion;
};float4 layered_diffuse_uv() {
    return float4(float2(f16tof32(((params.r85.z << 4u) & 32752u) & 65535u), f16tof32(((params.r85.z << 4u) & 32752u) >> 16u)).x, float2(f16tof32(((params.r85.z >> 7u) & 32752u) & 65535u), f16tof32(((params.r85.z >> 7u) & 32752u) >> 16u)).x, float2(f16tof32((params.r85.w) & 65535u), f16tof32((params.r85.w) >> 16u)));
}

// Supported basic tint/S/G/octahedral local expressions. Each instance
// retains its actual bytes; no layer truncation, generic normal or green F0.
LayeredDiffuseLocal layered_diffuse_local(Surface s, float4 c, float4 n) {
    LayeredDiffuseLocal result = (LayeredDiffuseLocal)0;
    precise float4 uv = layered_diffuse_uv();
    if (!qcm_skin_lighting_finite4(c)
        || !qcm_skin_lighting_finite4(n) || any(c < ((float4)(0.0))) || any(c > ((float4)(1.0)))
        || any(n < ((float4)(0.0))) || any(n > ((float4)(1.0)))
        || !qcm_skin_lighting_finite3(s.raw_world_normal) || !qcm_skin_lighting_finite4(s.world_tangent)
        || !qcm_skin_lighting_finite4(uv) || any(uv.xy <= ((float2)(0.0)))
        || any(asuint(uv) != asuint(params.layer_uv))) {
        result.issues = 1u; return result;
    }
    precise float3 tint = float3(float(params.r88.x & 255u), float((params.r88.x >> 8u) & 255u), float((params.r88.x >> 16u) & 255u)) * asfloat(0x3b808081u);
    result.color = (((float3)(1.0)) + 1.0 * (tint * tint - ((float3)(1.0)))) * c.rgb;
    result.reflectance = (c.a * float(params.r86.x & 255u) + float((params.r86.x >> 8u) & 255u))
        * asfloat(0x3b808080u);
    result.smoothness = (n.r * float(params.r86.y & 255u) + float((params.r86.y >> 8u) & 255u))
        * asfloat(0x3b808080u);
    precise float strength = float((params.r86.y >> 16u) & 255u) * asfloat(0x3b808080u);
    precise float u = ((n.g - 0.5) * strength + 0.5) * 2.0 - 1.0;
    precise float v = ((n.a - 0.5) * strength + 0.5) * 2.0 - 1.0;
    precise float2 xy = float2((u + v) * 0.5, (u - v) * 0.5);
    precise float3 oct = float3(xy, (1.0 - abs(xy.x)) - abs(xy.y));
    precise float oct2 = dot(oct, oct);
    precise float raw_n2 = dot(s.raw_world_normal, s.raw_world_normal);
    if (!qcm_skin_lighting_finite3(oct) || !qcm_skin_lighting_finite(oct2) || oct2 <= 0.0
        || !qcm_skin_lighting_finite(raw_n2) || raw_n2 <= 0.0) { result.issues = 1u; return result; }
    precise float2 normalized_xy = oct.xy * rsqrt(oct2);
    // R85.x flags21clear selects the original identity dot2 rows.
    result.xy = float2(dot(normalized_xy, float2(1.0, 0.0)), dot(normalized_xy, float2(0.0, 1.0)));
    result.occlusion = n.b;
    precise float local_z = 1.0 - dot(result.xy, result.xy) * asfloat(0x3f19999au);
    precise float3 local_source = float3(result.xy, local_z);
    precise float local2 = dot(local_source, local_source);
    precise float3 raw_n = s.raw_world_normal;
    precise float3 raw_t = s.world_tangent.xyz;
    precise float3 raw_b = float3(raw_n.y * raw_t.z - raw_n.z * raw_t.y, raw_n.z * raw_t.x - raw_n.x * raw_t.z, raw_n.x * raw_t.y - raw_n.y * raw_t.x) * s.world_tangent.w;
    if (!qcm_skin_lighting_finite3(local_source) || !qcm_skin_lighting_finite(local2) || local2 <= 0.0
        || !qcm_skin_lighting_finite3(raw_b)) { result.issues = 1u; return result; }
    precise float inv_local = rsqrt(local2);
    precise float3 local_n = float3(inv_local * result.xy.x, inv_local * result.xy.y, local_z * inv_local);
    precise float front_sign = select(s.front_facing, 1.0, -1.0);
    precise float tangent_sign = select(front_sign < 0.0 && (params.c8.y & 4096u) != 0u, -1.0, 1.0);
    precise float3 world_source = (local_n.x * (tangent_sign * raw_t) + local_n.z * (raw_n * front_sign))
        + local_n.y * (tangent_sign * raw_b);
    precise float world2 = dot(world_source, world_source);
    if (!qcm_skin_lighting_finite3(world_source) || !qcm_skin_lighting_finite(world2) || world2 <= 0.0) {
        result.issues = 1u; return result;
    }
    result.normal = qcm_skin_f586_lod0_normal_frame(raw_n, raw_t, s.world_tangent.w,
        s.front_facing, params.c8.y, result.xy).world_normal;
    result.geometric = qcm_skin_f586_lod0_geometric_normal(raw_n, s.front_facing);
    if (!qcm_skin_lighting_finite3(result.color) || !qcm_skin_lighting_finite(result.reflectance)
        || !qcm_skin_lighting_finite(result.smoothness) || !qcm_skin_lighting_finite3(result.normal)
        || !qcm_skin_lighting_finite3(result.geometric)) { result.issues = 1u; }
    return result;
}

// Existing ordinary surface_lit primary, using its former Linear color view and
// former material mapping. This is not the original f323 S or D response.
SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    precise float2 uv = s.uv * params.layer_uv.xy + params.layer_uv.zw;
    precise float4 c = sample_primary_color(uv);
    precise float4 n = sample_primary_normal(uv);
    precise float3 tint = float3(float(params.r88.x & 255u), float((params.r88.x >> 8u) & 255u), float((params.r88.x >> 16u) & 255u)) / 255.0;
    a.albedo = ((((float3)(1.0)) + 1.0 * (tint * tint - ((float3)(1.0)))) * c.rgb) * params.color_factor.rgb;
    a.reflectance = (c.a * float(params.r86.x & 255u) + float((params.r86.x >> 8u) & 255u)) * 0.003921568393707275;
    a.smoothness = (n.r * float(params.r86.y & 255u) + float((params.r86.y >> 8u) & 255u)) * 0.003921568393707275;
    precise float strength = float((params.r86.y >> 16u) & 255u) * 0.003921568393707275;
    precise float u = 2.0 * (0.5 + (n.g - 0.5) * strength) - 1.0;
    precise float v = 2.0 * (0.5 + (n.a - 0.5) * strength) - 1.0;
    precise float2 xy0 = float2((u + v) * 0.5, (u - v) * 0.5);
    precise float3 local = float3(xy0, 1.0 - abs(xy0.x) - abs(xy0.y));
    precise float2 xy = local.xy * rsqrt(dot(local, local));
    a.normal = mat_apply_normal(s, normalize(float3(xy, 1.0 - 0.6000000238418579 * dot(xy, xy))), 1.0);
    a.occlusion = n.b;
    if (params.coverage_kind == 1u) {
        a.opacity = sample_primary_mask(uv).r;
        if (params.native_coverage_enable != 0u) {
            qcm_mask_Result native = layered_mask(s);
            if (params.native_coverage_enable != 1u || params.mask_preview_ready != 1.0 || !native.valid || native.issues != 0u) {
                a.albedo = ((float3)(0.0));
                a.emissive = float3(8.0, 0.0, 8.0);
            }
        }
    } else if (params.coverage_kind != 0u) {
        a.albedo = ((float3)(0.0));
        a.emissive = float3(8.0, 0.0, 8.0);
    }
    return a;
}

struct LayeredDiffuseMrtOutput {
    float3 diffuse : SV_Target1;
    uint coverage : SV_Coverage;
    float depth : SV_Depth;
};

LayeredDiffuseMrtOutput fs_layered_diffuse_mrt(VertexOutputDual input, bool front_facing : SV_IsFrontFace, uint sample_index : SV_SampleIndex, uint input_coverage : SV_Coverage) {
    Surface s = engine_surface_dual_at_sample(input, front_facing, sample_index);
    precise float4 raw_uv = layered_diffuse_uv();
    precise float2 uv = s.uv * raw_uv.xy + raw_uv.zw;
    // Local implicit colour/normal samples and coarse derivative operands
    // precede readiness. The original side sample has a uniform flags14..18
    // branch; no side value is consumed when that branch is inactive.
    precise float4 c = color_texture.Sample(color_sampler, engine_physical_uv(uv, engine_texture_metrics.values[1]));
    precise float4 n = normal_texture.Sample(normal_sampler, engine_physical_uv(uv, engine_texture_metrics.values[2]));
    bool side_needed = (params.r85.x & 507904u) != 0u;
    precise float4 side = ((float4)(0.0));
    if (side_needed) {
        side = side_texture.Sample(side_sampler, engine_physical_uv(uv, engine_texture_metrics.values[3]));
    }
    LayeredDiffuseLocal local = layered_diffuse_local(s, c, n);
    precise float3 geo_x = ddx_coarse(local.geometric);
    precise float3 geo_y = ddy_coarse(local.geometric);
    LayeredDiffuseMrtOutput output = (LayeredDiffuseMrtOutput)0;
    uint current_bit = 1u << sample_index;
    output.coverage = current_bit;
    output.depth = s.fragment_position.z;
    if (params.coverage_kind == 1u) {
        qcm_mask_Result native_mask = layered_mask(s);
        output.coverage = native_mask.coverage & current_bit;
        if (params.mask_preview_ready != 1.0 || !native_mask.valid || native_mask.issues != 0u
            || output.coverage == 0u || (input_coverage & current_bit) == 0u) { discard; }
    } else if (params.coverage_kind != 0u) { discard; }
    uint2 viewport = engine_preparation_extent.viewport.xy;
    uint2 grid = engine_preparation_extent.grid.xy;
    if (local.issues != 0u || params.preview_diffuse_ready != 1.0 || params.preview_owner_domain_ready != 1.0
        || frame.light_count.y==0u || !engine_color_is_resident() || !engine_normal_is_resident()
        || (side_needed && !engine_side_is_resident()) || !engine_brdf_energy_is_resident()
        || params.view_position_ready != 1.0 || params.filter_ready != 1.0
        || params.instance_tint_ready != 1.0 || !qcm_skin_lighting_finite3(params.instance_tint)
        || any(params.color_factor != ((float4)(1.0)))
        || sample_index >= 4u || frame.light_count.z != 4u || any(viewport == ((uint2)(0u)))
        || any(grid != viewport * 2u) || any(f323_query_2d(engine_scene_sample_depth, 0u).xy != grid)
        || !qcm_skin_lighting_finite3(s.fragment_position.xyz) || any(s.fragment_position.xy < ((float2)(0.0)))
        || any(s.fragment_position.xy >= ((float2)(viewport)))
        || !qcm_skin_lighting_finite(params.position_units_scale) || params.position_units_scale <= 0.0
        || !qcm_skin_lighting_finite(params.camera9_z) || !qcm_skin_lighting_finite3(geo_x) || !qcm_skin_lighting_finite3(geo_y)) { discard; }
    uint2 pixel = ((uint2)(s.fragment_position.xy));
    uint2 cell = pixel * 2u + uint2(sample_index & 1u, sample_index >> 1u);
    uint word = cell.y * grid.x + cell.x;
    if (word >= f323_status_count()) { discard; }
    precise float depth = engine_scene_sample_depth.Load(int3(((int2)(cell)), 0)).g;
    if (!qcm_skin_lighting_finite(depth) || depth != s.fragment_position.z) { discard; }
    // f323 uses SAT(G), unlike f586's .8*SAT(G). Qualify the
    // perturbation/log2 operand before calling the shared original filter.
    precise float smoothness = qcm_skin_lighting_sat(local.smoothness);
    precise float derivative_scale = params.camera9_z * asfloat(0x3eb504f3u);
    precise float3 perturb = (abs(geo_y) + abs(geo_x)) * derivative_scale + local.geometric;
    precise float perturb2 = dot(perturb, perturb);
    if (!qcm_skin_lighting_finite3(perturb) || !qcm_skin_lighting_finite(perturb2) || perturb2 <= 0.0) { discard; }
    precise float inv_perturb = rsqrt(perturb2);
    precise float3 perturbed = float3(inv_perturb * perturb.x, perturb.y * inv_perturb, perturb.z * inv_perturb);
    precise float r = max(1.0 - smoothness, asfloat(0x3cf5c28fu));
    precise float r2 = r * r;
    precise float r4 = r2 * r2;
    precise float filtered4 = max(r4 - (dot(perturbed, local.geometric) - 1.0) * asfloat(0x3c5e5bd8u), 0.0);
    if (!qcm_skin_lighting_finite(filtered4) || filtered4 <= 0.0) { discard; }
    precise float roughness = qcm_skin_f586_lod0_filtered_roughness(smoothness, local.geometric, geo_x, geo_y, params.camera9_z);
    // Original t24 packed half RGB is an independent explicit semantic input.
    // Keep original instanceTint * localColor order; no native tint=1 claim.
    precise float3 selected_color = params.instance_tint * local.color;
    qcm_LayeredDiffuseSplit split = qcm_layered_diffuse_split(qcm_LayeredDiffuseRGBInput_make(true, selected_color), qcm_LayeredDiffuseScalarInput_make(true, local.reflectance));
    if (split.issues != 0u) { discard; }
    qcm_LayeredDiffuseProfileInputs profile = qcm_LayeredDiffuseProfileInputs_make(
        qcm_LayeredDiffuseU32Input_make(true, params.original_loop_count), qcm_LayeredDiffuseWordsInput_make(true, params.c8),
        qcm_LayeredDiffuseU32Input_make(true, params.runtime_flags), qcm_LayeredDiffuseU32Input_make(true, params.r85.x),
        qcm_LayeredDiffuseU32Input_make(true, params.r85.y), qcm_LayeredDiffuseU32Input_make(true, params.r86.z),
        qcm_LayeredDiffuseU32Input_make(true, params.r90.w), qcm_LayeredDiffuseU32Input_make(true, params.overlay_qualification),
        qcm_LayeredDiffuseI32Input_make(true, params.local_enable));
    qcm_LayeredDiffuseMaterial material = qcm_layered_diffuse_material(profile, qcm_LayeredDiffuseMaterialInputs_make(
        qcm_LayeredDiffuseRGBInput_make(true, split.cd), qcm_LayeredDiffuseRGBInput_make(true, split.f0),
        qcm_LayeredDiffuseRGBInput_make(true, local.normal), qcm_LayeredDiffuseScalarInput_make(true, local.occlusion),
        qcm_LayeredDiffuseScalarInput_make(true, 1.0), qcm_LayeredDiffuseScalarInput_make(true, roughness),
        qcm_LayeredDiffuseScalarInput_make(true, 0.0), qcm_LayeredDiffuseScalarInput_make(true, 0.0),
        qcm_LayeredDiffuseScalarInput_make(true, 0.0), qcm_LayeredDiffuseRGBAInput_make(side_needed && engine_side_is_resident(), side)));
    qcm_LayeredDiffuseView view = qcm_layered_diffuse_view(material, qcm_LayeredDiffuseRGBInput_make(true,
        (s.world_position - frame.camera_exposure.xyz) * params.position_units_scale));
    qcm_LayeredDiffuseUV ambient_uv = qcm_layered_diffuse_ambient_lut_uv(material, view);
    qcm_LayeredDiffuseUV main_uv = qcm_layered_diffuse_main_lut_uv(material,
        qcm_LayeredDiffuseRGBInput_make(params.main_ready == 1.0, params.main_direction),
        qcm_LayeredDiffuseI32Input_make(params.main_ready == 1.0, params.main_smoothness_mode),
        qcm_LayeredDiffuseScalarInput_make(params.main_ready == 1.0, params.main_smoothness_multiplier));
    // No inherited/fallback LUT value enters a qualified result.
    precise float4 ambient_lut = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(ambient_uv.value, engine_texture_metrics.values[4]), 0.0);
    precise float4 main_lut = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(main_uv.value, engine_texture_metrics.values[4]), 0.0);
    bool ambient_ready = params.ambient_ready == 1.0;
    qcm_LayeredDiffuseContribution ambient = qcm_layered_diffuse_ambient(material, view, qcm_LayeredDiffuseAmbientInputs_make(
        qcm_LayeredDiffuseRGBInput_make(ambient_ready, params.front_irradiance),
        qcm_LayeredDiffuseRGBAInput_make(ambient_ready, params.entity48_rgba),
        qcm_LayeredDiffuseScalarInput_make(ambient_ready, params.effective_entity_k16),
        qcm_LayeredDiffuseScalarInput_make(ambient_ready, params.scene7_x),
        qcm_LayeredDiffuseRGBAInput_make(ambient_uv.issues == 0u, ambient_lut)));
    bool main_ready = params.main_ready == 1.0;
    qcm_LayeredDiffuseContribution main = qcm_layered_diffuse_main(material, view, qcm_LayeredDiffuseMainInputs_make(
        qcm_LayeredDiffuseRGBInput_make(main_ready, params.main_direction),
        qcm_LayeredDiffuseScalarInput_make(main_ready, params.main_control_w),
        qcm_LayeredDiffuseRGBInput_make(main_ready, params.main_radiance),
        qcm_LayeredDiffuseScalarInput_make(main_ready, params.main_exposure),
        qcm_LayeredDiffuseI32Input_make(main_ready, params.main_smoothness_mode),
        qcm_LayeredDiffuseScalarInput_make(main_ready, params.main_smoothness_multiplier),
        qcm_LayeredDiffuseRGBInput_make(params.main_visibility_ready == 1.0, params.main_visibility),
        qcm_LayeredDiffuseRGBAInput_make(main_uv.issues == 0u, main_lut)));
    qcm_LayeredDiffuseIncoming incoming = qcm_layered_diffuse_incoming(material, ambient, main);
    qcm_LayeredDiffuseTarget1 target1 = qcm_layered_diffuse_target1(material, incoming,
        qcm_LayeredDiffuseScalarInput_make(params.entity_scale_ready == 1.0, params.entity_scale));
    // Signed original core remains intact. Unsigned preview transport only
    // admits its explicitly qualified finite nonnegative output domain.
    if (target1.issues != 0u || any(target1.value.rgb < ((float3)(0.0)))) { discard; }
    uint old = f323_status_or(word, 0x20000000u | 0x40000000u);
    // Status records the qualified role, not which color write wins. Valid
    // co-depth donors use normal blend-disabled Target1 replacement. Preserve
    // skin-owner and orphan-role rejection and every existing issue bit.
    bool previous_donor = (old & 0x20000000u) != 0u;
    bool previous_d_valid = (old & 0x40000000u) != 0u;
    if ((old & 0x80000000u) != 0u || previous_donor != previous_d_valid) {
        f323_status_or(word, 0x800000u); discard;
    }
    output.diffuse = target1.value.rgb;
    return output;
}
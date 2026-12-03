// Complete value records and forward-used function declarations.



struct SkinF586SampleAddress {
    uint issues; uint2 pixel; uint2 grid; uint word; bool eligible; float depth;
};
struct SkinF586MrtOutput {
    float3 specular : SV_Target0;
    float3 diffuse : SV_Target1;
    float4 albedo : SV_Target2;
    float2 aux : SV_Target3;
    uint coverage : SV_Coverage;
    float depth : SV_Depth;
};
SkinF586Derivatives SkinF586Derivatives_make(bool provided, float3 geometric_operand, float nv_operand, float3 geometric_x, float3 geometric_y, float nv_x, float nv_y);
bool skin_f586_sample_domain(float4 c, float4 n, float4 side);
SkinF586Local skin_f586_local(Surface s, float4 c, float4 n, float4 side);
SurfaceSkinF586Attributes evaluate_material(Surface s);
SkinF586Derivatives skin_f586_coarse_derivatives(float3 geo, float nv);
SkinF586ProducerInputs skin_f586_preview_inputs(Surface s);
SkinF586Producer skin_f586_produce(Surface s, SurfaceSkinF586Attributes a, SkinF586Derivatives derivatives, SkinF586ProducerInputs input);
SkinF586Producer skin_f586_render_producer(Surface s, SurfaceSkinF586Attributes a);
SkinF586SampleAddress skin_f586_replay_address(Surface s);
qcm_SkinLocalRow f586_local_row(uint media_height);
uint3 f586_query_2d(Texture2D<float4> image, uint mip) { uint w,h,levels; image.GetDimensions(mip,w,h,levels); return uint3(w,h,levels); }
uint f586_status_count() { uint count,stride; engine_preparation_skin_status.GetDimensions(count,stride); return count; }
uint f586_status_or(uint word,uint flags) { uint previous; InterlockedOr(engine_preparation_skin_status[word],flags,previous); return previous; }
// Current file validity and uploaded source mips replace CPU proof parameters.
// Inactive original f586 single-layer LOD0 producer preparation.
// PS DXBC f586a61011d8aaf14f882caaf8cf9cec6dbd96d5080f800984cc209e3a4e70cc.
// Original text 7510f68685cb6c42aa7777bbd515712c050cf6f99fb2d54f856e419a61f60cb2.
// Authored preview caller: original S/D, typed aux, and main547b core resolve.
// Original frame recovery and whole-shader acceptance remain separate.
// All payloads are usable only when their public issues field is zero.

static const uint skin_f586_issue_missing_local = 0x10000u;
static const uint skin_f586_issue_local_domain = 0x40000u;
static const uint skin_f586_issue_preview_context = 0x80000u;
static const uint skin_f586_issue_derivative_operand = 0x100000u;
static const uint skin_f586_issue_sample_metadata = 0x200000u;


SkinF586Derivatives SkinF586Derivatives_make(bool provided, float3 geometric_operand, float nv_operand, float3 geometric_x, float3 geometric_y, float nv_x, float nv_y) { SkinF586Derivatives result_struct = {provided, geometric_operand, nv_operand, geometric_x, geometric_y, nv_x, nv_y}; return result_struct; }



bool skin_f586_sample_domain(float4 c, float4 n, float4 side) {
    return qcm_skin_lighting_finite4(c) && qcm_skin_lighting_finite4(n)
        && qcm_skin_lighting_finite4(side)
        && all(c >= ((float4)(0.0))) && all(c <= ((float4)(1.0)))
        && all(n >= ((float4)(0.0))) && all(n <= ((float4)(1.0)))
        && all(side >= ((float4)(0.0))) && all(side <= ((float4)(1.0)));
}

SkinF586Local skin_f586_local(Surface s, float4 c, float4 n, float4 side) {
    SkinF586Local result = (SkinF586Local)0;
    if ((select(engine_source_record_validated(), 1.0, 0.0)) != 1.0) { result.issues |= skin_f586_issue_missing_local; }
    if (!skin_f586_sample_domain(c, n, side) || !qcm_skin_lighting_finite3(s.raw_world_normal)
        || !qcm_skin_lighting_finite4(s.world_tangent) || !qcm_skin_lighting_finite4(params.layer_uv)
        || any(params.layer_uv.xy <= ((float2)(0.0)))) {
        result.issues |= skin_f586_issue_local_domain;
    }
    if (result.issues != 0u) { return result; }
    // Original basic color/S: native tint uses 3b808081, S/G use 3b808080.
    // No tint-mask, nonlinear color, G-remap or emission branch is admitted.
    precise float3 tint = float3(float(params.r88.x & 255u), float((params.r88.x >> 8u) & 255u), float((params.r88.x >> 16u) & 255u)) * asfloat(0x3b808081u);
    result.color = (((float3)(1.0)) + 1.0 * (tint * tint - ((float3)(1.0)))) * c.rgb;
    result.reflectance = (c.a * float(params.r86.x & 255u) + float((params.r86.x >> 8u) & 255u))
        * asfloat(0x3b808080u);
    result.smoothness = (n.r * float(params.r86.y & 255u) + float((params.r86.y >> 8u) & 255u))
        * asfloat(0x3b808080u);
    // PS2573-2635: octahedral GA; the declared primary Translate path has identity rows.
    precise float strength = float((params.r86.y >> 16u) & 255u) * asfloat(0x3b808080u);
    precise float u = ((n.g - 0.5) * strength + 0.5) * 2.0 - 1.0;
    precise float v = ((n.a - 0.5) * strength + 0.5) * 2.0 - 1.0;
    precise float x = (u + v) * 0.5;
    precise float y = (u - v) * 0.5;
    precise float z = (1.0 - abs(x)) - abs(y);
    precise float3 oct = float3(x, y, z);
    precise float oct2 = dot(oct, oct);
    precise float raw_n2 = dot(s.raw_world_normal, s.raw_world_normal);
    if (!qcm_skin_lighting_finite3(oct) || !qcm_skin_lighting_finite(oct2)
        || !qcm_skin_lighting_finite(raw_n2) || oct2 <= 0.0 || raw_n2 <= 0.0) {
        result.issues = skin_f586_issue_local_domain; return result;
    }
    precise float2 xy = oct.xy * rsqrt(oct2);
    result.normal_xy = float2(dot(xy, float2(1.0, 0.0)), dot(xy, float2(0.0, 1.0)));
    result.micro_shadow = n.b;
    // Qualify the same original world-source norm before the unchecked pure
    // mapping helper. No epsilon, GS tangent repair or sign(Tw) substitution.
    precise float front_sign = select(s.front_facing, 1.0, -1.0);
    precise float3 raw_n = s.raw_world_normal;
    precise float3 raw_t = s.world_tangent.xyz;
    precise float3 raw_b = float3(raw_n.y * raw_t.z - raw_n.z * raw_t.y, raw_n.z * raw_t.x - raw_n.x * raw_t.z, raw_n.x * raw_t.y - raw_n.y * raw_t.x) * s.world_tangent.w;
    precise float local_z = 1.0 - dot(result.normal_xy, result.normal_xy) * asfloat(0x3f19999au);
    precise float3 local_source = float3(result.normal_xy, local_z);
    precise float local2 = dot(local_source, local_source);
    if (!qcm_skin_lighting_finite3(local_source) || !qcm_skin_lighting_finite(local2) || local2 <= 0.0) {
        result.issues = skin_f586_issue_local_domain; return result;
    }
    precise float inv_local = rsqrt(local2);
    precise float3 local_n = float3(inv_local * result.normal_xy.x, inv_local * result.normal_xy.y, local_z * inv_local);
    // Validate the same current native backface operation as the mapping helper.
    precise float tangent_sign = select(!s.front_facing && (params.c8.y & 4096u) != 0u, -1.0, 1.0);
    precise float3 world_source = (local_n.x * (tangent_sign * raw_t) + local_n.z * (raw_n * front_sign))
        + local_n.y * (tangent_sign * raw_b);
    precise float world2 = dot(world_source, world_source);
    if (!qcm_skin_lighting_finite3(raw_b) || !qcm_skin_lighting_finite3(world_source)
        || !qcm_skin_lighting_finite(world2) || world2 <= 0.0) {
        result.issues = skin_f586_issue_local_domain; return result;
    }
    qcm_skin_f586_lod0_NormalFrame mapped = qcm_skin_f586_lod0_normal_frame(raw_n, raw_t, s.world_tangent.w,
        s.front_facing, params.c8.y, result.normal_xy);
    result.world_normal = mapped.world_normal;
    if (params.f586_sh_mode == 0) {
        result.geometric_normal = qcm_skin_f586_lod0_geometric_normal(raw_n, s.front_facing);
    } else if (params.f586_sh_mode == 1) {
        // Current interpolated preview RAW_NORMAL and front sign, not recovered VS semantics.
        result.sh_geometry = qcm_f586_post_single_geometry(qcm_F586PGate_make(1u,1u,1u),raw_n,s.front_facing);
        result.issues |= result.sh_geometry.issues;
        if (result.sh_geometry.computed != 1u) { result.issues |= skin_f586_issue_local_domain; }
        if (result.issues != 0u) { return result; }
        result.geometric_normal = result.sh_geometry.normal;
    } else {
        result.issues |= skin_f586_issue_local_domain; return result;
    }
    qcm_skin_f586_lod0_DiffuseF0 material_color = qcm_skin_f586_lod0_diffuse_f0(result.color, result.reflectance);
    result.diffuse = material_color.diffuse; result.f0 = material_color.f0;
    precise float thickness_half = float2(f16tof32(((params.r87.z << 4u) & 32752u) & 65535u), f16tof32(((params.r87.z << 4u) & 32752u) >> 16u)).x;
    if (!qcm_skin_lighting_finite(thickness_half) || thickness_half < 0.0) {
        result.issues = skin_f586_issue_local_domain; return result;
    }
    qcm_skin_f586_lod0_SideInputs side_inputs = qcm_skin_f586_lod0_side_14_16_24(side, params.r86.z, params.r87.z);
    result.mean_free_path = side_inputs.mean_free_path; result.thickness = side_inputs.thickness;
    // PS4663-4717: opaque Burley backDiffuse, not Beer/alpha/behind-scene color.
    result.back_transmission = qcm_skin_f586_lod0_burley_bit22_clear(result.diffuse,
        result.mean_free_path, result.thickness);
    result.ordinary_smoothness = qcm_skin_f586_lod0_smoothness_08(result.smoothness);
    if (!qcm_skin_lighting_finite3(result.color) || !qcm_skin_lighting_finite(result.reflectance)
        || !qcm_skin_lighting_finite(result.smoothness) || !qcm_skin_lighting_finite3(result.world_normal)
        || !qcm_skin_lighting_finite3(result.geometric_normal) || !qcm_skin_lighting_finite3(result.diffuse)
        || !qcm_skin_lighting_finite3(result.f0) || !qcm_skin_lighting_finite3(result.mean_free_path)
        || !qcm_skin_lighting_finite(result.thickness) || !qcm_skin_lighting_finite3(result.back_transmission)
        || !qcm_skin_lighting_finite(result.ordinary_smoothness)) {
        result.issues = skin_f586_issue_local_domain;
    }
    return result;
}

SurfaceSkinF586Attributes evaluate_material(Surface s) {
    precise float2 uv = s.uv * params.layer_uv.xy + params.layer_uv.zw;
    // Direct implicit samples are intentional: native producer may not consume
    // inspector texturing-toggle substitutes. Original s9/s11 WRAP is proved;
    // filter/aniso/bias is the explicitly declared preview policy, not a capture.
    // Generic physical allocation mapping preserves each declared logical
    // address policy if the upload pads a mip. These indices are the manifest's
    // stable texture declaration order, not original private resource slots.
    precise float4 c = color_texture.Sample(color_sampler, engine_physical_uv(uv, engine_texture_metrics.values[0]));
    precise float4 n = normal_texture.Sample(normal_sampler, engine_physical_uv(uv, engine_texture_metrics.values[1]));
    precise float4 side = side_texture.Sample(side_sampler, engine_physical_uv(uv, engine_texture_metrics.values[2]));
    return SurfaceSkinF586Attributes_make(skin_f586_local(s, c, n, side));
}

// Invoke unconditionally in the caller's valid fragment derivative stage,
// BEFORE any nonuniform issues branch. Arguments must already be qualified.
// geo=normalized signed rawN; nv=SAT(dot(mappedN,-normalize(cameraRelativeP))).
// Original dNv operand is %6658, not %6657/raw Nv. Sample-frequency derivatives
// remain an explicit preview quad policy; original GPU quad behavior unmeasured.
SkinF586Derivatives skin_f586_coarse_derivatives(float3 geo, float nv) {
    return SkinF586Derivatives_make(true, geo, nv, ddx_coarse(geo), ddy_coarse(geo),
        ddx_coarse(nv), ddy_coarse(nv));
}

// Authored endpoints stay visible and separately provided. This helper does
// not recover CB/entity/SH/probes/shadows, native matrix transforms or overlays.
SkinF586ProducerInputs skin_f586_preview_inputs(Surface s) {
    SkinF586ProducerInputs result = (SkinF586ProducerInputs)0;
    result.provided = params.authored_preview_ready == 1.0;
    result.local_unmodified = params.local_unmodified_preview == 1.0;
    result.runtime_flags = params.runtime_flags;
    result.view_position_provided = params.view_position_ready == 1.0
        && qcm_skin_lighting_finite(params.position_units_scale) && params.position_units_scale > 0.0;
    // Generic display/world geometry is an explicit preview basis. This scale
    // supplies source-expression units; it is not the original reconstruction.
    result.camera_relative_position = (s.world_position - frame.camera_exposure.xyz) * params.position_units_scale;
    result.camera9_z = params.camera9_z;
    result.entity_k8 = params.entity_k8; result.entity_k16 = params.entity_k16;
    result.entity_e12 = params.entity_e12; result.entity_color = params.entity_color;
    result.entity48 = params.entity48;
    result.scene7_x = params.scene7_x; result.scene7_y = params.scene7_y; result.scene7_z = params.scene7_z;
    result.front_irradiance = params.front_irradiance;
    result.back_irradiance = params.back_irradiance; result.reflection_radiance = params.reflection_radiance;
    result.main.provided = params.main_ready == 1.0;
    result.main.direction = params.main_direction; result.main.control_w = params.main_control_w;
    result.main.radiance_rgb = params.main_radiance; result.main.exposure = params.main_exposure;
    result.main.width_normalization = params.main_width_normalization; result.main.cap_threshold = params.main_cap_threshold;
    result.main.smoothness_mode = params.main_smoothness_mode; result.main.smoothness_multiplier = params.main_smoothness_multiplier;
    result.main.visibility_provided = params.main_visibility_ready == 1.0;
    result.main.visibility_rgb = params.main_visibility;
    result.main.self_visibility_provided = params.self_visibility_ready == 1.0;
    result.main.self_visibility = params.self_visibility; result.main.scene724_x = params.scene724_x;
    // t31 samples are filled only by the real provider-bound texture below.
    result.local_list_provided = params.local_list_ready == 1.0; result.scene71_x = params.scene71_x;
    result.mfp_provided = params.mfp_ready == 1.0; result.camera8_z = params.camera8_z;
    result.scene133_z = params.scene133_z; result.scene273_x = params.scene273_x; result.scene273_y = params.scene273_y;
    result.mark = params.mark; result.instance_scale = params.instance_scale;
    result.sample_count = params.sample_count;
    return result;
}

// Callable bounded original producer, shared without parameter changes by
// primary shading, typed-aux geometry and independent S/D replay.
// Caller must establish real required binding provenance AND propagate dynamic
// issues to visible inspection before accepting any native output. Invalid
// transport payloads must not be used as black, discard or legacy fallback.
SkinF586Producer skin_f586_produce(Surface s, SurfaceSkinF586Attributes a, SkinF586Derivatives derivatives, SkinF586ProducerInputs input) {
    SkinF586Producer result = (SkinF586Producer)0;
    result.issues = a.local.issues;
    if (!input.provided || !input.local_unmodified || !input.view_position_provided) {
        result.issues |= skin_f586_issue_preview_context;
    }
    // Only the investigated ordinary class and independent defer flag are
    // accepted by this bounded entry; other runtime feature bits are not guessed.
    if ((input.runtime_flags & ~128u) != 0u) { result.issues |= qcm_skin_lighting_issue_classification; }
    if (!s.sample_index_available || input.sample_count != 4u || s.sample_index >= input.sample_count) {
        result.issues |= skin_f586_issue_sample_metadata;
    }
    if (!derivatives.provided || any(asuint(derivatives.geometric_operand)
        != asuint(a.local.geometric_normal))) { result.issues |= skin_f586_issue_derivative_operand; }
    if (result.issues != 0u) { return result; }
    qcm_SkinLightScalar roughness = qcm_skin_lighting_filtered_roughness(true, a.local.ordinary_smoothness,
        a.local.geometric_normal, derivatives.geometric_x, derivatives.geometric_y, input.camera9_z);
    qcm_SkinLightScalar second = qcm_skin_lighting_second_smoothness(a.local.smoothness);
    result.issues |= roughness.issues | second.issues;
    if (result.issues != 0u) { return result; }
    // Actual intact local aux/extraDiffuse/film/hAmount/hMaterial/emission=0.
    // This is the proved inactive local branch; frame h below is separate.
    result.material = qcm_skin_lighting_material(true, params.c8, input.runtime_flags, params.r85.x, 1u,
        a.local.diffuse, a.local.f0, a.local.world_normal, a.local.micro_shadow, 1.0,
        roughness.value, second.value, a.local.back_transmission, ((float3)(0.0)),
        0.0, 0.0, 0.0, 0.0, 0.0, ((float3)(0.0)));
    result.view = qcm_skin_lighting_view(input.view_position_provided, result.material, input.camera_relative_position);
    result.issues |= result.material.issues | result.view.issues;
    if (result.issues != 0u) { return result; }
    if (asuint(derivatives.nv_operand) != asuint(result.view.nv)) {
        result.issues |= skin_f586_issue_derivative_operand; return result;
    }
    // PS7810-7883: DIRECT fragment builtin position.w. Never take its inverse
    // or substitute decoded depth/native distance. Unit/preview coefficients
    // are explicit input; sample-layer UAV addressing/storage belongs to caller.
    result.aux = qcm_skin_lighting_screen_mfp(result.material, input.mfp_provided,
        a.local.mean_free_path, s.fragment_position.w, input.camera8_z, input.scene133_z,
        input.scene273_x, input.scene273_y, input.mark);
    result.issues |= result.aux.issues;
    if ((select(engine_brdf_energy_has_source_mip(0u) && engine_brdf_energy_has_source_mip_chain(), 1.0, 0.0)) != 1.0 || any(f586_query_2d(brdf_energy_texture, 0).xy != ((uint2)(64u)))
        || f586_query_2d(brdf_energy_texture, 0u).z != 1u) { result.issues |= qcm_skin_lighting_issue_missing_input; }
    if (result.issues != 0u) { return result; }
    qcm_SkinLightUV view_uv = qcm_skin_lighting_view_lut_uv(result.view.nv, roughness.value);
    result.issues |= view_uv.issues;
    if (result.issues != 0u) { return result; }
    // True t31 full RGBA16F, native s3 clamp/linear/LOD0. Pure energy reads B/A.
    precise float4 view_sample = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(view_uv.value, engine_texture_metrics.values[3]), 0.0);
    qcm_SkinLightScalar frame_h = qcm_skin_lighting_frame_h(true, derivatives.nv_x, derivatives.nv_y,
        input.entity_e12, input.scene7_y, input.scene7_z);
    precise float3 front_irradiance = input.front_irradiance;precise float3 back_irradiance = input.back_irradiance;
    precise float3 reflection_radiance = input.reflection_radiance;
    qcm_F586PostReflection reflection = (qcm_F586PostReflection)0;
    bool active_sh = params.f586_sh_mode==1&&(result.material.raw_r8.z&0x100000u)==0u;
    if (params.f586_reflection_mode!=0&&params.f586_reflection_mode!=1) {
        result.issues|=qcm_skin_lighting_issue_control;return result;
    }
    if (params.f586_reflection_mode==1&&params.f586_sh_mode!=1) {
        result.issues|=qcm_skin_lighting_issue_control;return result;
    }
    if (active_sh) {
        // Existing own local, preview runtime and true resource gates have
        // already passed. This is origin1 source-reference input, not native SH.
        qcm_F586PGate sh_gate = qcm_F586PGate_make(select(input.provided, 1u, 0u),1u,1u);
        qcm_F586PostSH sh = qcm_f586_post_single_sh(sh_gate,result.material,a.local.sh_geometry,
            params.f586_sh_selfvis0,s.front_facing,input.camera_relative_position,result.view,
            asuint(params.f586_sh_features3866),asuint(params.f586_sh_material_list172),
            params.f586_sh_scene726,params.f586_sh_scene42_y,params.f586_sh_selfvis_w,params.f586_sh_scalar77,a.local.ordinary_smoothness,
            params.f586_sh_scene30_xy,asuint(params.f586_sh_scene30_w),asuint(input.main.scene724_x),
            params.f586_sh_red,params.f586_sh_green,params.f586_sh_blue);
        result.issues|=sh.issues;if (sh.computed!=1u) {result.issues|=qcm_f586p_qualification;}
        if (result.issues!=0u) {return result;}
        front_irradiance=sh.front7232;back_irradiance=sh.back7236;
        if (params.f586_reflection_mode==1) {
            qcm_F586PostReflectionPlan reflection_plan = qcm_f586_post_reflection_plan(result.material,sh,result.view.nv,true,view_sample);
            result.issues|=reflection_plan.issues;if (reflection_plan.computed!=1u) {result.issues|=qcm_f586p_qualification;}
            if (result.issues!=0u) {return result;}
            precise float3 h_sample = ((float3)(0.0));bool h_sample_provided = false;
            // Old9 material gate already rejects any H input. Keep that domain.
            if (reflection_plan.h_required) {result.issues|=qcm_f586p_unsupported;return result;}
            reflection=qcm_f586_post_reflection_direct(result.material,reflection_plan,h_sample_provided,h_sample,
                qcm_F586PWord_make(sh_gate,asuint(params.f586_reflection_scene234_x)),
                qcm_F586PScalar_make(sh_gate,params.f586_reflection_scene235_y),
                qcm_F586PVec4_make(sh_gate,params.f586_reflection_scene384),
                qcm_F586PVec2_make(sh_gate,params.f586_reflection_scene383_zw));
            result.issues|=reflection.issues;if (reflection.computed!=1u) {result.issues|=qcm_f586p_qualification;}
            if (result.issues!=0u) {return result;}
            reflection_radiance=reflection.radiance9699;
        }
    }
    qcm_SkinLightEntityResponse entity = qcm_skin_lighting_entity_response(true, a.local.diffuse, result.view.nv,
        front_irradiance, ((float3)(0.0)), input.entity_k8, input.entity_k16,
        input.entity_color, input.entity48, input.scene7_x, frame_h);
    qcm_SkinLightAmbientInputs ambient_inputs = qcm_SkinLightAmbientInputs_make(input.provided, front_irradiance,
        back_irradiance, reflection_radiance, entity, true, view_sample);
    if (active_sh&&params.f586_reflection_mode==1) {
        result.ambient=qcm_f586_post_ambient_reflection(result.material,result.view.nv,ambient_inputs,reflection);
    } else {
        result.ambient = qcm_skin_lighting_ambient(result.material, result.view.nv, ambient_inputs);
    }
    result.issues |= frame_h.issues | entity.issues | result.ambient.issues;
    if (result.issues != 0u) { return result; }
    qcm_SkinLightMainInputs main_inputs = input.main;
    // Original main inactive gates must precede its LUT/half-vector branches.
    // Finite control/visibility qualification is still done by the pure main.
    bool main_samples = main_inputs.provided && qcm_skin_lighting_finite(main_inputs.control_w)
        && main_inputs.control_w >= -1.0;
    if (main_samples && main_inputs.control_w >= 0.0) {
        main_samples = main_inputs.visibility_provided && qcm_skin_lighting_finite3(main_inputs.visibility_rgb)
            && min(main_inputs.visibility_rgb.x, min(main_inputs.visibility_rgb.y, main_inputs.visibility_rgb.z))
                >= asfloat(0x38800000u);
    }
    if (main_samples) {
        precise float multiplier = select(main_inputs.smoothness_mode == 2, 1.0, main_inputs.smoothness_multiplier);
        precise float g1 = multiplier * (1.0 - roughness.value);
        precise float raw_nl = dot(main_inputs.direction, result.material.normal);
        qcm_SkinLightUV main_uv = qcm_skin_lighting_main_lut_uv(raw_nl, g1);
        result.issues |= main_uv.issues;
        if (result.issues != 0u) { return result; }
        main_inputs.t31_rgba = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(main_uv.value, engine_texture_metrics.values[3]), 0.0);
        main_inputs.t31_sample_provided = true;
    }
    result.main = qcm_skin_lighting_main(result.material, result.view, result.ambient, main_inputs);
    uint local_issues = qcm_skin_lighting_local_list_issues(result.material, input.local_list_provided, input.scene71_x);
    qcm_SkinLightMain local = (qcm_SkinLightMain)0;
    if (input.scene71_x != 0 && (result.material.raw_r8.x & 0x10000000u) == 0u) {
        qcm_SkinLocalRow row = f586_local_row(params.f586_local_media_height_word);
        qcm_SkinLocalPlan plan = qcm_skin_lighting_local_plan(result.material,result.view,input.local_list_provided,input.scene71_x,row,input.camera_relative_position,result.material.occlusion,main_inputs.exposure,main_inputs.self_visibility_provided,main_inputs.self_visibility,main_inputs.scene724_x);
        local_issues=plan.issues;
        local.issues=plan.issues;
        if (plan.issues==0u&&plan.light_active) {
            precise float4 energy_sample = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(plan.uv,engine_texture_metrics.values[3]), 0.0);
            local=qcm_skin_lighting_local_finish(result.material,result.ambient,plan,true,energy_sample);
        }
        local_issues|=local.issues;
    }
    result.lighting=qcm_skin_lighting_local_add(qcm_skin_lighting_combine(result.ambient,result.main,local_issues),local);
    result.mrt = qcm_skin_lighting_terminal(result.material, result.lighting, result.aux,
        input.provided, input.instance_scale, input.runtime_flags);
    result.issues |= result.main.issues | local_issues | result.lighting.issues | result.mrt.issues;
    return result;
}

// Coarse derivatives are always evaluated before issue or visibility branches.
// This preliminary view uses the same mapped normal and original SAT Nv as
// the producer; it does not substitute the geometric normal or generic V.
// Explicit scene preview: preserve the proved local attributes and native S/D
// encoding, while the viewport owns illumination and length units. No authored
// readiness flag or unavailable game frame endpoint is promoted to ready.
SkinF586Producer skin_f586_scene_producer(Surface s, SurfaceSkinF586Attributes a) {
    SkinF586Producer result = (SkinF586Producer)0;
    result.issues = a.local.issues;
    if (params.preview_scene != 1u || frame.light_count.z != 4u) {
        result.issues |= skin_f586_issue_preview_context;
    }
    if (result.issues != 0u) return result;
    qcm_SkinPreviewLight light = qcm_skin_preview_light(s, a.local.world_normal,
        1.0 - saturate(a.local.ordinary_smoothness), a.local.f0, a.local.micro_shadow,
        a.local.back_transmission / max(a.local.diffuse, 0.0001));
    float3 root = sqrt(a.local.diffuse);
    // Instance scale is already present in preview geometry. Express its MFP
    // in the common source-unit depth domain used by the resolve.
    float3 mfp = a.local.mean_free_path * s.object_scale;
    result.aux.enabled = max(mfp.x, max(mfp.y, mfp.z)) > 0.0;
    result.aux.write_albedo = result.aux.enabled;
    result.aux.encoded_mfp = result.aux.enabled ? max(mfp * 0.5, 1.0 / 255.0) : float3(0, 0, 0);
    result.aux.albedo_write = float4(root, result.aux.encoded_mfp.x);
    result.aux.aux_write = float4(result.aux.encoded_mfp.yz, 0, 0);
    result.mrt.target0 = float4(light.specular, 0);
    result.mrt.target1 = float4(min(light.diffuse * root, 32255.0), 0);
    if (!result.aux.enabled) result.mrt.target0.rgb += result.mrt.target1.rgb * root;
    if (!qcm_skin_lighting_finite4(result.mrt.target0) || !qcm_skin_lighting_finite4(result.mrt.target1)
        || !qcm_skin_lighting_finite4(result.aux.albedo_write) || !qcm_skin_lighting_finite4(result.aux.aux_write)) {
        result.issues |= qcm_skin_lighting_issue_nonfinite;
    }
    return result;
}
SkinF586Producer skin_f586_render_producer(Surface s, SurfaceSkinF586Attributes a) {
    if (params.preview_scene != 0u) return skin_f586_scene_producer(s, a);
    SkinF586ProducerInputs input = skin_f586_preview_inputs(s);
    qcm_SkinLightMaterial derivative_material = (qcm_SkinLightMaterial)0;
    derivative_material.issues = a.local.issues;
    derivative_material.normal = a.local.world_normal;
    qcm_SkinLightView derivative_view = qcm_skin_lighting_view(input.view_position_provided,
        derivative_material, input.camera_relative_position);
    SkinF586Derivatives derivatives = skin_f586_coarse_derivatives(a.local.geometric_normal, derivative_view.nv);
    SkinF586Producer result = skin_f586_produce(s, a, derivatives, input);
    result.issues |= derivative_view.issues;
    return result;
}

static const uint skin_f586_covered = 0x80000000u;
static const uint skin_f586_d_valid = 0x40000000u;
static const uint skin_f586_issue_replay_domain = 0x400000u;
static const uint skin_f586_issue_competing_writer = 0x800000u;



// Software qualification precedes any storage side effect; read-only depth
// alone does not establish early fragment-store suppression. Device-Z is
// copied from the completed opaque sample, not reconstructed from linear R.
SkinF586SampleAddress skin_f586_replay_address(Surface s) {
    SkinF586SampleAddress result = (SkinF586SampleAddress)0;
    uint2 viewport = engine_preparation_extent.viewport.xy;
    uint2 grid = engine_preparation_extent.grid.xy;
    if (!s.sample_index_available || s.sample_index >= 4u || frame.light_count.z != 4u
        || any(viewport == ((uint2)(0u))) || any(grid != viewport * 2u)
        || any(f586_query_2d(engine_scene_sample_depth, 0u).xy != grid)
        || !qcm_skin_lighting_finite4(s.fragment_position)
        || any(s.fragment_position.xy < ((float2)(0.0)))
        || any(s.fragment_position.xy >= ((float2)(viewport)))
        || (params.preview_scene != 1u && params.preview_owner_domain_ready != 1.0)) {
        result.issues = skin_f586_issue_replay_domain;
        return result;
    }
    result.pixel = ((uint2)(s.fragment_position.xy));
    result.grid = result.pixel * 2u + uint2(s.sample_index & 1u, s.sample_index >> 1u);
    result.word = result.grid.y * grid.x + result.grid.x;
    if (result.word >= f586_status_count()) {
        result.issues = skin_f586_issue_replay_domain;
        return result;
    }
    precise float2 pair = engine_scene_sample_depth.Load(int3(((int2)(result.grid)), 0)).rg;
    result.depth = pair.y;
    result.eligible = params.preview_scene == 1u ? engine_visible_surface(int2(result.pixel), s.sample_index) && qcm_skin_preview_same_depth(pair.y, s.fragment_position.z)
        : qcm_skin_lighting_finite(pair.y) && pair.y == s.fragment_position.z;
    return result;
}

void fs_skin_preparation(VertexOutput input, bool front_facing : SV_IsFrontFace, uint sample_index : SV_SampleIndex) {
    // Scene preview writes one coherent S/D/albedo/MFP tuple through MRT;
    // separate unordered storage writes cannot own coplanar preview samples.
    if (params.preview_scene == 1u) return;
    Surface s = engine_surface(input, front_facing);
    s.sample_index = sample_index;
    s.sample_index_available = true;
    SurfaceSkinF586Attributes a = evaluate_material(s);
    SkinF586Producer produced = skin_f586_render_producer(s, a);
    SkinF586SampleAddress address = skin_f586_replay_address(s);
    if (address.issues != 0u || !address.eligible) { return; }
    uint old = f586_status_or(address.word, skin_f586_covered | produced.issues);
    if ((old & skin_f586_covered) != 0u) {
        // Two eligible skin invocations cannot silently race their aux stores.
        // An explicit issue rejects the cell, even if their colors look alike.
        f586_status_or(address.word, skin_f586_issue_competing_writer);
        return;
    }
    if (produced.issues != 0u) { return; }
    engine_preparation_skin_aux[int3(((int2)(address.pixel)), int(sample_index))] = (produced.aux.aux_write);
    if (produced.aux.write_albedo) {
        engine_preparation_skin_albedo[int3(((int2)(address.pixel)), int(sample_index))] = (produced.aux.albedo_write);
    }
}



SkinF586MrtOutput fs_skin_mrt(VertexOutput input, bool front_facing : SV_IsFrontFace, uint sample_index : SV_SampleIndex) {
    Surface s = engine_surface(input, front_facing);
    s.sample_index = sample_index;
    s.sample_index_available = true;
    SurfaceSkinF586Attributes a = evaluate_material(s);
    SkinF586Producer produced = skin_f586_render_producer(s, a);
    SkinF586SampleAddress address = skin_f586_replay_address(s);
    SkinF586MrtOutput output = (SkinF586MrtOutput)0;
    output.coverage = 1u << sample_index;
    // The preview primary stores this exact fragment F32 depth. Keep the
    // read-only MRT depth test on that same source after software ownership
    // qualification; a separate fixed-function value could reject its color
    // writes after the status atomic. This is explicit preview transport.
    output.depth = s.fragment_position.z;
    if (address.issues != 0u) {
        output.specular = skin_f586_diagnostic(address.issues);
        return output;
    }
    if (!address.eligible) { discard; }
    if (params.preview_scene == 1u) {
        output.depth = address.depth;
        f586_status_or(address.word, skin_f586_covered | skin_f586_d_valid | produced.issues);
        if (produced.issues != 0u) {
            output.specular = skin_f586_diagnostic(produced.issues);
        } else {
            output.specular = produced.mrt.target0.rgb;
            output.diffuse = produced.mrt.target1.rgb;
            output.albedo = produced.aux.albedo_write;
            output.aux = produced.aux.aux_write.rg;
        }
        return output;
    }
    if (produced.issues != 0u) {
        f586_status_or(address.word, skin_f586_covered | produced.issues);
        output.specular = skin_f586_diagnostic(produced.issues);
        return output;
    }
    // D_VALID is never written by geometry or on a failed producer. Duplicate
    // replay writers remain unavailable; the later resolve observes the issue.
    uint old = f586_status_or(address.word, skin_f586_d_valid);
    if ((old & skin_f586_d_valid) != 0u) {
        f586_status_or(address.word, skin_f586_issue_competing_writer);
        output.specular = skin_f586_diagnostic(skin_f586_issue_competing_writer);
        return output;
    }
    output.specular = produced.mrt.target0.rgb;
    output.diffuse = produced.mrt.target1.rgb;
    return output;
}

// Explicit origin1 preview descriptor row; assets and material identity stay caller-owned.
qcm_SkinLocalRow f586_local_row(uint media_height) {
    return qcm_SkinLocalRow_make(params.f586_local_input_mode,params.f586_local_row_flags,params.f586_local_entity_flags,params.f586_local_shadow_word,media_height,params.f586_local_rgb,params.f586_local_centre,params.f586_local_axis,params.f586_local_radius,params.f586_local_padding,params.f586_local_smoothness_multiplier,params.f586_local_entity_shadow_scale,params.f586_local_far_fade);
}

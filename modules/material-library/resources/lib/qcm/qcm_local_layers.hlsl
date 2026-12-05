// requires: mat_core, qcm_layered, qcm_f323_layer_ops, qcm_f323_layered, qcm_character_values, qcm_character_local, qcm_map_layers, qcm_map_transport, qcm_thin_surface, qcm_model_local_uv
// Material-local layer outputs with an explicit authored instance context.
// The provider qualifies the local UV and native execution layout.
// Side/MFP fields retain their own native recurrences;
// lighting, instance context and frame composition are explicit studio inputs.
/** @brief 调用方为额外一层准备的真实原字段与条件采样结果；未声明时不参与求值。
 * @note 仅新四层入口声明此记录；旧入口仍受三层上限约束，不引用未声明的 programme 参数或纹理。
 */
struct qcm_LocalLayerInput {
    uint4 words, r86, r87, r88, r89, r90, r93;
    float4 color, normal, tint_mask, side, mfp;
    float gate, mask, height;
    bool declared, sample_valid, gate_resident, mfp_resident;
};

/** @brief 第二层独立高度采样及有效性，由已核验该原生消费者的入口提供。 */
struct qcm_LocalLayerHeight {
    float value;
    bool used;
    bool valid;
    bool multiply;
};

/** @brief 调用方准备的后层发光、第二层 UV 位移和第三层发光高度权重。 */
struct qcm_LocalLayerEmissions {
    float3 second, third;
    float2 second_displacement;
    float third_height_factor;
    bool second_active, third_active, valid;
};

SurfaceLitAttributes qcm_local_layers_evaluate_declared(Surface s, uint evaluated_layers,
    bool layered_sampled_thickness, float3 base_emission,
    bool screen_mfp, float4 mfp_samples[3], bool mfp_resident[3], bool directional_layers,
    bool product_order_gloss, qcm_LocalLayerInput extra_layer, qcm_LocalLayerHeight second_layer_height,
    bool secondary_frames = false, qcm_LocalLayerEmissions layer_emission_inputs = (qcm_LocalLayerEmissions)0,
    qcm_F323Uv base_uv = (qcm_F323Uv)0) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.material_valid = false;
    uint capacity = extra_layer.declared ? 4u : 3u;
    if (!engine_source_record_validated() || evaluated_layers < 1u || evaluated_layers > capacity
        || evaluated_layers > params.layer_count) { return a; }
    // Existing programmes retain their unit thickness/independent-side domain.
    // Only the source-qualified two-layer programme requests the thickness fold.
    // 屏幕入口逐层处理已由提供方核验的输入；位8在此选择局部 side RGB，而非单层限制。
    // 普通局部单层入口、完整来源记录与各入口声明的层数上限继续独立核验。
    bool opaque_forward_layers = (params.source_sample_policy & 1024u) != 0u;
    bool unit_only = ((params.source_sample_policy & 8u) != 0u
        && !directional_layers && !screen_mfp && !opaque_forward_layers)
        || ((params.source_sample_policy & 2u) != 0u && !layered_sampled_thickness);
    if (unit_only && evaluated_layers != 1u) { return a; }
    uint4 words[4] = {params.l0_words, params.l1_words, params.l2_words, extra_layer.words};
    uint4 r86[4] = {params.l0_r86, params.l1_r86, params.l2_r86, extra_layer.r86};
    uint4 r87[4] = {params.l0_r87, params.l1_r87, params.l2_r87, extra_layer.r87};
    uint4 r88[4] = {params.l0_r88, params.l1_r88, params.l2_r88, extra_layer.r88};
    uint4 r89[4] = {params.l0_r89, params.l1_r89, params.l2_r89, extra_layer.r89};
    qcm_F323Layer accumulated = (qcm_F323Layer)0;
    uint4 r90[4] = {params.l0_r90, params.l1_r90, params.l2_r90, extra_layer.r90};
    uint4 r93[4] = {params.l0_r93, params.l1_r93, params.l2_r93, extra_layer.r93};
    float3 accumulated_mfp = 0.0;
    float accumulated_thickness = 1.0;
    bool direct_transport = (params.source_sample_policy & 4u) == 0u;
    float screen_presence = 0.0;
    qcm_LayerSide accumulated_side = (qcm_LayerSide)0;
    float3 local_transmission = 0.0;
    bool thin_back_ready = screen_mfp && (directional_layers || (params.source_sample_policy & 4096u) != 0u)
        && (params.l0_words.x & 8192u) != 0u;
    bool transmission_on = (params.source_sample_policy & 16u) != 0u || thin_back_ready;
    bool angular_visibility_on = (params.source_sample_policy & 80u) != 0u;
    bool retro_layers = (params.source_sample_policy & 512u) != 0u;
    float2 accumulated_retro = 0.0;
    bool base = false;
    bool valid = true;
    for (uint k = 0u; k < evaluated_layers; ++k) {
        // Native gate evaluation precedes the execution test. Its descriptor is
        // validated even when the result has no output consumer.
        float gate = 1.0;
        bool gate_resident = false;
        if (k == 1u) { gate = sample_l1_gate(s.uv).r; gate_resident = engine_l1_gate_is_resident(); }
        else if (k == 2u) { gate = sample_l2_gate(s.uv).r; gate_resident = engine_l2_gate_is_resident(); }
        else if (k == 3u) { gate = extra_layer.gate; gate_resident = extra_layer.gate_resident; }
        uint4 w = words[k];
        if ((w.y & 0x1000u) == 0u) { continue; }
        uint flags = w.x;
        // The source-local screen contract has no aggregate wet update.
        if (screen_mfp && (w.y & 0x100000u) != 0u) { valid = false; }
        bool colour = (flags & 128u) != 0u;
        bool auxiliary = k == 0u || ((flags >> 2u) & 3u) != 3u;
        bool normal_on = (flags & 256u) != 0u && auxiliary
            && (k == 0u || (flags & 0x0e000000u) != 0u);
        bool tint_mask_on = colour && (flags & 4096u) != 0u;
        bool mask_on = k > 0u && (flags & 1024u) != 0u;
        const bool secondary_uv = (directional_layers || secondary_frames) && (flags & 0x200000u) != 0u;
        float2 source_uv = secondary_uv ? s.uv_layers[1] : s.uv;
        const bool displaced_emission = k == 1u && layer_emission_inputs.second_active;
        const bool height_emission = k == 2u && layer_emission_inputs.third_active;
        const float2 displacement = displaced_emission ? layer_emission_inputs.second_displacement : float2(0.0, 0.0);
        qcm_F323Uv uv = base_uv;
        if (k != 0u || !base_uv.valid) {
            uv = qcm_local_layer_uv(w, r89[k], s, k, source_uv, displacement, displaced_emission);
        }
        valid = valid && uv.valid;
        float4 c = float4(1.0,1.0,1.0,1.0);
        float4 n = float4(0.0,0.5,1.0,0.5);
        float4 t = float4(1.0,1.0,1.0,1.0);
        float mask = 1.0;
        if (k == 0u) {
            if (colour) { c=sample_l0_color(uv.value); valid=valid&&engine_l0_color_is_resident(); }
            if (normal_on) { n=sample_l0_normal(uv.value); valid=valid&&engine_l0_normal_is_resident(); }
            if (tint_mask_on) { t=sample_l0_tint_mask(uv.value); valid=valid&&engine_l0_tint_mask_is_resident(); }
        } else if (k == 1u) {
            if (colour) { c=sample_l1_color(uv.value); valid=valid&&engine_l1_color_is_resident(); }
            if (normal_on) { n=sample_l1_normal(uv.value); valid=valid&&engine_l1_normal_is_resident(); }
            if (tint_mask_on) { t=sample_l1_tint_mask(uv.value); valid=valid&&engine_l1_tint_mask_is_resident(); }
            if (mask_on) { mask=sample_l1_mask(uv.value).r; valid=valid&&engine_l1_mask_is_resident(); }
        } else if (k == 2u) {
            if (colour) { c=sample_l2_color(uv.value); valid=valid&&engine_l2_color_is_resident(); }
            if (normal_on) { n=sample_l2_normal(uv.value); valid=valid&&engine_l2_normal_is_resident(); }
            if (tint_mask_on) { t=sample_l2_tint_mask(uv.value); valid=valid&&engine_l2_tint_mask_is_resident(); }
            if (mask_on) { mask=sample_l2_mask(uv.value).r; valid=valid&&engine_l2_mask_is_resident(); }
        } else {
            c=extra_layer.color; n=extra_layer.normal; t=extra_layer.tint_mask; mask=extra_layer.mask;
            valid=valid&&extra_layer.sample_valid;
        }
        float3 tint = float3(qcm_f323_byte(r88[k].x,0u),qcm_f323_byte(r88[k].x,1u),qcm_f323_byte(r88[k].x,2u));
        // The remap leaf consumes raw R88 tint. Only the other colour leaves
        // consume the instance-selected tint (CA colour program SSA1913/1940).
        if ((flags & 0x20000000u) == 0u && (w.y & 0x00800000u) != 0u
            && (params.preview_instance_flags & 8u) != 0u) { tint=params.preview_instance_tint; }
        qcm_F323Layer current = qcm_f323_layer_local(w,r86[k],r87[k],r88[k],r89[k],tint,c,n,t,float4(0.0,0.0,0.0,0.0),k==0u);
        if (secondary_frames && secondary_uv && normal_on) {
            // PS44FECA %1989/1990 使用原顶点第二套插值基底，在辅助层合成前旋转法线 XY。
            const float4 frame = s.normal_transforms[0];
            current.xy = float2(dot(current.xy, frame.xy), dot(current.xy, frame.zw));
        }
        if (k == 0u) {
            current.e = base_emission;
        } else if (displaced_emission || height_emission) {
            current.e = displaced_emission ? layer_emission_inputs.second : layer_emission_inputs.third;
            valid = valid && layer_emission_inputs.valid;
        }
        valid = valid && qcm_f323_layer_valid(current);
        bool mfp_sample = direct_transport && (flags & 0x10000u) != 0u && (r86[k].z & 0x00ff0000u) != 0u;
        bool amount_sample = (flags & 0x20000u) != 0u && (flags & 0x1000000u) == 0u
            && (r86[k].z & 0xff000000u) != 0u;
        // Native PS4afaa selects unit shape modulation for RGB mode, otherwise R78.b.
        bool shape_sample = screen_mfp && (w.y & 0x80000u) != 0u
            && (flags & 0x20000u) != 0u && (flags & 0x1000000u) == 0u;
        bool thickness_sample = ((params.source_sample_policy & 18u) != 0u || (k == 0u && thin_back_ready))
            && (flags & 0x4000u) != 0u;
        bool retro_sample = retro_layers && (flags & 0x40000u) != 0u && (flags & 0x1000000u) == 0u;
        float4 side_sample = 0.0;
        if (mfp_sample || amount_sample || shape_sample || thickness_sample || retro_sample) {
            if (k == 0u) { side_sample=sample_l0_side(uv.value); valid=valid&&engine_l0_side_is_resident(); }
            else if (k == 1u) { side_sample=sample_l1_side(uv.value); valid=valid&&engine_l1_side_is_resident(); }
            else if (k == 2u) { side_sample=sample_l2_side(uv.value); valid=valid&&engine_l2_side_is_resident(); }
            else { side_sample=extra_layer.side; valid=valid&&extra_layer.sample_valid; }
            if (mfp_sample) { valid=valid&&((flags & 0x1000000u) != 0u
                ? qcm_f323_finite3(side_sample.rgb) : qcm_f323_finite(side_sample.g)); }
            if (amount_sample) { valid=valid&&qcm_f323_finite(side_sample.r); }
            if (shape_sample) { valid=valid&&qcm_f323_finite(side_sample.b); }
            if (thickness_sample) { valid=valid&&qcm_f323_finite(side_sample.a); }
            if (retro_sample) { valid=valid&&qcm_f323_finite(side_sample.b); }
        }
        float2 current_retro = retro_layers ? qcm_lay_retro_pair(w,r86[k].w,side_sample.b) : float2(0.0,0.0);
        valid=valid&&qcm_f323_finite2(current_retro);
        if (k == 0u && transmission_on) {
            float3 sampled_transmission=sample_l0_transmission(uv.value).rgb;
            float3 transmission_base=qcm_thin_surface_transmission_source(sampled_transmission,r87[k]);
            float exponent=qcm_thin_surface_transmission_exponent(side_sample.a,w,r87[k],params.prefix.y);
            valid=valid&&engine_l0_transmission_is_resident()&&qcm_f323_finite3(transmission_base)
                &&all(transmission_base>=0.0)&&qcm_f323_finite(exponent)&&exponent>0.0;
            local_transmission=qcm_thin_surface_transmission(transmission_base,exponent);
            valid=valid&&qcm_f323_finite3(local_transmission);
        }
        float4 selected_mfp = side_sample;
        bool selected_mfp_resident = false;
        if (screen_mfp) {
            if (k < 3u) { selected_mfp=mfp_samples[k]; selected_mfp_resident=mfp_resident[k]; }
            else { selected_mfp=extra_layer.mfp; selected_mfp_resident=extra_layer.mfp_resident; }
        }
        if (screen_mfp && (flags & 0x10000u) != 0u && (r86[k].z & 0x00ff0000u) != 0u) {
            valid = valid && selected_mfp_resident && ((flags & 0x1000000u) != 0u
                ? qcm_f323_finite3(selected_mfp.rgb) : qcm_f323_finite(selected_mfp.g));
        }
        float3 current_mfp = (direct_transport || screen_mfp) && (flags & 0x10000u) != 0u
            ? qcm_map_local_mfp(w,r86[k],selected_mfp) : 0.0;
        // Side RGB normalizes the prepared local colour, not the side image.
        SurfaceLitSide local_side = qcm_map_layer_side_local(current.rgb,w,r86[k],r87[k],r90[k],r93[k],side_sample,1u);
        if (shape_sample) {
            local_side.shape *= side_sample.b;
        }
        if ((params.source_sample_policy & 8u) != 0u && (flags & 0x7c000u) != 0u) {
            local_side.rgb=qcm_map_layer_side_rgb(current.rgb,r87[k],r93[k]);
        }
        qcm_LayerSide current_side = (qcm_LayerSide)0;
        current_side.rgb=local_side.rgb; current_side.shape=local_side.shape; current_side.amount=local_side.amount;
        current_side.presence=(w.y & 0x10000u) != 0u ? 1.0 : 0.0;
        current_side.angular_diffuse_enabled=(flags & 0x7c000u) != 0u;
        if (k == 0u) {
            accumulated=current; accumulated_mfp=current_mfp; accumulated_side=current_side; base=true;
            accumulated_retro=current_retro;
            // PS2153/2431/2463/3540: the ordinal-zero update event, not opacity
            // or side presence. A skipped ordinal-zero layer never creates it.
            if (screen_mfp) { screen_presence = 1.0; }
            if ((params.source_sample_policy & 2u) != 0u) {
                float coefficient=qcm_map_layer_packed3(r87[k].z).x;
                accumulated_thickness=thickness_sample ? max(side_sample.a*coefficient,1.0/255.0) : 1.0/255.0;
                valid=valid&&qcm_f323_finite(coefficient)&&qcm_f323_finite(accumulated_thickness);
            }
        }
        else {
            float weight=qcm_lay_layer_weight(s,flags,k,gate,mask);
            if (height_emission) {
                weight *= layer_emission_inputs.third_height_factor;
            } else if (k == 1u && second_layer_height.used) {
                if (second_layer_height.multiply) {
                    weight = second_layer_height.value * weight;
                } else {
                    weight = qcm_map_layer_height_weight(second_layer_height.value, weight, r86[k].w);
                }
                valid = valid && second_layer_height.valid;
            } else if (k == 3u && (flags & 2048u) != 0u) {
                // 原第四层没有 R122 权重遮罩，R123 直接作用于原 COLOR × R129 的初始权重。
                weight = qcm_map_layer_height_weight(extra_layer.height, weight, r86[k].w);
                valid = valid && qcm_f323_finite(extra_layer.height);
            }
            valid=valid&&gate_resident&&qcm_f323_finite(gate)&&qcm_f323_finite(mask)&&qcm_f323_finite(weight);
            if (product_order_gloss) {
                accumulated=qcm_f323_layer_blend_product_gloss(accumulated,current,flags,weight);
            } else {
                accumulated=qcm_f323_layer_blend_all(accumulated,current,flags,weight);
            }
            accumulated_mfp=qcm_lay_mfp_fold(accumulated_mfp,current_mfp,flags,weight);
            accumulated_side=qcm_lay_side_fold(accumulated_side,current_side,flags,weight);
            if (retro_layers) { accumulated_retro=qcm_lay_retro_fold(accumulated_retro,current_retro,flags,weight); }
            if (layered_sampled_thickness && (params.source_sample_policy & 2u) != 0u) {
                // PS390825 %2481/%2509..2511, %2590..2591 and %2641..2642:
                // thickness has its own flags14 weight and auxiliary mode.
                float current_thickness=qcm_map_local_thickness(w,r87[k],side_sample);
                float thickness_weight=(flags & 0x4000u) != 0u ? weight : 0.0;
                uint auxiliary_mode=(flags >> 2u) & 3u;
                if (auxiliary_mode == 0u) {
                    accumulated_thickness=accumulated_thickness
                        + thickness_weight*(current_thickness-accumulated_thickness);
                } else if (auxiliary_mode == 1u || auxiliary_mode == 2u) {
                    accumulated_thickness=accumulated_thickness+thickness_weight*current_thickness;
                }
                valid=valid&&qcm_f323_finite(current_thickness)&&qcm_f323_finite(accumulated_thickness);
            }
        }
    }
    qcm_CharacterNormal normal = qcm_character_normal_frame(s.raw_world_normal,s.world_tangent.xyz,
        s.world_tangent.w,s.front_facing,params.prefix.y,accumulated.xy);
    a.material_valid=valid&&base&&qcm_f323_layer_valid(accumulated)&&normal.computed==1u&&normal.issues==0u;
    if (a.material_valid) {
        a.albedo=accumulated.rgb;
        a.reflectance=accumulated.s;
        a.smoothness=accumulated.g;
        a.occlusion=angular_visibility_on?1.0:accumulated.o;
        if (angular_visibility_on) a.angular_visibility=float2(accumulated.o,1.0);
        a.normal=normal.value;
    }
    qcm_map_layer local=qcm_map_layer_make(accumulated.rgb,accumulated.s,accumulated.g,
        accumulated.xy,accumulated.o,accumulated.e);
    float3 diffuse=qcm_map_material_diffuse(local);
    float3 mfp=(direct_transport || screen_mfp)
        ? qcm_map_post_aggregate_mfp(diffuse,params.prefix,accumulated_mfp) : float3(0.0,0.0,0.0);
    if (screen_mfp) {
        a.screen_mean_free_path = mfp;
        a.screen_mfp_presence = screen_presence;
        // The provider and the active-loop check above require EXEC20 clear.
        // This is the proved carry induction from the actual initial zero.
        a.screen_aggregate_wet = 0.0;
    }
    // The provider selects constant-one, sampled unit or the explicitly qualified
    // layered thickness recurrence, independently of film and pixel coverage.
    a.direct_back_transmission=direct_transport ? qcm_map_direct_burley_thickness(diffuse,mfp,accumulated_thickness) : float3(0.0,0.0,0.0);
    a.side.rgb=accumulated_side.rgb; a.side.shape=accumulated_side.shape;
    a.side.amount=accumulated_side.amount; a.side.presence=accumulated_side.presence;
    a.side.angular_diffuse_enabled=accumulated_side.angular_diffuse_enabled;
    if (retro_layers) {
        // Explicit inactive/unraised view reference: the native selector uses A.xxx.
        // B remains independent until this cut; it is not scalar side.retro_gain.
        a.retro_rgb=float4(accumulated_retro.xxx,accumulated_retro.x+accumulated_retro.y>0.0 ? 1.0 : 0.0);
        a.material_valid=a.material_valid&&qcm_f323_finite2(accumulated_retro);
    }
    a.material_valid=a.material_valid&&qcm_f323_finite3(mfp)
        &&qcm_f323_finite3(a.direct_back_transmission)&&qcm_f323_finite3(a.side.rgb)
        &&qcm_f323_finite(a.side.shape)&&qcm_f323_finite(a.side.amount)&&qcm_f323_finite(a.side.presence);
    a.emissive = layer_emission_inputs.second_active ? accumulated.e : base_emission;
    a.opacity=1.0;
    // The separately identified prepass consumes the material mask and the
    // authenticated byte3/forced-one projection, independently of layer weights.
    if ((params.source_sample_policy & 128u) != 0u) {
        const uint native_depth_mask_uv = 1u << 17u;
        qcm_F323Uv opacity_uv = qcm_F323Uv_make(s.uv, true);
        if ((params.source_sample_policy & native_depth_mask_uv) != 0u) {
            const uint packed_stretch = params.l0_r89.w;
            const float2 stretch = float2(f16tof32(packed_stretch & 65535u), f16tof32(packed_stretch >> 16u));
            const float2 uv = (s.uv - 0.5) * stretch + 0.5;
            const bool valid = qcm_f323_finite2(uv) && all(stretch > 0.0);
            opacity_uv = qcm_F323Uv_make(select(valid, uv, float2(0.0, 0.0)), valid);
        } else if (qcm_has_model_layer_uv(0u)) {
            opacity_uv = qcm_local_layer_uv(params.l0_words, params.l0_r89, s, 0u, s.uv);
        }
        float opacity_mask=sample_l0_mask(opacity_uv.value).r;
        float opacity_colour=(params.source_sample_policy & 2048u) != 0u ? 1.0 : s.color.r;
        a.opacity=opacity_mask*opacity_colour;
        a.material_valid=a.material_valid&&opacity_uv.valid&&engine_l0_mask_is_resident()
            &&qcm_f323_finite(opacity_mask)&&qcm_f323_finite(opacity_colour)&&qcm_f323_finite(a.opacity);
    }
    a.coverage=1.0;
    // Coverage has its own primary-UV gate and native projected color lane;
    // it is independent of the unit first-layer surface/auxiliary weight.
    if ((params.source_sample_policy & 32u) != 0u) {
        float gate=sample_l0_gate(s.uv).r;
        a.coverage=gate*s.color.r;
        a.material_valid=a.material_valid&&engine_l0_gate_is_resident()
            &&qcm_f323_finite(gate)&&qcm_f323_finite(s.color.r)&&qcm_f323_finite(a.coverage);
        // d873 FLAGS10 multiplies this output weight by R74 red in local UV.
        if ((params.l0_words.x & 1024u) != 0u) {
            qcm_F323Uv coverage_uv = qcm_local_layer_uv(params.l0_words, params.l0_r89, s, 0u, s.uv);
            float mask = sample_l0_mask(coverage_uv.value).r;
            a.coverage *= mask;
            a.material_valid = a.material_valid && coverage_uv.valid && engine_l0_mask_is_resident()
                && qcm_f323_finite(mask) && qcm_f323_finite(a.coverage);
        }
    }
    if (thin_back_ready) {
        // The owning Ready branches have a separate light-response input from screen MFP.
        a.thin_back_transmission = local_transmission;
    } else {
        a.transmittance = local_transmission;
    }
    if (params.source_geometric_normal_filter != 0u) {
        float scale=params.preview_normal_derivative_scale;
        float3 geometric=s.raw_world_normal*(s.front_facing?1.0:-1.0);
        float length_squared=dot(geometric,geometric);
        a.material_valid=a.material_valid&&qcm_f323_finite(scale)&&scale>=0.0
            &&qcm_f323_finite(length_squared)&&length_squared>0.0;
        a.geometric_roughness_filter=float4(geometric*rsqrt(length_squared),scale);
    }
    if (params.source_rgb_reflectance != 0u) {
        surface_lit_rgb_reflectance(a);
    }
    surface_lit_native_local_inputs(a, params.source_native_lighting_profile,
        params.source_native_view_energy_compensation != 0u);
    return a;
}

// 旧入口不声明额外层，继续核验并执行原三层输入和数值路径。
SurfaceLitAttributes qcm_local_layers_evaluate_inputs(Surface s, bool layered_sampled_thickness, float3 base_emission,
    bool screen_mfp, float4 mfp_samples[3], bool mfp_resident[3], bool directional_layers = false,
    bool product_order_gloss = false, bool secondary_frames = false) {
    qcm_LocalLayerInput extra_layer = (qcm_LocalLayerInput)0;
    return qcm_local_layers_evaluate_declared(s,params.layer_count,layered_sampled_thickness,base_emission,
        screen_mfp,mfp_samples,mfp_resident,directional_layers,product_order_gloss,extra_layer,
        (qcm_LocalLayerHeight)0,secondary_frames);
}

// Existing callers keep their former sampling and transport domain. The new
// entry receives the separately declared MFP consumer of R78/R94/R110; the
// current native shader shares these image sources with its side consumers.
SurfaceLitAttributes qcm_local_layers_evaluate(Surface s, bool layered_sampled_thickness = false,
    float3 base_emission = float3(0.0,0.0,0.0), bool product_order_gloss = false) {
    float4 mfp_samples[3] = {float4(0.0,0.0,0.0,0.0),float4(0.0,0.0,0.0,0.0),float4(0.0,0.0,0.0,0.0)};
    bool mfp_resident[3] = {false,false,false};
    return qcm_local_layers_evaluate_inputs(s,layered_sampled_thickness,base_emission,
        false,mfp_samples,mfp_resident,false,product_order_gloss);
}
SurfaceLitAttributes qcm_local_layers_evaluate_screen(Surface s, float4 mfp_samples[3], bool mfp_resident[3],
    bool directional_layers = false, bool product_order_gloss = false) {
    return qcm_local_layers_evaluate_inputs(s,false,float3(0.0,0.0,0.0),true,mfp_samples,mfp_resident,directional_layers,product_order_gloss);
}

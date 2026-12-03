SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    // The file layer count controls this explicitly approximate local preview.
    // Strict native programs separately require the draw record+36 input.
    bool valid = params.active_count >= 1u && params.active_count <= 4u
        && frame.light_count.y != 0u && qcm_f323_finite4(s.color) && qcm_f323_finite3(params.color_factor.xyz);
    qcm_F323Layer acc = qcm_F323Layer_make(((float3)(0.0)),0.0,0.0,((float2)(0.0)),0.0,((float3)(0.0)),true);
    precise float2 opacity_uv = s.uv;
    if (qcm_lay_layer_active(params.l0_words)) {
        qcm_F323Uv plan = qcm_f323_uv(params.l0_words,params.l0_r89,s.uv,params.instance_scope_flags.x,params.instance_uv_offsets.x);
        precise float4 c = sample_l0_color(plan.value); precise float4 n = sample_l0_normal(plan.value);
        precise float4 t = sample_l0_tint_mask(plan.value); precise float gate = 1.0;
        precise float mask = 1.0;
        precise float3 tint = qcm_f323_tint(params.l0_words,params.l0_r88,params.instance_scope_flags.x,params.instance_tint_words.x);
        precise float weight = 1.0; // Native base layer bypasses the weight block.
        bool samples_valid = (!qcm_lay_bit(params.l0_words.x,7u) || qcm_f323_finite4(c))
            && (!qcm_lay_bit(params.l0_words.x,8u) || qcm_f323_finite4(n))
            && (!qcm_lay_bit(params.l0_words.x,12u) || qcm_f323_finite(t.r))
            && (!qcm_lay_bit(params.l0_words.x,10u) || qcm_f323_finite(mask))
            && qcm_f323_finite(gate) && qcm_f323_finite(weight) && qcm_f323_finite3(tint) && all(tint >= ((float3)(0.0)));
        valid = valid && plan.valid && qcm_f323_finite(gate) && qcm_f323_finite(weight);
        qcm_F323Layer local = qcm_f323_layer_local(params.l0_words,params.l0_r86,params.l0_r87,params.l0_r88,params.l0_r89,tint,c,n,t,sample_l0_emissive(plan.value),true);
        valid = valid && samples_valid && qcm_f323_layer_valid(local);
        acc = local; opacity_uv = plan.value;
    }
    if (params.active_count > 1u && qcm_lay_layer_active(params.l1_words)) {
        qcm_F323Uv plan = qcm_f323_uv(params.l1_words,params.l1_r89,s.uv,params.instance_scope_flags.y,params.instance_uv_offsets.y);
        precise float4 c = sample_l1_color(plan.value); precise float4 n = sample_l1_normal(plan.value);
        precise float4 t = sample_l1_tint_mask(plan.value); precise float gate = sample_l1_gate(s.uv).r;
        precise float mask = sample_l1_mask(plan.value).r;
        precise float3 tint = qcm_f323_tint(params.l1_words,params.l1_r88,params.instance_scope_flags.y,params.instance_tint_words.y);
        precise float weight = qcm_lay_layer_weight(s,params.l1_words.x,1u,gate,mask);
        bool samples_valid = (!qcm_lay_bit(params.l1_words.x,7u) || qcm_f323_finite4(c))
            && (!qcm_lay_bit(params.l1_words.x,8u) || qcm_f323_finite4(n))
            && (!qcm_lay_bit(params.l1_words.x,12u) || qcm_f323_finite(t.r))
            && (!qcm_lay_bit(params.l1_words.x,10u) || qcm_f323_finite(mask))
            && qcm_f323_finite(gate) && qcm_f323_finite(weight) && qcm_f323_finite3(tint) && all(tint >= ((float3)(0.0)));
        valid = valid && plan.valid && qcm_f323_finite(gate) && qcm_f323_finite(weight);
        if (qcm_lay_layer_active(params.l1_words) && weight >= 0.003921568859368563) {
        qcm_F323Layer local = qcm_f323_layer_local(params.l1_words,params.l1_r86,params.l1_r87,params.l1_r88,params.l1_r89,tint,c,n,t,((float4)(0.0)),false);
            valid = valid && samples_valid && qcm_f323_layer_valid(local);
            acc = qcm_f323_layer_blend_all(acc,local,params.l1_words.x,weight);
            valid = valid && qcm_f323_layer_valid(acc);
        }
    }
    if (params.active_count > 2u && qcm_lay_layer_active(params.l2_words)) {
        qcm_F323Uv plan = qcm_f323_uv(params.l2_words,params.l2_r89,s.uv,params.instance_scope_flags.z,params.instance_uv_offsets.z);
        precise float4 c = sample_l2_color(plan.value); precise float4 n = sample_l2_normal(plan.value);
        precise float4 t = sample_l2_tint_mask(plan.value); precise float gate = sample_l2_gate(s.uv).r;
        precise float mask = sample_l2_mask(plan.value).r;
        precise float3 tint = qcm_f323_tint(params.l2_words,params.l2_r88,params.instance_scope_flags.z,params.instance_tint_words.z);
        precise float weight = qcm_lay_layer_weight(s,params.l2_words.x,2u,gate,mask);
        bool samples_valid = (!qcm_lay_bit(params.l2_words.x,7u) || qcm_f323_finite4(c))
            && (!qcm_lay_bit(params.l2_words.x,8u) || qcm_f323_finite4(n))
            && (!qcm_lay_bit(params.l2_words.x,12u) || qcm_f323_finite(t.r))
            && (!qcm_lay_bit(params.l2_words.x,10u) || qcm_f323_finite(mask))
            && qcm_f323_finite(gate) && qcm_f323_finite(weight) && qcm_f323_finite3(tint) && all(tint >= ((float3)(0.0)));
        valid = valid && plan.valid && qcm_f323_finite(gate) && qcm_f323_finite(weight);
        if (qcm_lay_layer_active(params.l2_words) && weight >= 0.003921568859368563) {
        qcm_F323Layer local = qcm_f323_layer_local(params.l2_words,params.l2_r86,params.l2_r87,params.l2_r88,params.l2_r89,tint,c,n,t,((float4)(0.0)),false);
            valid = valid && samples_valid && qcm_f323_layer_valid(local);
            acc = qcm_f323_layer_blend_all(acc,local,params.l2_words.x,weight);
            valid = valid && qcm_f323_layer_valid(acc);
        }
    }
    if (params.active_count > 3u && qcm_lay_layer_active(params.l3_words)) {
        qcm_F323Uv plan = qcm_f323_uv(params.l3_words,params.l3_r89,s.uv,params.instance_scope_flags.w,params.instance_uv_offsets.w);
        precise float4 c = sample_l3_color(plan.value); precise float4 n = sample_l3_normal(plan.value);
        precise float4 t = sample_l3_tint_mask(plan.value); precise float gate = sample_l3_gate(s.uv).r;
        precise float mask = sample_l3_mask(plan.value).r;
        precise float3 tint = qcm_f323_tint(params.l3_words,params.l3_r88,params.instance_scope_flags.w,params.instance_tint_words.w);
        precise float weight = qcm_lay_layer_weight(s,params.l3_words.x,3u,gate,mask);
        bool samples_valid = (!qcm_lay_bit(params.l3_words.x,7u) || qcm_f323_finite4(c))
            && (!qcm_lay_bit(params.l3_words.x,8u) || qcm_f323_finite4(n))
            && (!qcm_lay_bit(params.l3_words.x,12u) || qcm_f323_finite(t.r))
            && (!qcm_lay_bit(params.l3_words.x,10u) || qcm_f323_finite(mask))
            && qcm_f323_finite(gate) && qcm_f323_finite(weight) && qcm_f323_finite3(tint) && all(tint >= ((float3)(0.0)));
        valid = valid && plan.valid && qcm_f323_finite(gate) && qcm_f323_finite(weight);
        if (qcm_lay_layer_active(params.l3_words) && weight >= 0.003921568859368563) {
        qcm_F323Layer local = qcm_f323_layer_local(params.l3_words,params.l3_r86,params.l3_r87,params.l3_r88,params.l3_r89,tint,c,n,t,((float4)(0.0)),false);
            valid = valid && samples_valid && qcm_f323_layer_valid(local);
            acc = qcm_f323_layer_blend_all(acc,local,params.l3_words.x,weight);
            valid = valid && qcm_f323_layer_valid(acc);
        }
    }
    // All implicit material samples have executed before rejection. Primary
    // opacity derivatives are handled after this function by the existing model.
    precise float opacity = sample_l0_opacity_mask(opacity_uv).r;
    precise float z = 1.0 - 0.6000000238418579 * dot(acc.xy,acc.xy);
    precise float3 local_normal = float3(acc.xy, z); precise float norm = dot(local_normal,local_normal);
    valid = valid && qcm_f323_finite(opacity) && qcm_f323_finite(z) && qcm_f323_finite(norm) && norm > 0.0;
    a.material_valid = valid;
    if (valid) {
        a.albedo = acc.rgb * params.color_factor.rgb;
        a.reflectance = acc.s; a.smoothness = acc.g; a.occlusion = acc.o;
        a.normal = mat_apply_normal(s,local_normal * rsqrt(norm),1.0);
        a.emissive = acc.e; a.opacity = opacity;
        a.material_valid = qcm_f323_finite3(a.albedo) && qcm_f323_finite3(a.normal);
    }
    return a;
}
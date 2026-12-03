// Shared layered local helpers: qcm_surface_layered_preview.
// This source retains its native family response and program-specific caller.
SurfaceLitAttributes layered_base_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    precise float2 uv0 = s.uv * params.l0_uv.xy + params.l0_uv.zw;
    qcm_surface_lay_Layer acc = qcm_surface_lay_Layer_make(((float3)(0.0)), 0.0, 0.0, ((float2)(0.0)), 0.0, ((float3)(0.0)));
    precise float4 layer0_emissive_sample = ((float4)(0.0));
    if (qcm_surface_lay_layer_active(params.l0_words)) {
        precise float4 layer0_color_sample = sample_l0_color(uv0);
        precise float4 layer0_normal_sample = sample_l0_normal(uv0);
        precise float4 layer0_tint_sample = sample_l0_tint_mask(uv0);
        layer0_emissive_sample = sample_l0_emissive(uv0);
        acc = qcm_surface_lay_layer_local(params.l0_words, params.l0_r86, params.l0_r87, params.l0_r88, params.l0_r89,
                              layer0_color_sample, layer0_normal_sample, layer0_tint_sample, layer0_emissive_sample, true);
    }
    precise float2 uv1 = s.uv * params.l1_uv.xy + params.l1_uv.zw;
    qcm_surface_lay_Layer l1 = qcm_surface_lay_layer_local(params.l1_words, params.l1_r86, params.l1_r87, params.l1_r88, params.l1_r89,
        sample_l1_color(uv1), sample_l1_normal(uv1), sample_l1_tint_mask(uv1), ((float4)(0.0)), false);
    precise float w1 = qcm_surface_lay_layer_weight(s, params.l1_words.x, 1u, sample_l1_gate(s.uv).r, sample_l1_mask(uv1).r, params.layer_weight_scale, params.layer_weight_operation, params.layer_weight_scope);
    if (params.layer_count > 1.5 && qcm_surface_lay_layer_active(params.l1_words) && w1 >= 0.003921568859368563) {
        acc = qcm_surface_lay_layer_blend_all(acc, l1, params.l1_words.x, w1);
    }
    precise float2 uv2 = s.uv * params.l2_uv.xy + params.l2_uv.zw;
    qcm_surface_lay_Layer l2 = qcm_surface_lay_layer_local(params.l2_words, params.l2_r86, params.l2_r87, params.l2_r88, params.l2_r89,
        sample_l2_color(uv2), sample_l2_normal(uv2), sample_l2_tint_mask(uv2), ((float4)(0.0)), false);
    precise float w2 = qcm_surface_lay_layer_weight(s, params.l2_words.x, 2u, sample_l2_gate(s.uv).r, sample_l2_mask(uv2).r, params.layer_weight_scale, params.layer_weight_operation, params.layer_weight_scope);
    if (params.layer_count > 2.5 && qcm_surface_lay_layer_active(params.l2_words) && w2 >= 0.003921568859368563) {
        acc = qcm_surface_lay_layer_blend_all(acc, l2, params.l2_words.x, w2);
    }
    // Post-loop (F3359-3411): instance colour stand-in; normal z = 1 - 0.6 |xy|^2.
    a.albedo = acc.rgb * params.color_factor.rgb;
    precise float rim_k = 1.0;
    if (params.rim_on != 0u) {
        // db35d68c 1188-1219 / 4976-4991; |V|^2 of the world-space camera ray
        // is unit here (view_dir is normalized), so c436.w enters as its own scale.
        precise float ndv = dot(s.world_normal, s.view_dir);
        rim_k = saturate((params.rim.x - params.rim_distance_scale) * params.rim.y)
            * saturate(ndv * ndv * params.rim.z + params.rim.w);
        a.albedo = params.rim_color.rgb + (a.albedo - params.rim_color.rgb) * rim_k;
    }
    // Transmission (material-layered-transmission.md), Beer-Lambert mode only:
    // record+44 bit22 clear replaces T by a Burley term that is not transcribed,
    // so those records keep the opaque defaults. Rules reject bit13 on layers > 0,
    // whose transmission weight is then 0 and leaves the layer-0 value (db35d68c
    // 3329-3337, 3408-3419). Coverage = instance factor · layer-0 weight lane:
    // COLOR[sel] · gate t[L+192](UV0) · bit10 mask t[L+172] (db35d68c 1385-1445,
    // 2277-2328); rim PSs lerp both toward rim_color.w (4995-5006).
    if (params.transmission_on != 0u && qcm_surface_lay_bit(params.c8.y, 22u)) {
        precise float3 tr = qcm_surface_lay_transmittance(params.l0_words, params.l0_r87, params.c8.y,
            sample_l0_transmission(uv0), sample_l0_side(uv0));
        precise float height = 1.0;
        if (qcm_surface_lay_bit(params.l0_words.x, 11u)) {
            height = sample_l0_height(uv0).r;
        }
        precise float cov = params.coverage
            * qcm_layer_weight_with_height(s.color, params.l0_words, params.l0_r86.w,
                0u, sample_l0_gate(s.uv).r, sample_l0_weight_mask(uv0).r, height,
                params.layer_weight_scale, params.layer_weight_operation, params.layer_weight_scope);
        if (params.rim_on != 0u) {
            tr = ((float3)(params.rim_color.w)) + (tr - ((float3)(params.rim_color.w))) * rim_k;
            cov = params.rim_color.w + (cov - params.rim_color.w) * rim_k;
        }
        a.transmittance = tr;
        a.coverage = cov;
    }
    a.reflectance = acc.s;
    a.smoothness = acc.g;
    if (params.ps582_normal_frame == 1u) {
        // Existing preview XY and interpolated vectors, not recovered own VS varyings.
        // The exact rule binds c8 from the real material record before this caller.
        qcm_Ps582NormalGate preview_gate = qcm_Ps582NormalGate_make(1u, 1u, 2u);
        qcm_Ps582NormalGate source_word_gate = qcm_Ps582NormalGate_make(1u, 1u, 1u);
        qcm_Ps582NormalFrameResult normal_frame = qcm_ps582_normal_frame(qcm_Ps582NormalFrameInputs_make(
            acc.xy, s.raw_world_normal, s.world_tangent,
            select(s.front_facing, 1u, 0u), params.c8.y,
            preview_gate, preview_gate, preview_gate, preview_gate, source_word_gate));
        a.material_valid = normal_frame.computed == 1u && normal_frame.issues == 0u;
        if (a.material_valid) { a.normal = normal_frame.world_normal; }
    } else if (params.ps582_normal_frame == 0u) {
        precise float z = 1.0 - 0.6000000238418579 * dot(acc.xy, acc.xy);
        a.normal = mat_apply_normal(s, normalize(float3(acc.xy, z)), 1.0);
    } else {
        a.material_valid = false;
    }
    a.occlusion = acc.o;
    a.emissive = acc.e;
    // Opacity (material-layer0-opacity.md): the layer-0 mask at +172, as the
    // prepass coverage loop and the shadow alpha test both read it. Their COLOR
    // factor is the prepass VS's own scalar (distance fade, times vertex byte3
    // on some VSs), not this pass's COLOR lanes; it is 1 for every captured
    // record, so it is not modelled. The instance's alpha_cutoff carries the
    // threshold; the per-pixel dither the prepass adds is screen-space runtime.
    a.opacity = sample_l0_opacity_mask(uv0).r;
    // No discard here: primary opacity derivatives must execute first.
    if ((params.ps582_e_enable == 1u)) {
        qcm_ps582_e_PairResult own_e = qcm_surface_ps582_e_preview(s, layer0_emissive_sample.rgb);
        bool own_e_valid = own_e.computed == 1u && own_e.issues == 0u;
        a.material_valid = a.material_valid && own_e_valid;
        // Failed zero storage is never consumed; the model rejects material_valid.
        a.emissive = ((float3)(0.0));
        if ((own_e_valid)) { a.emissive = own_e.emission; }
    } else if ((params.ps582_e_enable != 0u)) {
        a.material_valid = false;
    }
    return a;
}

// Bound own atlas inputs; this function never changes generic coverage or opacity.




SurfaceLitAttributes rare4d76_base_material(Surface s) { return layered_base_material(s); }

// Own 4d76ca9d bounded RGB response; existing preview producer inputs are origin1.
// Original postwet phi is independent. This cut supports only the exact own single contexts.
SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a = rare4d76_base_material(s);
    if (params.rare4d76_rgb_profile==0u) {return a;}
    if (params.rare4d76_rgb_profile!=1u
        || params.layer_count!=1.0
        || params.ps582_normal_frame!=0u
        || params.ps582_e_enable!=0u) {a.material_valid=false;return a;}
    if (!a.material_valid) {return a;}
    // All existing implicit samples and producer operations have already executed once.
    qcm_Rare4d76RgbResponse response = qcm_rare4d76_rgb_response(a.albedo,a.reflectance);
    if (response.computed!=1u || response.issues!=0u) {a.material_valid=false;return a;}
    a.rgb_cd=response.cd; a.rgb_f0=response.f0; a.rgb_available=true;
    return a;
}
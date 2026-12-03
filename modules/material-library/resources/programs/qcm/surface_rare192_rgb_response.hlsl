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
        precise float cov = params.coverage
            * qcm_surface_lay_layer_weight(s, params.l0_words.x, 0u, sample_l0_gate(s.uv).r, sample_l0_weight_mask(uv0).r, params.layer_weight_scale, params.layer_weight_operation, params.layer_weight_scope);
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
        if (params.rare192_frame_profile==0u) {
            precise float z = 1.0 - 0.6000000238418579 * dot(acc.xy, acc.xy);
            a.normal = mat_apply_normal(s, normalize(float3(acc.xy, z)), 1.0);
        } else if (params.rare192_frame_profile==1u
            &&engine_source_record_validated()
            &&qcm_rare192pp_gate(params.rare192_geometry_gate)) {
            qcm_Rare192Frame own_frame = qcm_rare192_frame(acc.xy,s.raw_world_normal,s.world_tangent,
                s.front_facing,params.rare192_raw8.y);
            a.material_valid=a.material_valid&&own_frame.computed==1u&&own_frame.issues==0u;
            if (a.material_valid) {a.normal=own_frame.normal;}
        } else {a.material_valid=false;}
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




SurfaceLitAttributes rare192_base_material(Surface s) { return layered_base_material(s); }

// Own 19217c3f bounded RGB response; existing preview producer inputs are origin1.
// Original postwet phi is independent. This cut supports only the exact own single/dual contexts.
SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a = rare192_base_material(s);
    if (params.rare192_frame_profile!=0u
        &&(params.rare192_frame_profile!=1u||params.ps582_normal_frame!=0u||params.ps582_e_enable!=0u)) {a.material_valid=false;}
    if (params.rare192_rgb_profile==0u) {return a;}
    if (params.rare192_rgb_profile!=1u
        || (params.layer_count!=1.0 && params.layer_count!=2.0)
        || params.ps582_normal_frame!=0u
        || params.ps582_e_enable!=0u) {a.material_valid=false;return a;}
    if (!a.material_valid) {return a;}
    // All existing implicit samples and producer operations have already executed once.
    qcm_Rare192RgbResponse response = qcm_rare192_rgb_response(a.albedo,a.reflectance);
    if (response.computed!=1u || response.issues!=0u) {a.material_valid=false;return a;}
    a.rgb_cd=response.cd; a.rgb_f0=response.f0; a.rgb_available=true;
    return a;
}

// Existing MaterialMask entry. Primary template opacity derivatives still run first.
uint evaluate_coverage(Surface s, SurfaceLitAttributes a) {
    // Off reproduces the old stencil; these repeat its two opacity derivatives.
    precise float old_dx = ddx(a.opacity);precise float old_dy = ddy(a.opacity);
    uint old_mask = engine_coverage(a.opacity,old_dx,old_dy,params.engine_alpha_cutoff);
    if (params.rare192_coverage_profile==0u) {return old_mask;}
    if (params.rare192_coverage_profile!=1u
        ||!engine_source_record_validated() ||params.rare192_prepass_kind==0u
        ||!engine_rare192_mask_is_resident() ||!engine_rare192_noise_is_resident()
        ||!qcm_rare192pp_gate(params.rare192_geometry_gate)
        ||!qcm_rare192pp_gate(params.rare192_scene_gate)
        ||!qcm_rare192pp_gate(params.rare192_sampler_gate)
        ||!qcm_rare192pp_gate(params.rare192_primitive_gate)
        ||frame.light_count.y==0u||frame.light_count.z!=4u) {return 0u;}
    // Bounded original domain: no VS depth fade, no PS early fade, identity
    // descriptor adaptation. The recursive descriptor loop is not truncated.
    uint prepared_byte = params.rare192_prepared68&255u;
    precise float prepared_float = float(prepared_byte);uint prepared_word = uint(prepared_float);
    if ((params.rare192_raw8.x&2097152u)!=0u
        ||((prepared_word&6u)==6u&&(params.rare192_raw8.y&32u)!=0u)
        ||((params.rare192_raw85.x>>4u)&7u)>5u
        ||params.rare192_descriptor_index>=params.rare192_scene510_x) {return 0u;}
    precise float4 clip = mul(frame.view_projection, float4(s.world_position, 1.0));
    qcm_Rare192PPAddress address = qcm_rare192pp_address(float3(clip.xy, clip.w),params.rare192_camera6,
        params.rare192_camera7.x,params.rare192_scene39.x);
    precise float scalar = qcm_rare192pp_scalar(params.rare192_raw8.x,params.rare192_raw85.x,s.center_color.a);
    qcm_Rare192PPUV vertex_uv = qcm_rare192pp_vertex_uv(s.center_uv,params.rare192_raw85.z,params.rare192_raw85.w);
    qcm_Rare192PPUV uv = qcm_rare192pp_uv(vertex_uv.value,params.rare192_raw85,params.rare192_raw86,
        params.rare192_raw89,params.rare192_scene504_w);
    uint4 view = engine_rare192_noise_view_info();
    if (any(view!=uint4(128u, 128u, 64u, 1u))) {return 0u;}
    // Original mandatory Gather4 before threshold selection and fine derivatives.
    precise float4 gathered = rare192_noise_texture.GatherRed(rare192_noise_sampler, float3(engine_physical_uv(address.uv,engine_rare192_noise_metrics()), float(int(address.layer))));
    precise float4 thresholds = qcm_rare192pp_thresholds(gathered,params.rare192_scene39.y);
    precise float2 fine_x = ddx_fine(uv.value);precise float2 fine_y = ddy_fine(uv.value);
    precise float2 dx = float2(params.rare192_camera7.y*fine_x.x, fine_x.y*params.rare192_camera7.y);
    precise float2 dy = float2(fine_y.x*params.rare192_camera7.y, fine_y.y*params.rare192_camera7.y);
    qcm_Rare192PPCoverage folded = qcm_Rare192PPCoverage_make(0u,1.0,0u);
    bool finite = qcm_rare192pp_finite2(dx)&&qcm_rare192pp_finite2(dy)&&qcm_rare192pp_finite4(gathered);
    for(uint tap = 0u;tap<4u;tap=tap+1u) {
        precise float2 coord = qcm_rare192pp_tap(uv.value,dx,dy,params.rare192_packed_offsets,tap);
        precise float sampled = rare192_mask_texture.SampleBias(rare192_mask_sampler, engine_physical_uv(coord,engine_rare192_mask_metrics()), 0.0).r;
        // Per-tap multiply/FMin/strict comparison/OR precede the next sample.
        folded=qcm_rare192pp_fold(folded,sampled,scalar,thresholds[tap],tap);
        finite=finite&&qcm_rare192pp_finite2(coord);
    }
    // Rejection is not computed coverage success; no failed storage/fallback is used.
    if (!finite||address.issues!=0u||vertex_uv.issues!=0u||uv.issues!=0u
        ||folded.issues!=0u||!qcm_rare192pp_finite(s.center_color.a)
        ||s.center_color.a<0.0||s.center_color.a>1.0) {return 0u;}
    return folded.mask;
}
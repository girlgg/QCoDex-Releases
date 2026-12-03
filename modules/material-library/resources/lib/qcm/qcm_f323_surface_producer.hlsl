// requires: mat_core, qcm_layered, qcm_f323_layer_ops, qcm_f323_local, qcm_f323_instance_uv, qcm_f323_surface
// Native F323 local/source producers. F line refs identify its original DXIL.
// Each layer reads
// its raw record words like the PS: w = r85 words (flags, exec, uv, offset),
// r86 / r88 the byte and half constants, r87 the emissive colour.

// 11/11/10 packed halves (F1182-1192): ((w << 4) & 32752), ((w >> 7) & 32752), (w >> 22) << 5.

// One layer's local values (F1522-2091). `c`, `n`, `t`, `em` are the colour,
// normal/G, tint-mask and emissive samples at the layer UV. Layers 1 and 2
// have no emissive slot (the binding budget); a layer > 0 with flags bit9 is
// rejected by the rules instead of being drawn without its term.
qcm_LayLayer qcm_lay_layer_local(uint4 words, uint4 r86, uint4 r87, uint4 r88, uint4 r89, float4 c, float4 n, float4 t, float4 em, bool layer0) {
    uint flags = words.x;
    qcm_LayLayer result_value = (qcm_LayLayer)0;
    precise float m = select(qcm_lay_bit(flags, 12u), t.r, 1.0);                           // F1529, F2373-2377
    precise float3 tint = float3(qcm_lay_byte(r88.x, 0u), qcm_lay_byte(r88.x, 1u), qcm_lay_byte(r88.x, 2u));   // F1228-1237
    precise float3 reference = float3(qcm_lay_byte(r88.y, 0u), qcm_lay_byte(r88.y, 1u), qcm_lay_byte(r88.y, 2u)); // F1534-1547
    precise float3 slope = float3(qcm_lay_half_lo(r88.z), qcm_lay_half_hi(r88.z), qcm_lay_half_lo(r88.w));     // F1565-1575
    if (qcm_lay_bit(flags, 7u)) {
        precise float s0 = (c.a * float(r86.x & 255u) + float((r86.x >> 8u) & 255u)) * 0.003921568393707275; // F1805-1812
        if (qcm_lay_bit(flags, 29u)) {
            // Remap (F1813-1871).
            precise float3 x = saturate((qcm_native_approx_sqrt(c.rgb) - reference) * slope + tint);
            result_value.rgb = lerp(c.rgb, x * x, m);
            precise float alpha = (float(r88.x >> 24u) - float(r88.y >> 24u)) * 0.003921568859368563;
            result_value.s = s0 + (saturate(s0 + alpha) - s0) * m;
        } else if (qcm_lay_bit(flags, 31u)) {
            // Nonlinear (F1873-1906).
            precise float3 q = ((float3)(0.5)) + (sqrt(tint) - ((float3)(0.5))) * m;
            precise float3 x = sqrt(c.rgb);
            precise float3 y = ((((float3)(1.0)) - 2.0 * q) * x + 2.0 * q) * x;
            result_value.rgb = y * y;
            result_value.s = s0;
        } else {
            // Basic (F1908-1922).
            result_value.rgb = (((float3)(1.0)) + m * (tint * tint - ((float3)(1.0)))) * c.rgb;
            result_value.s = s0;
        }
    } else {
        result_value.rgb = ((float3)(1.0));
        result_value.s = 0.035614367574453354;                                        // F2514
    }
    if (qcm_lay_bit(flags, 8u)) {
        // G, GA normal (F1961-2012); bytes 4..6 of r86 (+160).
        precise float g0 = (n.r * float(r86.y & 255u) + float((r86.y >> 8u) & 255u)) * 0.003921568393707275;
        precise float g = g0;
        if (qcm_lay_bit(flags, 30u)) {
            g = g0 + (saturate((g0 - qcm_lay_half_hi(r89.x)) * qcm_lay_half_lo(r89.x) + qcm_lay_half_lo(r89.y)) - g0) * m;
        }
        result_value.g = g;
        precise float strength = float((r86.y >> 16u) & 255u) * 0.003921568393707275;

        precise float u = 2.0 * (0.5 + (n.g - 0.5) * strength) - 1.0;
        precise float v = 2.0 * (0.5 + (n.a - 0.5) * strength) - 1.0;
        precise float a = (u + v) * 0.5;
        precise float b = (u - v) * 0.5;
        precise float3 local = float3(a, b, 1.0 - abs(a) - abs(b));
        result_value.xy = local.xy * rsqrt(dot(local, local));
        result_value.o = n.b;
    } else {
        result_value.g = 0.3499999940395355;                                          // F2014
        result_value.xy = ((float2)(0.0));
        result_value.o = 1.0;
    }
    if (qcm_lay_bit(flags, 9u)) {
        // Emissive (F1933-1960): sample × r87 w1 colour × cb30.x (runtime).
        precise float3 sample_value = em.rgb;
        if (qcm_lay_bit(flags, 20u)) { sample_value *= params.emissive_bit20_scale; }
        result_value.e = sample_value * qcm_lay_packed3(r87.y) * params.emissive_scale;
    } else {
        result_value.e = ((float3)(0.0));
    }
    return result_value;
}

// Rational G blend of aux mode 1 (F2299-2317).


// Composite of layer k > 0 over `prev` with weight w (F2123-2377).

// Layer k > 0 weight (F1072-1093, F1095-1133, F1970-2020): COLOR channel
// sel = (flags >> 4) & 7 (4 = the layer index), times the gate's R at UV0,
// times the mask's R at the layer UV when flags bit10 (bit23 thresholds it).


// Flags-bit13 transmittance of one layer in Beer-Lambert mode
// (material-layered-transmission.md; db35d68c 2934-2969, 3034-3128):
//   thickness d = flags bit14 ? max(t[L+188].a · f16 lo11(L+40), 1/255) : 1/255
//   c = r87 @L+32 bytes 0..2 / 255,  v = flags bit13 ? t[L+184].rgb · c² : 0
//   T = max(exp2(e · log2 v), 0),  e = (record+44 bit22 ? d : 1) · f16 mid11(L+40)


// E2660 finite prefix only: actual current Pixel/UV and labelled authored runtime.
// All implicit material samples are obtained before this pure call or any failure.

SurfaceLitAttributes qcm_f323i_legacy_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    precise float2 uv0 = s.uv * params.l0_uv.xy + params.l0_uv.zw;
    qcm_LayLayer acc = qcm_LayLayer_make(((float3)(0.0)), 0.0, 0.0, ((float2)(0.0)), 0.0, ((float3)(0.0)));
    precise float4 layer0_emissive_sample = ((float4)(0.0));
    if (qcm_lay_layer_active(params.l0_words)) {
        precise float4 layer0_color_sample = sample_l0_color(uv0);
        precise float4 layer0_normal_sample = sample_l0_normal(uv0);
        precise float4 layer0_tint_sample = sample_l0_tint_mask(uv0);
        layer0_emissive_sample = sample_l0_emissive(uv0);
        acc = qcm_lay_layer_local(params.l0_words, params.l0_r86, params.l0_r87, params.l0_r88, params.l0_r89,
                              layer0_color_sample, layer0_normal_sample, layer0_tint_sample, layer0_emissive_sample, true);
    }
    precise float2 uv1 = s.uv * params.l1_uv.xy + params.l1_uv.zw;
    qcm_LayLayer l1 = qcm_lay_layer_local(params.l1_words, params.l1_r86, params.l1_r87, params.l1_r88, params.l1_r89,
        sample_l1_color(uv1), sample_l1_normal(uv1), sample_l1_tint_mask(uv1), ((float4)(0.0)), false);
    precise float w1 = qcm_lay_layer_weight(s, params.l1_words.x, 1u, sample_l1_gate(s.uv).r, sample_l1_mask(uv1).r);
    if (params.active_count > 1u && qcm_lay_layer_active(params.l1_words) && w1 >= 0.003921568859368563) {
        acc = qcm_lay_layer_blend_all(acc, l1, params.l1_words.x, w1);
    }
    precise float2 uv2 = s.uv * params.l2_uv.xy + params.l2_uv.zw;
    qcm_LayLayer l2 = qcm_lay_layer_local(params.l2_words, params.l2_r86, params.l2_r87, params.l2_r88, params.l2_r89,
        sample_l2_color(uv2), sample_l2_normal(uv2), sample_l2_tint_mask(uv2), ((float4)(0.0)), false);
    precise float w2 = qcm_lay_layer_weight(s, params.l2_words.x, 2u, sample_l2_gate(s.uv).r, sample_l2_mask(uv2).r);
    if (params.active_count > 2u && qcm_lay_layer_active(params.l2_words) && w2 >= 0.003921568859368563) {
        acc = qcm_lay_layer_blend_all(acc, l2, params.l2_words.x, w2);
    }
    // Post-loop (F3359-3411): instance colour stand-in; normal z = 1 - 0.6 |xy|^2.
    a.albedo = acc.rgb * params.color_factor.rgb;


    a.reflectance = acc.s;
    a.smoothness = acc.g;
    precise float z = 1.0 - 0.6000000238418579 * dot(acc.xy, acc.xy);
    a.normal = mat_apply_normal(s, normalize(float3(acc.xy, z)), 1.0);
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
    return a;
}

// Domain checks consume already-produced layer values; they are not a replacement producer.

// Own loop-end CNS/Side preview; response is explicitly before unknown prefix/wet/global.

SurfaceLitAttributes qcm_f323p_source_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    uint header = params.active_count;
    bool uniform_ready = qcm_f323_i_gate(params.source_count_gate)&&params.source_runtime_count==header
        &&(header==1u||header==2u||header==3u)&&qcm_f323_i_gate(params.source_time_gate)
        &&qcm_f323_i_gate(params.source_geometry_gate)&&qcm_f323_i_gate(params.source_surface_cut_gate)

        &&qcm_f323_p_authored(params.post_reload_gate)==0u&&qcm_f323_p_authored(params.post_scene_gate)==0u
        &&qcm_f323_p_authored(params.post_selected_gate)==0u&&qcm_f323_p_authored(params.post_basis_gate)==0u
        &&qcm_f323_p_authored(params.post_sampler_gate)==0u&&frame.light_count.y!=0u;
    if (!uniform_ready) { a.material_valid=false; return a; }
    bool valid = qcm_f323_i_finite4(s.color);
    qcm_F323SurfaceResult acc = qcm_f323_s_empty(); precise float2 opacity_uv = s.uv;
    {
        precise float gate = sample_l0_gate(s.uv).r;
        qcm_F323IPlan plan = qcm_f323_i_plan(params.l0_words,params.l0_r86,params.l0_r88,params.l0_r89,
            params.source_l0_r91,params.source_l0_r95,s.uv,params.source_uv_time,
            params.source_scope_words.x,params.source_tint_words.x,params.source_offset_words.x,params.source_atlas_words.x,
            params.source_l0_scope_gate,params.source_l0_tint_gate,params.source_l0_offset_gate,params.source_l0_atlas_gate);
        precise float mask = 1.0; // Original first layer bypasses the later mask block.
        // Original C/T/N/Side implicit nodes: material-uniform flags only, never plan.valid.
        precise float4 c = ((float4)(0.0));precise float t = 0.0;precise float4 n = ((float4)(0.0));precise float3 side = ((float3)(0.0));
        if (qcm_lay_bit(params.l0_words.x,7u)) { c=sample_l0_color(plan.uv); }
        if (qcm_lay_bit(params.l0_words.x,12u)) { t=sample_l0_tint_mask(plan.uv).r; }
        // The selected exact file domain has FLAGS9 clear; no original E sample is fabricated.
        if (qcm_lay_bit(params.l0_words.x,8u)) { n=sample_l0_normal(plan.uv); }
        if ((params.l0_words.x&507904u)!=0u) { side=sample_l0_side(plan.uv).rgb; }
        precise float weight = qcm_lay_layer_weight(s,params.l0_words.x,0u,gate,mask);
        valid=valid&&plan.valid&&qcm_f323_s_finite(gate)&&qcm_f323_s_finite(mask)&&qcm_f323_s_finite(weight);
        qcm_F323SurfaceResult local = qcm_f323_s_local(qcm_F323SurfaceInput_make(
            params.l0_words,params.l0_r86,params.l0_r87,params.l0_r88,params.l0_r89,
            params.source_l0_r90.w,params.source_l0_r93.y,plan.tint,float4(1.0, 0.0, 0.0, 1.0),
            c,t,n,side,((float3)(0.0)),((float3)(0.0)),0.0,0u,
            uint3(1u, 1u, 2u),params.source_geometry_gate,((uint3)(0u))));
        // EXEC22 clear: %1158 preserves previous tracking, initially %703=0.
        acc=qcm_f323_s_fold(acc,local,params.l0_words.x,weight,true,acc.value.tracking,
            params.emissive_blend_scale,params.source_surface_cut_gate);
        valid=valid&&acc.computed==1u&&acc.issues==0u;
        opacity_uv=plan.uv;
    }
    if (header>1u) {
        precise float gate = sample_l1_gate(s.uv).r;
        qcm_F323IPlan plan = qcm_f323_i_plan(params.l1_words,params.l1_r86,params.l1_r88,params.l1_r89,
            params.source_l1_r91,params.source_l1_r95,s.uv,params.source_uv_time,
            params.source_scope_words.y,params.source_tint_words.y,params.source_offset_words.y,params.source_atlas_words.y,
            params.source_l1_scope_gate,params.source_l1_tint_gate,params.source_l1_offset_gate,params.source_l1_atlas_gate);
        precise float mask = 1.0; if (qcm_lay_bit(params.l1_words.x,10u)) { mask=sample_l1_mask(plan.uv).r; }
        // Original C/T/N/Side implicit nodes: material-uniform flags only, never plan.valid.
        precise float4 c = ((float4)(0.0));precise float t = 0.0;precise float4 n = ((float4)(0.0));precise float3 side = ((float3)(0.0));
        if (qcm_lay_bit(params.l1_words.x,7u)) { c=sample_l1_color(plan.uv); }
        if (qcm_lay_bit(params.l1_words.x,12u)) { t=sample_l1_tint_mask(plan.uv).r; }
        // The selected exact file domain has FLAGS9 clear; no original E sample is fabricated.
        if (qcm_lay_bit(params.l1_words.x,8u)) { n=sample_l1_normal(plan.uv); }
        if ((params.l1_words.x&507904u)!=0u) { side=sample_l1_side(plan.uv).rgb; }
        precise float weight = qcm_lay_layer_weight(s,params.l1_words.x,1u,gate,mask);
        valid=valid&&plan.valid&&qcm_f323_s_finite(gate)&&qcm_f323_s_finite(mask)&&qcm_f323_s_finite(weight);
        if (qcm_lay_layer_active(params.l1_words)&&weight>=0.003921568859368563) {
            qcm_F323SurfaceResult local = qcm_f323_s_local(qcm_F323SurfaceInput_make(
                params.l1_words,params.l1_r86,params.l1_r87,params.l1_r88,params.l1_r89,
                params.source_l1_r90.w,params.source_l1_r93.y,plan.tint,float4(1.0, 0.0, 0.0, 1.0),
                c,t,n,side,((float3)(0.0)),((float3)(0.0)),0.0,0u,
                uint3(1u, 1u, 2u),params.source_geometry_gate,((uint3)(0u))));
            // EXEC22 clear: %1158 preserves previous tracking, initially %703=0.
            acc=qcm_f323_s_fold(acc,local,params.l1_words.x,weight,false,acc.value.tracking,
                params.emissive_blend_scale,params.source_surface_cut_gate);
            valid=valid&&acc.computed==1u&&acc.issues==0u;
        }
    }
    if (header>2u) {
        precise float gate = sample_l2_gate(s.uv).r;
        qcm_F323IPlan plan = qcm_f323_i_plan(params.l2_words,params.l2_r86,params.l2_r88,params.l2_r89,
            params.source_l2_r91,params.source_l2_r95,s.uv,params.source_uv_time,
            params.source_scope_words.z,params.source_tint_words.z,params.source_offset_words.z,params.source_atlas_words.z,
            params.source_l2_scope_gate,params.source_l2_tint_gate,params.source_l2_offset_gate,params.source_l2_atlas_gate);
        precise float mask = 1.0; if (qcm_lay_bit(params.l2_words.x,10u)) { mask=sample_l2_mask(plan.uv).r; }
        // Original C/T/N/Side implicit nodes: material-uniform flags only, never plan.valid.
        precise float4 c = ((float4)(0.0));precise float t = 0.0;precise float4 n = ((float4)(0.0));precise float3 side = ((float3)(0.0));
        if (qcm_lay_bit(params.l2_words.x,7u)) { c=sample_l2_color(plan.uv); }
        if (qcm_lay_bit(params.l2_words.x,12u)) { t=sample_l2_tint_mask(plan.uv).r; }
        // The selected exact file domain has FLAGS9 clear; no original E sample is fabricated.
        if (qcm_lay_bit(params.l2_words.x,8u)) { n=sample_l2_normal(plan.uv); }
        if ((params.l2_words.x&507904u)!=0u) { side=sample_l2_side(plan.uv).rgb; }
        precise float weight = qcm_lay_layer_weight(s,params.l2_words.x,2u,gate,mask);
        valid=valid&&plan.valid&&qcm_f323_s_finite(gate)&&qcm_f323_s_finite(mask)&&qcm_f323_s_finite(weight);
        if (qcm_lay_layer_active(params.l2_words)&&weight>=0.003921568859368563) {
            qcm_F323SurfaceResult local = qcm_f323_s_local(qcm_F323SurfaceInput_make(
                params.l2_words,params.l2_r86,params.l2_r87,params.l2_r88,params.l2_r89,
                params.source_l2_r90.w,params.source_l2_r93.y,plan.tint,float4(1.0, 0.0, 0.0, 1.0),
                c,t,n,side,((float3)(0.0)),((float3)(0.0)),0.0,0u,
                uint3(1u, 1u, 2u),params.source_geometry_gate,((uint3)(0u))));
            // EXEC22 clear: %1158 preserves previous tracking, initially %703=0.
            acc=qcm_f323_s_fold(acc,local,params.l2_words.x,weight,false,acc.value.tracking,
                params.emissive_blend_scale,params.source_surface_cut_gate);
            valid=valid&&acc.computed==1u&&acc.issues==0u;
        }
    }
    // All active implicit samples complete before any varying caller validity consumption.
    precise float opacity = sample_l0_opacity_mask(opacity_uv).r;
    // Uniform raw snapshot policy: each pure API reload remains an independent endpoint.
    // Original prefix implicit samples consume TEXCOORDS %94/%95, not layer plan UV.
    qcm_F323PostRequests requests = qcm_f323_p_requests(params.c8,params.c8,params.c8,params.post_descriptor_indices,
        params.post_scene510_a,params.post_scene510_b,params.post_scene510_c,
        params.post_descriptor_gate,params.post_descriptor_gate,params.post_descriptor_gate);
    precise float sample104 = 0.0;precise float sample108 = 0.0;precise float sample112 = 0.0;
    // Material-uniform source branches only; no varying success controls implicit sampling.
    if ((params.c8.x&0x80000000u)!=0u) { sample104=sample_post_prefix104(s.uv).r; }
    if ((params.c8.y&1u)!=0u) { sample108=sample_post_prefix108(s.uv).r; }
    if ((params.c8.y&4u)!=0u && (params.c8.y&2u)!=0u) { sample112=sample_post_prefix112(s.uv).r; }
    // Plan failure is rejected as qualification, never consumed as a source sample success.
    uint3 request_gate = select(requests.computed==1u&&requests.issues==0u, ((uint3)(1u)), ((uint3)(0u)));
    qcm_F323PostResult post = qcm_f323_p_material(qcm_F323PostInput_make(
        acc,params.c8,params.c8,params.c8,params.c8,params.c8,params.c8,
        params.post_raw36,params.post_raw77,sample104,sample108,sample112,
        params.post_scene23.x,params.post_scene23.y,asfloat(params.post_t24_172_173),
        params.post_selected191_194,params.post_selected155,params.post_selected163,
        params.post_t24_174,params.post_t24_177,params.post_scene20_x,
        params.post_camera5_x,params.post_scene248_z,
        s.raw_world_normal,s.world_tangent,select(s.front_facing, 1.0, -1.0),
        uint3(1u, 1u, 2u),params.post_reload_gate,request_gate,params.post_sampler_gate,
        params.post_scene_gate,params.post_selected_gate,params.post_basis_gate));
    valid=valid&&acc.computed==1u&&acc.issues==0u&&requests.computed==1u&&requests.issues==0u
        &&post.computed==1u&&post.issues==0u&&qcm_f323_s_finite(opacity);
    a.albedo=post.colour3535;a.reflectance=post.s3544;a.smoothness=post.g3576;
    a.occlusion=post.ao3547;a.emissive=post.emission3538;a.opacity=opacity;
    a.normal=post.normal3532;
    a.f323_own=true;a.f323_cd=post.cd3564;a.f323_f0=post.f0_3573;
    // MFP/amount remain loop-end values: their actual optical consumers are later gaps.
    a.f323_mfp=acc.value.mfp;a.f323_amount=acc.value.amount;
    a.f323_side_colour=post.side3598;a.f323_film=post.film3548;
    a.f323_side_weight=post.side_weight3549;a.f323_threshold=post.threshold3551;
    a.f323_m=post.m3554;a.f323_exec17=post.exec17_3550;a.f323_loop_coverage=post.coverage3545;
    a.f323_tracking=acc.value.tracking; // Original %2436; independent of post.M3554.
    a.material_valid=valid&&qcm_f323_s_finite3(a.normal);
    return a;
}

SurfaceLitAttributes qcm_f323e_source_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    uint header = params.active_count;
    bool uniform_ready = qcm_f323_i_gate(params.source_count_gate)&&params.source_runtime_count==header
        &&header==1u&&qcm_f323_i_gate(params.source_time_gate)
        &&qcm_f323_i_gate(params.source_geometry_gate)&&qcm_f323_i_gate(params.source_surface_cut_gate)

        &&all(params.source_emission_gate==uint3(1u, 1u, 1u));
    if (!uniform_ready) { a.material_valid=false; return a; }
    bool valid = qcm_f323_i_finite4(s.color)&&qcm_f323_i_finite3(params.color_factor.xyz);
    qcm_F323SurfaceResult acc = qcm_f323_s_empty(); precise float2 opacity_uv = s.uv;
    {
        precise float gate = sample_l0_gate(s.uv).r;
        // File R77 snapshot is reread twice under explicitly authored immutable-file policy.
        // Actual runtime t42 reload equivalence and s9 descriptor remain unverified.
        qcm_F323EmissionPrefixResult emission_prefix = qcm_f323_e_prefix(qcm_F323EmissionPrefixInput_make(
            params.l0_r87.y,params.l0_words.y,params.source_emission_scene30_x,
            params.source_emission_selected194,params.source_emission_selected163,params.source_emission_mask174,
            params.post_raw77,params.post_raw77,
            params.source_emission_scope192,params.source_emission_instance0,params.source_emission_instance4,
            params.source_emission_scene24_x,params.source_emission_descriptor_index,params.source_emission_scene510,
            uint3(1u, 1u, 2u),params.source_emission_gate));
        qcm_F323IPlan plan = qcm_f323_i_plan(params.l0_words,params.l0_r86,params.l0_r88,params.l0_r89,
            params.source_l0_r91,params.source_l0_r95,s.uv,params.source_uv_time,
            params.source_scope_words.x,params.source_tint_words.x,params.source_offset_words.x,params.source_atlas_words.x,
            params.source_l0_scope_gate,params.source_l0_tint_gate,params.source_l0_offset_gate,params.source_l0_atlas_gate);
        precise float mask = 1.0; // Original first layer bypasses the later mask block.
        // Original C/T/N/Side implicit nodes: material-uniform flags only, never plan.valid.
        precise float4 c = ((float4)(0.0));precise float t = 0.0;precise float4 n = ((float4)(0.0));precise float3 side = ((float3)(0.0));precise float3 emission_sample = ((float3)(0.0));
        if (qcm_lay_bit(params.l0_words.x,7u)) { c=sample_l0_color(plan.uv); }
        if (qcm_lay_bit(params.l0_words.x,12u)) { t=sample_l0_tint_mask(plan.uv).r; }
        // Original FLAGS9 false edge %1933: R73/+308 implicit s9 Sample, RGB only.
        if (qcm_lay_bit(params.l0_words.x,9u)) { emission_sample=sample_source_emission_sample(plan.uv).rgb; }
        if (qcm_lay_bit(params.l0_words.x,8u)) { n=sample_l0_normal(plan.uv); }
        if ((params.l0_words.x&507904u)!=0u) { side=sample_l0_side(plan.uv).rgb; }
        precise float weight = qcm_lay_layer_weight(s,params.l0_words.x,0u,gate,mask);
        valid=valid&&plan.valid&&qcm_f323_s_finite(gate)&&qcm_f323_s_finite(mask)&&qcm_f323_s_finite(weight);
        qcm_F323SurfaceResult local = qcm_f323_s_local(qcm_F323SurfaceInput_make(
            params.l0_words,params.l0_r86,params.l0_r87,params.l0_r88,params.l0_r89,
            params.source_l0_r90.w,params.source_l0_r93.y,plan.tint,float4(1.0, 0.0, 0.0, 1.0),
            c,t,n,side,emission_sample,emission_prefix.rgb921,params.source_emission_scene4_x,emission_prefix.special601,
            uint3(1u, 1u, 2u),params.source_geometry_gate,params.source_emission_gate));
        // EXEC22 clear: %1158 preserves previous tracking, initially %703=0.
        acc=qcm_f323_s_fold(acc,local,params.l0_words.x,weight,true,acc.value.tracking,
            params.emissive_blend_scale,params.source_surface_cut_gate);
        valid=valid&&acc.computed==1u&&acc.issues==0u
            &&emission_prefix.computed==1u&&emission_prefix.issues==0u;
        opacity_uv=plan.uv;
    }
    // All active implicit samples complete before any varying caller validity consumption.
    precise float opacity = sample_l0_opacity_mask(opacity_uv).r;
    // Profile4 is actual one-layer E fold with local CNS; post-loop prefix/wet/global remain a labelled cut.
    precise float3 preview_colour = acc.value.colour*params.color_factor.rgb;
    qcm_F323SurfaceResponse response = qcm_f323_s_response(preview_colour,acc.value.s,acc.value.g,params.source_surface_cut_gate);
    precise float z = 1.0-0.6000000238418579*dot(acc.value.xy,acc.value.xy);
    precise float3 local_normal = float3(acc.value.xy, z);precise float length2 = dot(local_normal,local_normal);
    valid=valid&&acc.computed==1u&&acc.issues==0u&&response.computed==1u&&response.issues==0u
        &&qcm_f323_s_finite(opacity)&&qcm_f323_s_finite3(preview_colour)
        &&qcm_f323_s_finite(z)&&qcm_f323_s_finite(length2)&&length2>0.0;
    a.albedo=preview_colour;a.reflectance=acc.value.s;a.smoothness=acc.value.g;
    a.occlusion=acc.value.ao;a.emissive=acc.value.emission;a.opacity=opacity;
    if (valid) { a.normal=mat_apply_normal(s,normalize(local_normal),1.0); }
    a.f323_own=true;a.f323_cd=response.cd;a.f323_f0=response.f0;
    a.f323_mfp=acc.value.mfp;a.f323_side_colour=acc.value.side_colour;
    a.f323_film=acc.value.film;a.f323_amount=acc.value.amount;
    a.f323_side_weight=acc.value.side_weight;a.f323_threshold=acc.value.threshold;
    a.f323_m=acc.value.m;a.f323_exec17=acc.value.exec17;a.f323_loop_coverage=acc.value.coverage;
    a.material_valid=valid&&qcm_f323_s_finite3(a.normal);
    return a;
}
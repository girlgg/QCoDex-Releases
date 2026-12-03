// E662 preview formulas use current file layer operands.
// Shared local math does not make different native shader contracts interchangeable.
// Supported branches and runtime cuts are explicit; complete native frame execution remains unverified.

struct LayLayer {
    float3 rgb;
    float s;
    float g;
    float2 xy;
    // Occlusion: t72.b (F2017, consumed by lighting F5277 / F5424).
    float o;
    float3 e;
};
LayLayer LayLayer_make(float3 rgb, float s, float g, float2 xy, float o, float3 e) { LayLayer result_struct = {rgb, s, g, xy, o, e}; return result_struct; }

float lay_byte(uint word, uint index) {
    return float((word >> (8u * index)) & 255u) / 255.0;
}

float lay_half_lo(uint word) {
    return float2(f16tof32((word) & 65535u), f16tof32((word) >> 16u)).x;
}

float lay_half_hi(uint word) {
    return float2(f16tof32((word) & 65535u), f16tof32((word) >> 16u)).y;
}

// 11/11/10 packed halves (F1182-1192): ((w << 4) & 32752), ((w >> 7) & 32752), (w >> 22) << 5.
float3 lay_packed3(uint word) {
    return float3(lay_half_lo((word << 4u) & 32752u), lay_half_lo((word >> 7u) & 32752u), lay_half_lo((word >> 22u) << 5u));
}

bool lay_bit(uint word, uint bit) {
    return ((word >> bit) & 1u) != 0u;
}

// One layer's local values (F1522-2091). `c`, `n`, `t`, `em` are the colour,
// normal/G, tint-mask and emissive samples at the layer UV. Layers 1 and 2
// have no emissive slot (the binding budget); a layer > 0 with flags bit9 is
// rejected by the rules instead of being drawn without its term.
LayLayer lay_layer_local(uint4 words, uint4 r86, uint4 r87, uint4 r88, uint4 r89, float4 c, float4 n, float4 t, float4 em, bool layer0) {
    uint flags = words.x;
    LayLayer layer_result = (LayLayer)0;
    precise float m = select(lay_bit(flags, 12u), t.r, 1.0);                           // F1529, F2373-2377
    precise float3 tint = float3(lay_byte(r88.x, 0u), lay_byte(r88.x, 1u), lay_byte(r88.x, 2u));   // F1228-1237
    precise float3 reference = float3(lay_byte(r88.y, 0u), lay_byte(r88.y, 1u), lay_byte(r88.y, 2u)); // F1534-1547
    precise float3 slope = float3(lay_half_lo(r88.z), lay_half_hi(r88.z), lay_half_lo(r88.w));     // F1565-1575
    if (lay_bit(flags, 7u)) {
        precise float s0 = (c.a * float(r86.x & 255u) + float((r86.x >> 8u) & 255u)) * 0.003921568393707275; // F1805-1812
        if (lay_bit(flags, 29u)) {
            // Remap (F1813-1871).
            precise float3 x = saturate((qcm_native_approx_sqrt(c.rgb) - reference) * slope + tint);
            layer_result.rgb = lerp(c.rgb, x * x, m);
            precise float alpha = (float(r88.x >> 24u) - float(r88.y >> 24u)) * 0.003921568859368563;
            layer_result.s = s0 + (saturate(s0 + alpha) - s0) * m;
        } else if (lay_bit(flags, 31u)) {
            // Nonlinear (F1873-1906).
            precise float3 q = ((float3)(0.5)) + (sqrt(tint) - ((float3)(0.5))) * m;
            precise float3 x = sqrt(c.rgb);
            precise float3 y = ((((float3)(1.0)) - 2.0 * q) * x + 2.0 * q) * x;
            layer_result.rgb = y * y;
            layer_result.s = s0;
        } else {
            // Basic (F1908-1922).
            layer_result.rgb = (((float3)(1.0)) + m * (tint * tint - ((float3)(1.0)))) * c.rgb;
            layer_result.s = s0;
        }
    } else {
        layer_result.rgb = ((float3)(1.0));
        layer_result.s = 0.035614367574453354;                                        // F2514
    }
    if (lay_bit(flags, 8u)) {
        // G, GA normal (F1961-2012); bytes 4..6 of r86 (+160).
        precise float g0 = (n.r * float(r86.y & 255u) + float((r86.y >> 8u) & 255u)) * 0.003921568393707275;
        precise float g = g0;
        if (lay_bit(flags, 30u)) {
            g = g0 + (saturate((g0 - lay_half_hi(r89.x)) * lay_half_lo(r89.x) + lay_half_lo(r89.y)) - g0) * m;
        }
        layer_result.g = g;
        precise float strength = float((r86.y >> 16u) & 255u) * 0.003921568393707275;
        if (layer0 && params.ps582_normal_frame == 1u) {
            // Same own byte-derived coefficient by default; editable material semantics.
            strength = params.l0_normal_strength;
        }
        precise float u = 2.0 * (0.5 + (n.g - 0.5) * strength) - 1.0;
        precise float v = 2.0 * (0.5 + (n.a - 0.5) * strength) - 1.0;
        precise float a = (u + v) * 0.5;
        precise float b = (u - v) * 0.5;
        precise float3 local = float3(a, b, 1.0 - abs(a) - abs(b));
        layer_result.xy = local.xy * rsqrt(dot(local, local));
        layer_result.o = n.b;
    } else {
        layer_result.g = 0.3499999940395355;                                          // F2014
        layer_result.xy = ((float2)(0.0));
        layer_result.o = 1.0;
    }
    if (lay_bit(flags, 9u)) {
        // Emissive (F1933-1960): emissive_sample × r87 w1 colour × cb30.x (runtime).
        precise float3 emissive_sample = em.rgb;
        if (lay_bit(flags, 20u)) { emissive_sample *= params.emissive_bit20_scale; }
        layer_result.e = emissive_sample * lay_packed3(r87.y) * params.emissive_scale;
    } else {
        layer_result.e = ((float3)(0.0));
    }
    return layer_result;
}

// Rational G blend of aux mode 1 (F2299-2317).
float lay_g_fit(float g, float p) {
    precise float a = g + p;
    precise float q = g * g + p * p;
    precise float num = -0.5378680229187012 - 0.2197120040655136 * g * p + 1.2011669874191284 * a - 0.6588339805603027 * q;
    precise float den = 1.0 - 0.9708290100097656 * g * p - 0.10325700044631958 * a + 0.2540990114212036 * q;
    return saturate(num / den);
}

// Composite of layer k > 0 over `prev` with weight w (F2123-2377).
LayLayer lay_layer_blend_all(LayLayer prev, LayLayer cur, uint flags, float w) {
    LayLayer layer_result = prev;
    precise float w7 = select(lay_bit(flags, 7u), w, 0.0);
    precise float w9 = select(lay_bit(flags, 9u), w, 0.0);
    uint mode = flags & 3u;
    if (mode == 0u) {
        layer_result.rgb = prev.rgb + w7 * (cur.rgb - prev.rgb);
        layer_result.s = prev.s + w7 * (cur.s - prev.s);
        layer_result.e = prev.e + w9 * (cur.e - prev.e);
    } else if (mode == 1u) {
        layer_result.rgb = (((float3)(1.0)) + w7 * (cur.rgb - ((float3)(1.0)))) * prev.rgb;
        layer_result.e = (((float3)(1.0)) + w9 * (params.emissive_blend_scale * cur.e - ((float3)(1.0)))) * prev.e;
    } else if (mode == 2u) {
        precise float3 q = ((float3)(0.5)) + (sqrt(cur.rgb) - ((float3)(0.5))) * w7;
        layer_result.rgb = ((((float3)(1.0)) - 2.0 * q) * prev.rgb + 2.0 * q) * prev.rgb;
    }
    bool normal_on = lay_bit(flags, 8u);
    precise float w25 = select(normal_on && lay_bit(flags, 25u), w, 0.0);
    precise float w26 = select(normal_on && lay_bit(flags, 26u), w, 0.0);
    precise float w27 = select(normal_on && lay_bit(flags, 27u), w, 0.0);
    uint aux = (flags >> 2u) & 3u;
    if (aux == 0u) {
        layer_result.xy = prev.xy + w25 * (cur.xy - prev.xy);
        layer_result.o = prev.o + w26 * (cur.o - prev.o);
        layer_result.g = prev.g + w27 * (cur.g - prev.g);
    } else if (aux == 1u) {
        layer_result.xy = prev.xy + w25 * cur.xy;
        layer_result.o = prev.o + (min(prev.o, cur.o) - prev.o) * w26;
        layer_result.g = prev.g + (lay_g_fit(cur.g, prev.g) - prev.g) * w27;
    } else if (aux == 2u) {
        layer_result.xy = prev.xy + w25 * cur.xy;
        layer_result.o = prev.o + (min(prev.o, cur.o) - prev.o) * w26;
        layer_result.g = prev.g + w27 * (cur.g - prev.g);
    }
    return layer_result;
}

bool lay_layer_active(uint4 words) {
    // exec bit13 (F1061-1066); flags and exec both 0 skip as well.
    return lay_bit(words.y, 13u) && (words.x | words.y) != 0u;
}

// Layer k > 0 weight (F1072-1093, F1095-1133, F1970-2020): COLOR channel
// sel = (flags >> 4) & 7 (4 = the layer index), times the gate's R at UV0,
// times the mask's R at the layer UV when flags bit10 (bit23 thresholds it).
float lay_layer_weight(Surface s, uint flags, uint k, float gate, float mask) {
    uint sel = (flags >> 4u) & 7u;
    if (sel == 4u) { sel = k; }
    precise float colour = 1.0;
    switch (sel) {
        case 0u: { colour = s.color.r;  break; }
        case 1u: { colour = s.color.g;  break; }
        case 2u: { colour = s.color.b;  break; }
        case 3u: { colour = s.color.a;  break; }
        default: { colour = 1.0;  break; }
    }
    precise float w = colour * gate;
    if (lay_bit(flags, 10u)) {
        w *= select(lay_bit(flags, 23u), select(mask > 0.501960813999176, 1.0, 0.0), mask);
    }
    return w;
}

// Flags-bit13 transmittance of one layer in Beer-Lambert mode
// (material-layered-transmission.md; db35d68c 2934-2969, 3034-3128):
//   thickness d = flags bit14 ? max(t[L+188].a · f16 lo11(L+40), 1/255) : 1/255
//   c = r87 @L+32 bytes 0..2 / 255,  v = flags bit13 ? t[L+184].rgb · c² : 0
//   T = max(exp2(e · log2 v), 0),  e = (record+44 bit22 ? d : 1) · f16 mid11(L+40)
float3 lay_transmittance(uint4 words, uint4 r87, uint c8w1, float4 tx, float4 side) {
    uint flags = words.x;
    precise float d = 0.003921568859368563;
    if ((flags & 0x7c000u) != 0u && lay_bit(flags, 14u)) {
        d = max(side.a * lay_packed3(r87.z).x, 0.003921568859368563);
    }
    if (!lay_bit(flags, 13u)) {
        return ((float3)(0.0));
    }
    precise float3 c = float3(lay_byte(r87.x, 0u), lay_byte(r87.x, 1u), lay_byte(r87.x, 2u));
    precise float3 v = tx.rgb * c * c;
    precise float e = select(lay_bit(c8w1, 22u), d, 1.0) * lay_packed3(r87.z).y;
    return select(v <= ((float3)(0.0)), ((float3)(0.0)), exp2(e * log2(max(v, ((float3)(1e-30))))));
}

// E2660 finite prefix only: actual current Pixel/UV and labelled authored runtime.
// All implicit material samples are obtained before this pure call or any failure.
qcm_ps582_e_Gate ps582_e_gate(uint3 tags) {
    return qcm_ps582_e_Gate_make(tags.x, tags.y, tags.z);
}
qcm_ps582_e_PairResult ps582_e_preview(Surface s, float3 sampled_rgb) {
    qcm_ps582_e_Profile profile = qcm_ps582_e_profile(qcm_ps582_e_ProfileInput_make(
        params.c8, params.l0_words.xy,
        params.l0_r87.y, params.l0_r87.z, params.ps582_e_material72,
        ps582_e_gate(params.ps582_e_profile_gate)));
    qcm_ps582_e_Selected selected = qcm_ps582_e_Selected_make(params.ps582_e_selected_words,
        params.ps582_e_selected_indices.x, params.ps582_e_selected_indices.y,
        params.ps582_e_selected_indices.z, ps582_e_gate(params.ps582_e_selected_gate));
    qcm_ps582_e_BoolResult class197 = qcm_ps582_e_class197(selected);
    qcm_ps582_e_Gate screen_gate = ps582_e_gate(params.ps582_e_screen_gate);
    qcm_ps582_e_Screen screen = qcm_ps582_e_screen(profile, selected,
        qcm_ps582_e_Vec2_make(s.fragment_position.xy, screen_gate),
        qcm_ps582_e_Scalar_make(params.ps582_e_camera9_x, screen_gate),
        qcm_ps582_e_Vec2_make(params.ps582_e_camera8_zw, screen_gate));
    qcm_ps582_e_Class600Plan plan = qcm_ps582_e_class600_plan(screen,
        qcm_ps582_e_Word_make(params.ps582_e_scene24_x, ps582_e_gate(params.ps582_e_scene24_gate)));
    // No global texture identity is guessed: value is a same-plan semantic cut.
    qcm_ps582_e_BoolResult class600 = qcm_ps582_e_class600(plan,
        qcm_ps582_e_Scalar_make(params.ps582_e_code81_r, ps582_e_gate(params.ps582_e_code81_gate)),
        qcm_ps582_e_Scalar_make(params.ps582_e_scene348_x, ps582_e_gate(params.ps582_e_scene348_gate)));
    qcm_ps582_e_RgbResult coefficient = qcm_ps582_e_coefficient(profile, selected, class197,
        qcm_ps582_e_Scalar_make(params.ps582_e_scene30_x, ps582_e_gate(params.ps582_e_scene30_gate)));
    // Asset readiness is separate from caller emissive_sample/UV/frequency qualification.
    uint asset_issues = qcm_ps582_e_gate(ps582_e_gate(params.ps582_e_asset_gate));
    qcm_ps582_e_Gate sample_gate = ps582_e_gate(params.ps582_e_sample_gate);
    if ((asset_issues != 0u)) { sample_gate.provided = 0u; }
    qcm_ps582_e_RgbResult local_e = qcm_ps582_e_local(profile, coefficient, class600,
        qcm_ps582_e_Vec3_make(sampled_rgb, sample_gate));
    qcm_ps582_e_RgbResult loop_e = qcm_ps582_e_loop_single(profile, local_e,
        qcm_ps582_e_Word_make(params.ps582_e_runtime_count, ps582_e_gate(params.ps582_e_count_gate)));
    qcm_ps582_e_PairResult overlay = qcm_ps582_e_overlay(profile, screen, loop_e,
        qcm_ps582_e_Vec3_make(params.ps582_e_postloop_rgb, ps582_e_gate(params.ps582_e_postloop_gate)),
        qcm_ps582_e_Word_make(params.ps582_e_scene20_x, ps582_e_gate(params.ps582_e_scene20_gate)),
        qcm_ps582_e_Vec4_make(params.ps582_e_processed_frame, ps582_e_gate(params.ps582_e_frame_gate)));
    qcm_ps582_e_PairResult finished = qcm_ps582_e_instance_finish(profile, selected, class197, overlay);
    finished.issues = finished.issues | asset_issues;
    return finished;
}

SurfaceLitAttributes e662_legacy_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    precise float2 uv0 = s.uv * params.l0_uv.xy + params.l0_uv.zw;
    LayLayer acc = LayLayer_make(((float3)(0.0)), 0.0, 0.0, ((float2)(0.0)), 0.0, ((float3)(0.0)));
    precise float4 layer0_emissive_sample = ((float4)(0.0));
    if (lay_layer_active(params.l0_words)) {
        precise float4 layer0_color_sample = sample_l0_color(uv0);
        precise float4 layer0_normal_sample = sample_l0_normal(uv0);
        precise float4 layer0_tint_sample = sample_l0_tint_mask(uv0);
        layer0_emissive_sample = sample_l0_emissive(uv0);
        acc = lay_layer_local(params.l0_words, params.l0_r86, params.l0_r87, params.l0_r88, params.l0_r89,
                              layer0_color_sample, layer0_normal_sample, layer0_tint_sample, layer0_emissive_sample, true);
    }
    precise float2 uv1 = s.uv * params.l1_uv.xy + params.l1_uv.zw;
    LayLayer l1 = lay_layer_local(params.l1_words, params.l1_r86, params.l1_r87, params.l1_r88, params.l1_r89,
        sample_l1_color(uv1), sample_l1_normal(uv1), sample_l1_tint_mask(uv1), ((float4)(0.0)), false);
    precise float w1 = lay_layer_weight(s, params.l1_words.x, 1u, sample_l1_gate(s.uv).r, sample_l1_mask(uv1).r);
    if (params.layer_count > 1.5 && lay_layer_active(params.l1_words) && w1 >= 0.003921568859368563) {
        acc = lay_layer_blend_all(acc, l1, params.l1_words.x, w1);
    }
    precise float2 uv2 = s.uv * params.l2_uv.xy + params.l2_uv.zw;
    LayLayer l2 = lay_layer_local(params.l2_words, params.l2_r86, params.l2_r87, params.l2_r88, params.l2_r89,
        sample_l2_color(uv2), sample_l2_normal(uv2), sample_l2_tint_mask(uv2), ((float4)(0.0)), false);
    precise float w2 = lay_layer_weight(s, params.l2_words.x, 2u, sample_l2_gate(s.uv).r, sample_l2_mask(uv2).r);
    if (params.layer_count > 2.5 && lay_layer_active(params.l2_words) && w2 >= 0.003921568859368563) {
        acc = lay_layer_blend_all(acc, l2, params.l2_words.x, w2);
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
    if (params.transmission_on != 0u && lay_bit(params.c8.y, 22u)) {
        precise float3 tr = lay_transmittance(params.l0_words, params.l0_r87, params.c8.y,
            sample_l0_transmission(uv0), sample_l0_side(uv0));
        precise float cov = params.coverage
            * lay_layer_weight(s, params.l0_words.x, 0u, sample_l0_gate(s.uv).r, sample_l0_weight_mask(uv0).r);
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
        qcm_ps582_e_PairResult own_e = ps582_e_preview(s, layer0_emissive_sample.rgb);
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


// Profile1: own e662 static layer, explicitly authored camo-miss and no-global
// runtime selection. Failure stays non-consumable until opacity derivatives.
// File validity is supplied by the owning provider. Each consumed image
// must be an actual resident Native view; frame/draw qualifications are separate.
bool e662_source_ready() {
    return engine_source_record_validated()
        && engine_e662_color_is_resident() && engine_e662_normal_is_resident()
        && ((params.l0_words.x & 507904u) == 0u || engine_e662_side_is_resident())
        && ((params.e662_prefix8.y & 6u) != 6u || engine_e662_mask_is_resident())
        && ((params.e662_prefix8.x & 536870912u) != 0u
            || (params.e662_prefix8.x & 1073741824u) == 0u
            || engine_e662_global_mask_is_resident());
}
SurfaceLitAttributes evaluate_material(Surface s) {
    if (params.e662_profile==0u) { return e662_legacy_material(s); }
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.material_valid=false;
    if (params.e662_profile!=2u) { return a; }
    // Sample child only. Ten original coarse inputs are produced before any
    // varying validation, implicit material call or unsupported selection return.
    // OBJECT_POSITION is the renderer unskinned model-position origin1 cut,
    // not RAW_NORMAL, native VS or the separately projected relative276.
    precise float3 object_dx = ddx_coarse(s.model_position);
    precise float3 object_dy = ddy_coarse(s.model_position);
    precise float2 uv_dy = ddy_coarse(s.center_uv);
    precise float2 uv_dx = ddx_coarse(s.center_uv);
    precise float2 derivative_min4937 = min(uv_dx,uv_dy);
    uint wet_uniform_issues = qcm_e662_authored(params.e662_wet_frame_gate)
        |qcm_e662_authored(params.e662_wet_scene_gate)|qcm_e662_authored(params.e662_wet_geometry_gate)
        |qcm_e662_authored(params.e662_wet_camera_gate)|qcm_e662_authored(params.e662_wet_sampler_gate)
        |qcm_e662_authored(params.e662_environment_gate);
    qcm_E662RelativePosition relative = qcm_e662_relative_position(s.fragment_position,params.e662_camera9_x,
        params.e662_camera8_zw,params.e662_scene134,params.e662_scene135,params.e662_scene136);
    bool class602 = false;
    uint early_issues = relative.issues;
    uint mode586 = params.e662_scene24_x&12u;
    bool low589 = (params.e662_scene24_x&3u)!=0u;
    if (mode586==4u && low589) {
        // Own t81 R at own screen246/248 LOD0, independent from field UV and height.
        // The authored array layer3 is a carrier adaptation, not original bound t81.
        if (relative.issues==0u) {
            precise float scene_class593 = engine_preparation_e662_environment.SampleLevel(engine_preparation_e662_nearest, float3(relative.screen246, float(3)), 0.0).r;
            precise float complement594 = 1.0-scene_class593;
            class602=complement594<params.e662_scene348_x;
            if (!qcm_e662_finite(scene_class593)||!qcm_e662_finite(complement594)
                ||!qcm_e662_finite(params.e662_scene348_x)) { early_issues|=qcm_e662_NONFINITE; }
        }
    } else { class602=(mode586!=4u)&&low589; }

    float noise_values[4] = {0.0, 0.0, 0.0, 0.0};
    uint noise_supply = select(engine_e662_noise_is_resident(), 0u, qcm_e662_MISSING);
    uint noise_issues = noise_supply;
    uint4 noise_view = engine_e662_noise_view_info();
    uint noise_width, noise_height, noise_layers, noise_levels;
    e662_noise_texture.GetDimensions(0u, noise_width, noise_height, noise_layers, noise_levels);
    uint2 noise_dimensions = uint2(noise_width, noise_height);
    bool noise_shape_valid = all(noise_view==uint4(128u, 128u, 64u, 1u))
        &&all(noise_dimensions==((uint2)(128u)));
    if (!noise_shape_valid) { noise_issues|=qcm_e662_DOMAIN; }
    // Original4 loop Loads, every iteration's actual coordinates and layer.
    // Invalid addresses are not read or passed as successful endpoints.
    for(uint noise_i = 0u;noise_i<4u;noise_i+=1u) {
        qcm_E662NoiseRequest request = qcm_e662_noise_request(params.e662_camera9_x*s.fragment_position.xy,
            noise_i,params.e662_scene39_z);
        noise_issues|=request.issues;
        if (request.issues==0u && noise_shape_valid && noise_supply==0u) {
            precise float value = load_e662_noise(request.pixel,int(request.layer),0).r;
            noise_values[noise_i]=value;
            if (!qcm_e662_finite(value)) { noise_issues|=qcm_e662_NONFINITE; }
        }
    }

    uint file_issues = select(e662_source_ready(), 0u, qcm_e662_MISSING);
    uint authored_issues = qcm_e662_authored(params.e662_runtime_gate)
        |qcm_e662_authored(params.e662_instance_gate)|qcm_e662_authored(params.e662_camo_gate)
        |qcm_e662_authored(params.e662_basis_gate)|qcm_e662_authored(params.e662_sampler_gate)
        |qcm_e662_authored(params.e662_descriptor_gate);
    // These parameters are draw-uniform qualifications, before any implicit emissive_sample.
    if (file_issues!=0u || authored_issues!=0u) { return a; }
    // The generated surface helper substitutes defaults when texturing is off.
    // Such a value is not an original sampled endpoint of this reference.
    if (frame.light_count.y==0u) { return a; }
    if (params.e662_camo_first.x==1u || params.e662_camo_first.y==2u) { return a; }
    uint view_issues = qcm_e662_view_prelude(frame.camera_exposure.xyz-s.world_position,
        select(s.front_facing, 1.0, -1.0)*s.raw_world_normal);
    // Original camo setup flags64 would emissive_sample its runtime pattern before the
    // membership miss test. That producer is explicitly unsupported here.
    if ((params.e662_camo_flags1004&64u)!=0u) { return a; }
    qcm_E662Plan plan = qcm_e662_prepare(params.l0_words,params.l0_r86,params.l0_r87,params.l0_r88,params.l0_r89,
        params.e662_r90,params.e662_r91,params.e662_r93,params.e662_r95,params.e662_scene30_x,
        params.e662_raw77,params.e662_raw77,params.e662_selected192.w,params.e662_overlay199);
    if (plan.computed!=1u || plan.issues!=0u) { return a; }
    qcm_E662UV uv = qcm_e662_uv(plan,s.center_uv,params.e662_time504_w,params.e662_t8_control192,params.e662_t8_index20);
    // Do not consume varying UV/domain errors before all selected implicit calls.
    // True UV expression storage is used; no zero-coordinate failure packet.
    precise float4 colour = sample_e662_color(uv.coordinate2571);
    precise float4 normal = sample_e662_normal(uv.coordinate2571);
    precise float3 side = ((float3)(0.0));
    if ((params.l0_words.x&507904u)!=0u) { side=sample_e662_side(uv.coordinate2571).rgb; }
    qcm_E662Surface local = qcm_e662_surface(plan,colour,normal,side);
    precise float prefix_mask = 0.0;
    if ((params.e662_prefix8.y&6u)==6u) { prefix_mask=sample_e662_mask(s.center_uv).r; }
    // World-space renderer basis is an explicit authored preview endpoint;
    // preserve raw lengths, handedness and face-sign, no Gram-Schmidt/fallback.
    precise float face = select(s.front_facing, 1.0, -1.0);
    precise float3 raw_b = cross(s.raw_world_normal,s.world_tangent.xyz)*s.world_tangent.w;
    precise float3 front_n = face*s.raw_world_normal;
    qcm_E662Post prefix = qcm_e662_post(local,params.e662_prefix8,params.e662_raw36,params.e662_raw77,
        params.e662_selected192,params.e662_class293,params.e662_overlay199,params.e662_overlay179180,
        params.e662_scene20_x,params.e662_scene23_x,params.e662_target574577,prefix_mask,
        s.world_tangent.xyz,raw_b,front_n,face);
    precise float global_mask = 0.0;
    if ((params.e662_prefix8.x&536870912u)==0u && (params.e662_prefix8.x&1073741824u)!=0u) {
        global_mask=sample_e662_global_mask(s.center_uv).r;
    }
    qcm_E662Post post = qcm_e662_finish(prefix,params.e662_prefix8,params.e662_selected166,
        params.e662_scene5_x,params.e662_scene248_z,global_mask);
    // Historical prepass opacity stays independent from colour-pass coverage.
    precise float opacity = sample_l0_opacity_mask(s.center_uv*params.l0_uv.xy+params.l0_uv.zw).r;
    a.opacity=opacity;
    bool valid = view_issues==0u && uv.issues==0u && local.computed==1u && local.issues==0u
        &&post.computed==1u &&post.issues==0u &&qcm_e662_finite(opacity);
    a.material_valid=valid;
    if (!valid) { return a; }
    a.albedo=post.colour3831;
    a.reflectance=post.s4731; a.smoothness=post.g4763;
    a.normal=post.normal3887; a.occlusion=post.occlusion4741; a.emissive=post.e3848;
    // Own coverage is transported independently; renderer preview is opaque.
    a.e662_own=true; a.e662_diffuse=post.diffuse4751; a.e662_f0=post.f04760;
    a.e662_mfp=local.mfp3263; a.e662_side=local.side3267;
    a.e662_aux=local.aux3262; a.e662_amount=local.amount3270;
    a.e662_threshold=local.threshold3266; a.e662_film=local.film3271;
    a.e662_visibility=post.visibility4734;
    a.e662_field=float2(post.field3757, post.field3758);
    a.e662_colour_coverage=post.coverage3767;
    // The pre-wet success is a strict same-call dependency, never a zero endpoint.
    qcm_E662WetMaterial continued = qcm_e662_mfp_material(post,local,params.e662_prefix8,class602,params.e662_scene24_x);
    continued.issues|=early_issues|wet_uniform_issues|noise_issues;
    if (!qcm_e662_finite3(object_dx)||!qcm_e662_finite3(object_dy)
        ||!qcm_e662_finite2(uv_dx)||!qcm_e662_finite2(uv_dy)||!qcm_e662_finite2(derivative_min4937)) {
        continued.issues|=qcm_e662_NONFINITE;
    }
    a.material_valid=false;
    if (continued.computed!=1u || continued.issues!=0u) { return a; }
    // Availability precedes consuming a missing zero carrier; no Dual fallback.
    if (!s.sample_index_available || !s.mesh_normal_available) { return a; }
    uint4 class_view = engine_preparation_e662_class_view_info();
    uint4 field_view = engine_preparation_e662_environment_view_info();
    if (class_view.z!=1u || class_view.w!=1u || field_view.z!=4u || field_view.w!=1u
        || any(class_view.xy==((uint2)(0u))) || any(field_view.xy==((uint2)(0u)))
        || any(class_view.xy!=engine_preparation_extent.grid.xy)
        || any(field_view.xy!=engine_preparation_extent.grid.xy)
        || engine_preparation_extent.grid.z!=4u || s.sample_index>=4u) { return a; }
    if (!qcm_e662_finite3(params.e662_environment_height)||!qcm_e662_finite3(params.e662_environment_scatter_base)
        ||!qcm_e662_finite3(params.e662_environment_scatter_dx)||!qcm_e662_finite3(params.e662_environment_scatter_dy)
        ||!qcm_e662_finite3(params.e662_environment_absorb_base)||!qcm_e662_finite3(params.e662_environment_absorb_dx)
        ||!qcm_e662_finite3(params.e662_environment_absorb_dy)||!qcm_e662_finite3(params.e662_environment_sceneclass)
        ||!qcm_e662_finite4(params.e662_environment_class_region)||params.e662_environment_class_code>7u) {
        return a;
    }
    qcm_E662WetFrame field = (qcm_E662WetFrame)0;
    field.packed_hb4919=64504u;
    uint flag581 = select(params.e662_camera5_x!=0.0, 64u, 0u);
    uint flag582 = flag581|256u;
    uint flag583 = select(params.e662_irradz_x<=-0.0, flag582, flag581);
    field.flags4836=select(class602, 1u, 0u)|flag583;
    if (!qcm_e662_finite(params.e662_camera5_x)||!qcm_e662_finite(params.e662_irradz_x)) { return a; }
    if ((params.e662_frame_word94&229376u)!=0u) {
        precise float2 scaled4815 = params.e662_camera9_x*s.fragment_position.xy;
        if (!qcm_e662_finite2(scaled4815)) { return a; }
        // Exact original fptoui domain, not a saturating cast or clamp.
        if (any(scaled4815<((float2)(0.0)))||any(scaled4815>=((float2)(4294967296.0)))) { return a; }
        uint2 xy4817 = ((uint2)(scaled4815))>>((uint2)(1u));
        if (any(xy4817>=class_view.xy)) { return a; }
        precise float sample4820 = engine_preparation_e662_class.Load(((int2)(xy4817)), int(s.sample_index)).r;
        precise float scaled4821 = sample4820*255.0;
        if (!qcm_e662_finite(sample4820)||!qcm_e662_finite(scaled4821)) { return a; }
        if (scaled4821<0.0 || scaled4821>=4294967296.0) { return a; }
        uint code4822 = uint(scaled4821);
        field.class4838=code4822&7u;
        uint shifted4824 = field.class4838<<2u;
        uint or4825 = shifted4824|field.flags4836;
        uint selected4830 = select(((code4822&5u)==1u)||(field.class4838==5u), 2u, 0u);
        field.flags4836=or4825|selected4830;
        field.coverage4917=select((code4822&3u)==1u, 1.0, 0.0);
    }
    // Independent field mask; it can execute even when the MS class is inactive.
    if ((params.e662_frame_word94&237632u)!=0u) {
        precise float2 position4845 = params.e662_camera6_first+relative.position276.xy;
        precise float2 scaled4849 = position4845*params.e662_scene484.z;
        precise float2 coordinate4853 = scaled4849+params.e662_scene484.xy;
        precise float2 subtract4854 = coordinate4853-((float2)(0.5));
        precise float2 absolute4857 = abs(subtract4854);
        if (!qcm_e662_finite2(position4845)||!qcm_e662_finite2(scaled4849)
            ||!qcm_e662_finite2(coordinate4853)||!qcm_e662_finite2(subtract4854)
            ||!qcm_e662_finite3(params.e662_scene484)) { return a; }
        bool inside4863 = all(absolute4857<((float2)(0.5)))&&(field.class4838!=4u);
        if (inside4863) {
            precise float2 coordinate4865 = clamp(coordinate4853,((float2)(0.0)),((float2)(1.0)));
            // Own t67 array heightR, layer0, LOD0. Only R is consumed.
            precise float height4868 = engine_preparation_e662_environment.SampleLevel(engine_preparation_e662_nearest, float3(coordinate4865, float(0)), 0.0).r;
            if (!qcm_e662_finite(height4868)) { return a; }
            if (height4868>0.0) {
                // Preserve t68 scatter then t69 absorb ordering; distinct requests
                // even equal UV/LOD or equal producer parameters.
                precise float3 scatter4880 = engine_preparation_e662_environment.SampleLevel(engine_preparation_e662_nearest, float3(coordinate4865, float(1)), 0.0).rgb;
                precise float3 absorb4884 = engine_preparation_e662_environment.SampleLevel(engine_preparation_e662_nearest, float3(coordinate4865, float(2)), 0.0).rgb;
                field=qcm_e662_field_pack(field,relative.position276,height4868,
                    scatter4880,absorb4884,params.e662_scene473_zw,params.e662_scene196_z);
            } else {
                // Original outside/height<=0 phi4903 true gives factor1; class3 forces1.
                field.coverage4917=select(field.class4838==3u, 1.0, field.coverage4917);
                field.computed=1u;
            }
        } else {
            field.coverage4917=select(field.class4838==3u, 1.0, field.coverage4917);
            field.computed=1u;
        }
    } else { field.computed=1u; }
    field.position4924=params.e662_camera6_second+relative.position276;
    if (!qcm_e662_finite3(field.position4924)||!qcm_e662_finite3(params.e662_camera6_second)) { field.issues|=qcm_e662_NONFINITE; field.computed=0u; }
    // Ten coarse values above were actually computed before any failure. This
    // sentinel test never skips the preceding field/MS/relative/derivative graph.
    if (params.e662_selected167!=65535u) { return a; }
    precise float length666 = dot(relative.position276,relative.position276);
    if (!qcm_e662_finite(length666)||length666<=0.0) { return a; }
    precise float inv667 = rsqrt(length666);
    precise float3 unit668 = inv667*relative.position276;
    precise float3 negative669 = -unit668;
    precise float3 object281 = face*s.mesh_normal;
    qcm_E662WetMaterial wet = qcm_e662_wet_no_weather(continued,post,field,negative669,object281,
        params.e662_prefix8,params.e662_raw83,params.e662_camera6_third,
        params.e662_scene624,params.e662_scene649_x,params.e662_scene619_x);
    if (wet.computed!=1u || wet.issues!=0u) { return a; }
    a.e662_diffuse=wet.diffuse; a.e662_f0=wet.f0; a.normal=wet.normal;
    a.smoothness=wet.smoothness; a.e662_mfp=wet.mfp; a.e662_visibility=wet.visibility;
    a.e662_aux=wet.aux; a.e662_amount=wet.amount; a.e662_threshold=wet.threshold;
    a.e662_film=wet.film; a.e662_wet_coverage=wet.coverage;
    a.e662_frame_words=uint3(field.packed_rg4918, field.packed_hb4919, field.flags4836);
    a.e662_noise=float4(noise_values[0], noise_values[1], noise_values[2], noise_values[3]);
    a.material_valid=true;
    return a;
}

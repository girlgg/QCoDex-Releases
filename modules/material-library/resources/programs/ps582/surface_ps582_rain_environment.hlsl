float2 lay_half2(uint word) { return float2(f16tof32(word & 65535u), f16tof32(word >> 16u)); }
// Shared layered preview formulas use current file layer operands.
// Shared local math does not make different native shader contracts interchangeable.
// Supported branches and runtime cuts are explicit; complete native frame execution remains unverified.

struct LayLayer {
    float3 rgb;
    float s;
    float g;
    float2 xy;
    // t72 Occlusion;.b (F2017, consumed by lighting F5277 / F5424).
    float o;
    float3 e;
};
LayLayer LayLayer_make(float3 rgb, float s, float g, float2 xy, float o, float3 e) { LayLayer result_struct = {rgb, s, g, xy, o, e}; return result_struct; }

float lay_byte(uint word, uint index) {
    return float((word >> (8u * index)) & 255u) / 255.0;
}

float lay_half_lo(uint word) {
    return lay_half2(word).x;
}

float lay_half_hi(uint word) {
    return lay_half2(word).y;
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
LayLayer lay_layer_local(uint4 words, uint4 r86, uint4 r87, uint4 r88, uint4 r89,
                   float4 c, float4 n, float4 t, float4 em, bool layer0) {
    uint flags = words.x;
    LayLayer result_local = (LayLayer)0;
    precise float m = select(lay_bit(flags, 12u), t.r, 1.0);                           // F1529, F2373-2377
    precise float3 tint = float3(lay_byte(r88.x, 0u), lay_byte(r88.x, 1u), lay_byte(r88.x, 2u));   // F1228-1237
    precise float3 reference = float3(lay_byte(r88.y, 0u), lay_byte(r88.y, 1u), lay_byte(r88.y, 2u)); // F1534-1547
    precise float3 slope = float3(lay_half_lo(r88.z), lay_half_hi(r88.z), lay_half_lo(r88.w));     // F1565-1575
    if (lay_bit(flags, 7u)) {
        precise float s0 = (c.a * float(r86.x & 255u) + float((r86.x >> 8u) & 255u)) * 0.003921568393707275; // F1805-1812
        if (lay_bit(flags, 29u)) {
            // Remap (F1813-1871).
            precise float3 x = saturate((qcm_native_approx_sqrt(c.rgb) - reference) * slope + tint);
            result_local.rgb = lerp(c.rgb, x * x, m);
            precise float alpha = (float(r88.x >> 24u) - float(r88.y >> 24u)) * 0.003921568859368563;
            result_local.s = s0 + (saturate(s0 + alpha) - s0) * m;
        } else if (lay_bit(flags, 31u)) {
            // Nonlinear (F1873-1906).
            precise float3 q = ((float3)(0.5)) + (sqrt(tint) - ((float3)(0.5))) * m;
            precise float3 x = sqrt(c.rgb);
            precise float3 y = ((((float3)(1.0)) - 2.0 * q) * x + 2.0 * q) * x;
            result_local.rgb = y * y;
            result_local.s = s0;
        } else {
            // Basic (F1908-1922).
            result_local.rgb = (((float3)(1.0)) + m * (tint * tint - ((float3)(1.0)))) * c.rgb;
            result_local.s = s0;
        }
    } else {
        result_local.rgb = ((float3)(1.0));
        result_local.s = 0.035614367574453354;                                        // F2514
    }
    if (lay_bit(flags, 8u)) {
        // G, GA normal (F1961-2012); bytes 4..6 of r86 (+160).
        precise float g0 = (n.r * float(r86.y & 255u) + float((r86.y >> 8u) & 255u)) * 0.003921568393707275;
        precise float g = g0;
        if (lay_bit(flags, 30u)) {
            g = g0 + (saturate((g0 - lay_half_hi(r89.x)) * lay_half_lo(r89.x) + lay_half_lo(r89.y)) - g0) * m;
        }
        result_local.g = g;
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
        result_local.xy = local.xy * rsqrt(dot(local, local));
        result_local.o = n.b;
    } else {
        result_local.g = 0.3499999940395355;                                          // F2014
        result_local.xy = ((float2)(0.0));
        result_local.o = 1.0;
    }
    if (lay_bit(flags, 9u)) {
        // Emissive (F1933-1960): sample × r87 w1 colour × cb30.x (runtime).
        precise float3 emission_sample = em.rgb;
        if (lay_bit(flags, 20u)) { emission_sample *= params.emissive_bit20_scale; }
        result_local.e = emission_sample * lay_packed3(r87.y) * params.emissive_scale;
    } else {
        result_local.e = ((float3)(0.0));
    }
    return result_local;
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
    LayLayer result_local = prev;
    precise float w7 = select(lay_bit(flags, 7u), w, 0.0);
    precise float w9 = select(lay_bit(flags, 9u), w, 0.0);
    uint mode = flags & 3u;
    if (mode == 0u) {
        result_local.rgb = prev.rgb + w7 * (cur.rgb - prev.rgb);
        result_local.s = prev.s + w7 * (cur.s - prev.s);
        result_local.e = prev.e + w9 * (cur.e - prev.e);
    } else if (mode == 1u) {
        result_local.rgb = (((float3)(1.0)) + w7 * (cur.rgb - ((float3)(1.0)))) * prev.rgb;
        result_local.e = (((float3)(1.0)) + w9 * (params.emissive_blend_scale * cur.e - ((float3)(1.0)))) * prev.e;
    } else if (mode == 2u) {
        precise float3 q = ((float3)(0.5)) + (sqrt(cur.rgb) - ((float3)(0.5))) * w7;
        result_local.rgb = ((((float3)(1.0)) - 2.0 * q) * prev.rgb + 2.0 * q) * prev.rgb;
    }
    bool normal_on = lay_bit(flags, 8u);
    precise float w25 = select(normal_on && lay_bit(flags, 25u), w, 0.0);
    precise float w26 = select(normal_on && lay_bit(flags, 26u), w, 0.0);
    precise float w27 = select(normal_on && lay_bit(flags, 27u), w, 0.0);
    uint aux = (flags >> 2u) & 3u;
    if (aux == 0u) {
        result_local.xy = prev.xy + w25 * (cur.xy - prev.xy);
        result_local.o = prev.o + w26 * (cur.o - prev.o);
        result_local.g = prev.g + w27 * (cur.g - prev.g);
    } else if (aux == 1u) {
        result_local.xy = prev.xy + w25 * cur.xy;
        result_local.o = prev.o + (min(prev.o, cur.o) - prev.o) * w26;
        result_local.g = prev.g + (lay_g_fit(cur.g, prev.g) - prev.g) * w27;
    } else if (aux == 2u) {
        result_local.xy = prev.xy + w25 * cur.xy;
        result_local.o = prev.o + (min(prev.o, cur.o) - prev.o) * w26;
        result_local.g = prev.g + w27 * (cur.g - prev.g);
    }
    return result_local;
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
    if (sel == 4u) sel = k;
    precise float colour = 1.0;
    switch (sel) {
    case 0u: colour = s.color.r; break;
    case 1u: colour = s.color.g; break;
    case 2u: colour = s.color.b; break;
    case 3u: colour = s.color.a; break;
    default: colour = 1.0; break;
    }
    precise float w = colour * gate;
    if (lay_bit(flags, 10u)) w *= select(lay_bit(flags, 23u), select(mask > 0.501960813999176, 1.0, 0.0), mask);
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
// Source-record validation and actual residence do not qualify frame inputs.
qcm_ps582_e_Gate ps582_source_gate(bool ready) {
    uint valid = select(ready, 1u, 0u);return qcm_ps582_e_Gate_make(valid,valid,2u);
}
qcm_ps582_e_Gate ps582_e_gate(uint3 tags) {
    return qcm_ps582_e_Gate_make(tags.x, tags.y, tags.z);
}
qcm_ps582_e_PairResult ps582_e_preview(Surface s, float3 sampled_rgb) {
    qcm_ps582_e_Profile profile = qcm_ps582_e_profile(qcm_ps582_e_ProfileInput_make(
        params.c8, params.l0_words.xy,
        params.l0_r87.y, params.l0_r87.z, params.ps582_e_material72,
        ps582_source_gate(engine_source_record_validated())));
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
    // Asset readiness is separate from caller sample/UV/frequency qualification.
    uint asset_issues = qcm_ps582_e_gate(ps582_source_gate(engine_l0_emissive_is_resident()));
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

SurfaceLitAttributes ps582_wc_legacy_evaluate(Surface s) {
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

// Own finite PS582 caller. Every editable gate is a labelled origin1 semantic
// preview input; locked provider gates establish only their recorded CPU facts.
bool ps582_source_assets_ready() {
    return engine_l0_color_is_resident() && engine_ps582_normal_native_is_resident()
        && engine_l0_emissive_is_resident() && engine_l0_side_is_resident();
}
bool ps582_weather_assets_ready() {
    return engine_ps582_rain_noise_is_resident() && engine_ps582_rain_droplets_is_resident()
        && engine_ps582_rain_rivulets_is_resident();
}
qcm_ps582_e_Gate ps582_wc_gate(uint3 t) {
    return qcm_ps582_e_Gate_make(t.x,t.y,t.z);
}
qcm_ps582_e_Gate ps582_wc_derived(bool ok) {
    return qcm_ps582_e_Gate_make(select(ok, 1u, 0u),select(ok, 1u, 0u),2u);
}
qcm_ps582_e_ProfileInput ps582_wc_profile_input() {
    return qcm_ps582_e_ProfileInput_make(
        params.c8, params.l0_words.xy,
        params.l0_r87.y,params.l0_r87.z,params.ps582_e_material72,
        ps582_source_gate(engine_source_record_validated()));
}
qcm_ps582_ws_Carry ps582_wc_carry_input(qcm_ps582_wc_Carry c) {
    return qcm_ps582_ws_Carry_make(c.mfp2829,c.s2832,c.g2834,c.ao2835,c.values2836,
        c.scalar2839,c.scene2840,c.scalar2841,c.weight2842,
        ps582_wc_derived(c.computed==1u && c.issues==0u));
}
qcm_ps582_ws_Record ps582_wc_record_input() {
    return qcm_ps582_ws_Record_make(params.ps582_w_record_words.x,
        params.ps582_w_record_desc.x,params.ps582_w_record_desc.y,params.ps582_w_record_desc.z,
        params.ps582_w_record_words.y,params.ps582_w_record_words.z,
        params.ps582_w_axis48,params.ps582_w_matrix112,params.ps582_w_tint160,
        params.ps582_w_basis176,params.ps582_w_basis192,params.ps582_w_colour208,
        params.ps582_w_colour224,params.ps582_w_scalar240,params.ps582_w_mfp252,
        ps582_wc_gate(params.ps582_w_record_gate));
}
// Narrow authored descriptor-to-role mapping. Tokens are source-semantic U32,
// never CPU image ordinals. CPU independently verifies each bound own asset.
qcm_ps582_e_Gate ps582_wc_sample_gate(uint descriptor, uint role) {
    qcm_ps582_e_Gate gate = ps582_wc_gate(params.ps582_w_sampler_gate);
    if ((qcm_ps582_e_gate(ps582_source_gate(ps582_source_assets_ready()))!=0u
        || qcm_ps582_e_gate(ps582_wc_gate(params.ps582_w_descriptor_gate))!=0u
        || descriptor!=params.ps582_w_role_descriptors[role])) {
        gate.provided=0u;
    }
    return gate;
}

qcm_ps582_pw_SourceCuts ps582_pw_inputs(Surface s) {
    qcm_ps582_e_Gate pipeline_gate = ps582_wc_gate(params.ps582_pw_pipeline_gate);
    qcm_ps582_e_Gate t24_gate = ps582_wc_gate(params.ps582_pw_t24_gate);
    qcm_ps582_e_Gate camera_gate = ps582_wc_gate(params.ps582_pw_camera_basis_gate);
    qcm_ps582_e_Gate geometry_gate = ps582_wc_gate(params.ps582_pw_geometry_gate);
    qcm_ps582_e_Gate class_gate = ps582_wc_gate(params.ps582_pw_class_gate);
    return qcm_ps582_pw_SourceCuts_make(
        qcm_ps582_e_Word_make(params.ps582_pw_pipeline_words.x,pipeline_gate),
        qcm_ps582_e_Word_make(params.ps582_pw_pipeline_words.y,pipeline_gate),
        qcm_ps582_e_Word_make(params.ps582_pw_t24_snapshot.x,t24_gate),
        params.ps582_pw_t24_snapshot.yz,t24_gate,
        qcm_ps582_e_Vec2_make(params.ps582_pw_camera8_zw,camera_gate),
        qcm_ps582_e_Vec3_make(params.ps582_pw_scene134,camera_gate),
        qcm_ps582_e_Vec3_make(params.ps582_pw_scene135,camera_gate),
        qcm_ps582_e_Vec3_make(params.ps582_pw_scene136,camera_gate),
        qcm_ps582_e_Scalar_make(s.fragment_position.w,geometry_gate),
        qcm_ps582_frame_Words2_make(params.ps582_pw_reload3576_xy,
            ps582_wc_gate(params.ps582_pw_reload3576_gate)),
        qcm_ps582_e_Word_make(params.ps582_pw_scene24_x3607,
            ps582_wc_gate(params.ps582_pw_scene24_gate)),
        qcm_ps582_e_Scalar_make(params.ps582_pw_irradz_x83,class_gate),
        qcm_ps582_e_Scalar_make(params.ps582_pw_camera5_x577,class_gate),
        qcm_ps582_e_Word_make(params.ps582_pw_frame_word3623,
            ps582_wc_gate(params.ps582_pw_t94_gate)),
        qcm_ps582_e_Word_make(params.ps582_pw_sample106,
            ps582_wc_gate(params.ps582_pw_sample_gate)),
        qcm_ps582_e_Vec2_make(params.ps582_pw_camera6_xy3655,
            ps582_wc_gate(params.ps582_pw_field_gate)),
        qcm_ps582_e_Vec3_make(params.ps582_pw_camera6_xyz3733,
            ps582_wc_gate(params.ps582_pw_camera6_late_gate)),
        qcm_ps582_e_Vec3_make(params.ps582_pw_scene484_xyz,
            ps582_wc_gate(params.ps582_pw_field_gate)),
        qcm_ps582_e_Vec3_make(s.mesh_normal,geometry_gate),
        qcm_ps582_e_Scalar_make(select(s.front_facing, 1.0, -1.0),geometry_gate),
        qcm_ps582_e_Vec3_make(s.model_position,geometry_gate),
        ps582_wc_gate(params.ps582_pw_scope_gate));
}

// Resource dimensions come from the actual views, independently of authored metadata.
uint2 ps582rc_noise_dimensions() {
    uint width, height, layers, levels;
    ps582_rain_noise_texture.GetDimensions(0u, width, height, layers, levels);
    return uint2(width, height);
}
uint2 ps582rc_class_dimensions() {
    uint width, height, samples;
    engine_preparation_environment_class.GetDimensions(width, height, samples);
    return uint2(width, height);
}
uint ps582rc_class_samples() {
    uint width, height, samples;
    engine_preparation_environment_class.GetDimensions(width, height, samples);
    return samples;
}
uint2 ps582rc_height_dimensions() {
    uint width, height, layers, levels;
    engine_preparation_environment_height.GetDimensions(0u, width, height, layers, levels);
    return uint2(width, height);
}
uint2 ps582rc_scatter_dimensions() {
    uint width, height, levels;
    engine_preparation_environment_scatter.GetDimensions(0u, width, height, levels);
    return uint2(width, height);
}
uint2 ps582rc_absorb_dimensions() {
    uint width, height, levels;
    engine_preparation_environment_absorb.GetDimensions(0u, width, height, levels);
    return uint2(width, height);
}
struct ps582rc_Noise { uint issues; uint computed; float4 values; };
ps582rc_Noise ps582rc_noise(qcm_ps582_e_Screen screen);
qcm_ps582_pw_Result ps582rc_evaluate(qcm_ps582_pw_Upstream u, qcm_ps582_pw_SourceCuts x,
    qcm_ps582_frame_Quad quad, ps582rc_Noise noise, qcm_ps582_w_Normal world_n,
    qcm_ps582_e_Vec4 object_tangent);

SurfaceLitAttributes ps582_wc_evaluate(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.material_valid=false;
    // Original NORMAL90..92 is an explicit current-world/center preview cut,
    // NOT N5416, a normal-map sample, mesh_normal, or a recovered native VS.
    // Only the uniform opt-in surrounds these six coarse components. The
    // helper may return failure, but every caller invocation still reaches
    // the derivatives before ANY varying entry return or implicit sample.
    qcm_ps582_post_NormalResult filter_normal = (qcm_ps582_post_NormalResult)0;
    precise float3 filter_dx = ((float3)(0.0));
    precise float3 filter_dy = ((float3)(0.0));
    if ((params.ps582_fg_enable==1u)) {
        qcm_ps582_e_Gate filter_quad_gate = ps582_wc_gate(params.ps582_fg_quad_gate);
        precise float face_sign = select(s.front_facing, 1.0, -1.0);
        precise float3 original_204_206 = float3(s.raw_world_normal.x*face_sign, s.raw_world_normal.y*face_sign, s.raw_world_normal.z*face_sign);
        filter_normal=qcm_ps582_post_original_normal(
            qcm_ps582_e_Vec3_make(original_204_206,filter_quad_gate),filter_quad_gate);
        filter_dx=ddx_coarse(filter_normal.normalized_6113);
        filter_dy=ddy_coarse(filter_normal.normalized_6113);
        // A failed zero packet supplies NO source derivative qualification.
        // Full contributing/helper quad finite/positive-norm validity is an
        // independent authored domain obligation, never inferred per lane.
    }
    // Explicit current-preview coarse geometry, evaluated before any varying
    // rejection. These are not native original VS/quad restoration.
    precise float3 coarse_dx = ddx_coarse(s.model_position);
    precise float3 coarse_dy = ddy_coarse(s.model_position);
    // The additional four original TEXCOORD derivative components are only for
    // the uniform opt-in path, still before every varying return/sample failure.
    precise float2 post_uv_dy = ((float2)(0.0));
    precise float2 post_uv_dx = ((float2)(0.0));
    if ((params.ps582_pw_enable==1u)) {
        post_uv_dy=ddy_coarse(s.uv);
        post_uv_dx=ddx_coarse(s.uv);
    }
    // The generated sample helpers return their slot default when this uniform
    // switch is off. Residency alone does not qualify that default as a Native sample.
    // All ten required coarse components above have already been evaluated.
    if ((frame.light_count.y==0u)) { return a; }
    qcm_ps582_e_ProfileInput profile_input = ps582_wc_profile_input();
    qcm_ps582_e_Profile profile = qcm_ps582_e_profile(profile_input);
    qcm_ps582_e_Gate raw_gate = ps582_source_gate(engine_source_record_validated());
    qcm_ps582_e_Gate runtime_gate = ps582_wc_gate(params.ps582_w_runtime_gate);
    qcm_ps582_e_Word runtime = qcm_ps582_e_Word_make(params.ps582_e_runtime_count,runtime_gate);
    qcm_ps582_e_Word first_layer = qcm_ps582_e_Word_make(params.ps582_w_layer703,runtime_gate);
    qcm_ps582_uv_Raw uv_raw = qcm_ps582_uv_raw(profile_input,qcm_ps582_uv_RawInput_make(
        params.l0_words.z,params.l0_words.w,params.l0_r86.x,params.l0_r88.w,
        params.l0_r89.y,params.l0_r89.z,params.l0_r89.w,
        params.ps582_w_r91.x,params.ps582_w_r95.x,raw_gate),runtime,first_layer);
    qcm_ps582_e_Gate scope_gate = ps582_wc_gate(params.ps582_w_scope_gate);
    qcm_ps582_uv_Offsets offsets = qcm_ps582_uv_offsets(uv_raw,
        qcm_ps582_e_Word_make(params.ps582_w_scope_words.x,scope_gate),
        qcm_ps582_e_Word_make(params.ps582_w_scope_words.y,scope_gate));
    qcm_ps582_uv_Result uv = qcm_ps582_uv_produce(uv_raw,offsets,
        qcm_ps582_e_Vec2_make(s.uv,ps582_wc_gate(params.ps582_w_uv_gate)),
        qcm_ps582_e_Scalar_make(params.ps582_w_scene504_w,ps582_wc_gate(params.ps582_w_time_gate)));
    // No varying return before the four implicit samples. A failed UV uses a
    // safe coordinate solely for non-consumed sampling; all issues remain.
    precise float2 sample_uv = select(uv.computed==1u && uv.issues==0u, uv.uv1385_1386, ((float2)(0.0)));
    qcm_ps582_e_Selected selected = qcm_ps582_e_Selected_make(params.ps582_e_selected_words,
        params.ps582_e_selected_indices.x,params.ps582_e_selected_indices.y,
        params.ps582_e_selected_indices.z,ps582_wc_gate(params.ps582_e_selected_gate));
    qcm_ps582_e_BoolResult class197 = qcm_ps582_e_class197(selected);
    qcm_ps582_e_Gate screen_gate = ps582_wc_gate(params.ps582_e_screen_gate);
    qcm_ps582_e_Screen screen = qcm_ps582_e_screen(profile,selected,
        qcm_ps582_e_Vec2_make(s.fragment_position.xy,screen_gate),
        qcm_ps582_e_Scalar_make(params.ps582_e_camera9_x,screen_gate),
        qcm_ps582_e_Vec2_make(params.ps582_e_camera8_zw,screen_gate));
    qcm_ps582_e_Class600Plan class_plan = qcm_ps582_e_class600_plan(screen,qcm_ps582_e_Word_make(params.ps582_e_scene24_x,
        ps582_wc_gate(params.ps582_e_scene24_gate)));
    qcm_ps582_e_BoolResult class600 = qcm_ps582_e_class600(class_plan,
        qcm_ps582_e_Scalar_make(params.ps582_e_code81_r,ps582_wc_gate(params.ps582_e_code81_gate)),
        qcm_ps582_e_Scalar_make(params.ps582_e_scene348_x,ps582_wc_gate(params.ps582_e_scene348_gate)));
    ps582rc_Noise rain_noise = ps582rc_noise(screen);
    precise float4 colour_sample = sample_l0_color(sample_uv);
    precise float4 emission_sample = sample_l0_emissive(sample_uv);
    precise float4 normal_sample = sample_ps582_normal_native(sample_uv);
    precise float4 medium_sample = sample_l0_side(sample_uv);
    qcm_ps582_e_Gate upstream_gate = ps582_wc_gate(params.ps582_w_upstream_gate);
    qcm_ps582_e_Gate geometry_gate = ps582_wc_gate(params.ps582_w_geometry_gate);
    uint i = uv.issues | qcm_ps582_e_gate(upstream_gate) | qcm_ps582_e_gate(geometry_gate)
        | qcm_ps582_e_gate(ps582_source_gate(ps582_source_assets_ready()));
    if ((uv.computed!=1u)) { i=i|qcm_ps582_e_UPSTREAM; }
    i=i|rain_noise.issues;
    if ((rain_noise.computed!=1u)) { i=i|qcm_ps582_e_UPSTREAM; }
    if ((i!=0u)) { return a; }
    qcm_ps582_ic_Raw raw = qcm_ps582_ic_raw(profile_input,qcm_ps582_ic_RawInput_make(params.l0_words,
        params.l0_r86,params.l0_r87,params.l0_r88,params.l0_r89,
        params.ps582_w_r90,params.ps582_w_r93,raw_gate));
    qcm_ps582_e_Gate refs_gate = ps582_wc_gate(params.ps582_w_descriptor_gate);
    qcm_ps582_e_Gate uv_gate = ps582_wc_derived(uv.computed==1u && uv.issues==0u);
    qcm_ps582_e_Vec2 source_uv = qcm_ps582_e_Vec2_make(uv.uv1385_1386,uv_gate);
    // The four table reloads are explicit independent semantic snapshots.
    qcm_ps582_ic_DescriptorPlan plan_c = qcm_ps582_ic_descriptor_plan(300u,9u,
        qcm_ps582_e_Word_make(params.ps582_w_source_refs.x,refs_gate),params.ps582_w_scene510_c,refs_gate,source_uv);
    qcm_ps582_ic_DescriptorPlan plan_e = qcm_ps582_ic_descriptor_plan(308u,9u,
        qcm_ps582_e_Word_make(params.ps582_w_source_refs.z,refs_gate),params.ps582_w_scene510_e,refs_gate,source_uv);
    qcm_ps582_ic_DescriptorPlan plan_n = qcm_ps582_ic_descriptor_plan(304u,9u,
        qcm_ps582_e_Word_make(params.ps582_w_source_refs.y,refs_gate),params.ps582_w_scene510_n,refs_gate,source_uv);
    qcm_ps582_ic_DescriptorPlan plan_m = qcm_ps582_ic_descriptor_plan(328u,11u,
        qcm_ps582_e_Word_make(params.ps582_w_source_refs.w,refs_gate),params.ps582_w_scene510_m,refs_gate,source_uv);
    qcm_ps582_ic_Colour c = qcm_ps582_ic_colour(raw,plan_c,qcm_ps582_ic_Sample_make(colour_sample,300u,9u,
        plan_c.descriptor,sample_uv,ps582_wc_sample_gate(plan_c.descriptor,0u)));
    qcm_ps582_e_Scalar scene30 = qcm_ps582_e_Scalar_make(params.ps582_e_scene30_x,ps582_wc_gate(params.ps582_e_scene30_gate));
    qcm_ps582_e_RgbResult coefficient = qcm_ps582_e_coefficient(profile,selected,class197,scene30);
    qcm_ps582_e_Gate e_gate = ps582_wc_sample_gate(plan_e.descriptor,2u);
    if ((plan_e.computed!=1u || plan_e.issues!=0u)) { e_gate.provided=0u; }
    qcm_ps582_e_RgbResult local_e = qcm_ps582_e_local(profile,coefficient,class600,qcm_ps582_e_Vec3_make(emission_sample.rgb,e_gate));
    qcm_ps582_ic_Normal n = qcm_ps582_ic_normal(raw,plan_n,qcm_ps582_ic_Sample_make(normal_sample,304u,9u,
        plan_n.descriptor,sample_uv,ps582_wc_sample_gate(plan_n.descriptor,1u)),local_e);
    qcm_ps582_ic_Medium m = qcm_ps582_ic_medium(raw,c,n,plan_m,qcm_ps582_ic_Sample_make(medium_sample,328u,11u,
        plan_m.descriptor,sample_uv,ps582_wc_sample_gate(plan_m.descriptor,3u)));
    qcm_ps582_ic_Carry initial_carry = qcm_ps582_ic_first_slot(c,n,m,local_e,runtime,
        qcm_ps582_e_Word_make(params.ps582_w_reload2087,runtime_gate),upstream_gate);
    qcm_ps582_e_Gate frame_gate = ps582_wc_gate(params.ps582_w_frame_gate);
    qcm_ps582_ic_FrameInput frame_input = qcm_ps582_ic_FrameInput_make(
        qcm_ps582_e_Word_make(params.ps582_w_frame_x2437,frame_gate),
        qcm_ps582_e_Word_make(params.ps582_w_frame_y2469,frame_gate),
        qcm_ps582_e_Word_make(params.ps582_w_frame_y2504,frame_gate),
        qcm_ps582_e_Word_make(params.ps582_w_frame_z2550,frame_gate),
        qcm_ps582_e_Word_make(params.ps582_w_frame_x2572,frame_gate),
        params.ps582_w_frame56_words,frame_gate,
        qcm_ps582_e_Scalar_make(params.ps582_w_scene23_first,frame_gate),
        qcm_ps582_e_Scalar_make(params.ps582_w_scene23_second,frame_gate),
        qcm_ps582_e_Scalar_make(params.ps582_w_selected177,frame_gate),
        qcm_ps582_e_Scalar_make(params.ps582_w_selected178,frame_gate));
    qcm_ps582_ic_FramePlan frame_plan = qcm_ps582_ic_frame_plan(frame_input);
    if ((frame_plan.computed!=1u || frame_plan.issues!=0u
        || frame_plan.need104!=0u || frame_plan.need108!=0u || frame_plan.need112!=0u)) { return a; }
    // These failure packets are never consumed in the explicitly selected original
    // inactive-sample branches; no successful zero sample is fabricated.
    qcm_ps582_ic_DescriptorPlan absent_plan = (qcm_ps582_ic_DescriptorPlan)0;
    qcm_ps582_ic_Sample absent_sample = (qcm_ps582_ic_Sample)0;
    qcm_ps582_ic_Frame frame_finish = qcm_ps582_ic_frame_finish(initial_carry,frame_input,
        absent_plan,absent_sample,absent_plan,absent_sample,absent_plan,absent_sample);
    qcm_ps582_e_RgbResult loop_e = qcm_ps582_e_loop_single(profile,local_e,runtime);
    qcm_ps582_e_PairResult overlay = qcm_ps582_e_overlay(profile,screen,loop_e,
        qcm_ps582_e_Vec3_make(initial_carry.colour2411,ps582_wc_derived(initial_carry.computed==1u && initial_carry.issues==0u)),
        qcm_ps582_e_Word_make(params.ps582_e_scene20_x,ps582_wc_gate(params.ps582_e_scene20_gate)),
        qcm_ps582_e_Vec4_make(params.ps582_e_processed_frame,ps582_wc_gate(params.ps582_e_frame_gate)));
    qcm_ps582_e_PairResult instance = qcm_ps582_e_instance_finish(profile,selected,class197,overlay);
    qcm_ps582_w_Profile wp = qcm_ps582_w_profile(profile_input);
    qcm_ps582_w_Normal world_n = qcm_ps582_w_normal(wp,qcm_ps582_e_Vec2_make(initial_carry.xy2409,
        ps582_wc_derived(initial_carry.computed==1u && initial_carry.issues==0u)),
        qcm_ps582_e_Vec3_make(s.raw_world_normal,geometry_gate),
        qcm_ps582_e_Vec4_make(s.world_tangent,geometry_gate),
        qcm_ps582_e_Word_make(select(s.front_facing, 1u, 0u),geometry_gate));
    qcm_ps582_w_Selection selection = qcm_ps582_w_selection(wp,qcm_ps582_e_Word_make(params.ps582_w_selected154,
        ps582_wc_gate(params.ps582_w_selection_gate)),qcm_ps582_e_Word_make(params.ps582_e_selected_indices.z,
        ps582_wc_gate(params.ps582_e_selected_gate)));
    qcm_ps582_w_Eligibility eligibility = qcm_ps582_w_eligibility(wp,selection,world_n,
        qcm_ps582_e_Scalar_make(params.ps582_w_camera5_x,ps582_wc_gate(params.ps582_w_selection_gate)),
        qcm_ps582_e_Word_make(params.ps582_w_scene248_z,ps582_wc_gate(params.ps582_w_selection_gate)));
    qcm_ps582_e_Scalar coverage = qcm_ps582_e_Scalar_make(initial_carry.coverage2424,
        ps582_wc_derived(initial_carry.computed==1u && initial_carry.issues==0u));
    qcm_ps582_w_State initial = qcm_ps582_w_initial(wp,instance,world_n,runtime,coverage);
    qcm_ps582_wc_Carry carry0 = qcm_ps582_wc_initial_carry(initial_carry,frame_finish);
    qcm_ps582_w_State state = initial;
    qcm_ps582_wc_Carry carry = carry0;
    qcm_ps582_e_Word completion = (qcm_ps582_e_Word)0;
    if ((eligibility.computed!=1u || eligibility.issues!=0u || initial.computed!=1u
        || initial.issues!=0u || carry0.computed!=1u || carry0.issues!=0u)) { return a; }
    if ((eligibility.enabled==1u)) {
        qcm_ps582_w_Position position = qcm_ps582_w_position(eligibility,
            qcm_ps582_w_PositionInput_make(s.model_position,coarse_dx,coarse_dy,geometry_gate));
        qcm_ps582_e_Gate list_gate = ps582_wc_gate(params.ps582_w_list_gate);
        qcm_ps582_w_GridPlan grid = qcm_ps582_w_grid(eligibility,position,qcm_ps582_w_GridInput_make(
            params.ps582_w_grid_scale,params.ps582_w_grid_offset,params.ps582_w_grid_count,
            params.ps582_w_grid_base,list_gate));
        if ((grid.computed!=1u || grid.issues!=0u
            || grid.grid_record_address2765!=params.ps582_w_grid_address
            || (grid.needs_t21==1u && grid.byte_address2811!=params.ps582_w_head_address))) { return a; }
        qcm_ps582_w_Link start = qcm_ps582_w_start(grid,qcm_ps582_e_Word_make(params.ps582_w_head_word,list_gate));
        if ((start.computed!=1u || start.issues!=0u)) { return a; }
        if ((start.node!=0u)) {
            if ((start.node_address2844!=params.ps582_w_link_address)) { return a; }
            qcm_ps582_w_Link link = qcm_ps582_w_link(start,qcm_ps582_e_Word_make(params.ps582_w_link_word,list_gate));
            // Declared complete one-node domain, never truncate a longer source list.
            if ((link.computed!=1u || link.issues!=0u || link.next2848!=0u
                || link.record_index2847!=params.ps582_w_record_index)) { return a; }
            qcm_ps582_ws_Record record = ps582_wc_record_input();
            qcm_ps582_e_Gate scene_gate = ps582_wc_gate(params.ps582_w_wet_scene_gate);
            qcm_ps582_w_RecordGeometry geometry = qcm_ps582_w_record_geometry(eligibility,position,world_n,
                qcm_ps582_w_RecordGeometryInput_make(params.ps582_w_rows0,params.ps582_w_rows16,
                    params.ps582_w_rows32,record.axis48,record.flags60,record.gate),
                qcm_ps582_e_Vec2_make(params.ps582_w_scene246.xz,scene_gate));
            if ((geometry.computed!=1u || geometry.issues!=0u)) { return a; }
            qcm_ps582_w_Weight weight = (qcm_ps582_w_Weight)0;
            qcm_ps582_ws_Result surface = (qcm_ps582_ws_Result)0;
            qcm_ps582_w_ProcessedPrefix prefix = (qcm_ps582_w_ProcessedPrefix)0;
            qcm_ps582_e_RgbResult target_e = (qcm_ps582_e_RgbResult)0;
            if ((geometry.accepted3006==1u)) {
                // Unsupported palette needs actual t62 data; it is not made neutral.
                if (((record.flags60 & 33554432u)!=0u)) { return a; }
                qcm_ps582_w_UvInput uv_input = qcm_ps582_w_UvInput_make(params.ps582_w_matrix80,params.ps582_w_offset96,
                    record.matrix112,params.ps582_w_offset128,record.gate);
                qcm_ps582_w_UvLeaf first = qcm_ps582_w_uv_first(geometry,uv_input);
                if ((first.computed!=1u || first.issues!=0u)) { return a; }
                // Explicit authored role: both mask descriptors select own R78.
                qcm_ps582_e_Gate record_sampler = ps582_wc_gate(params.ps582_w_record_sampler_gate);
                if ((qcm_ps582_e_gate(record_sampler)!=0u
                    || qcm_ps582_e_gate(ps582_wc_gate(params.ps582_w_record_roles_gate))!=0u
                    || !all(params.ps582_w_mask_descriptors==params.ps582_w_mask_role_descriptors))) { return a; }
                precise float mask3024 = sample_l0_side_grad(first.uv,first.dx,first.dy).r;
                qcm_ps582_w_FirstMask first_mask = qcm_ps582_w_first_mask(first,
                    qcm_ps582_e_Vec2_make(params.ps582_w_mask104,record.gate),
                    qcm_ps582_e_Scalar_make(mask3024,record_sampler));
                qcm_ps582_w_UvLeaf second = qcm_ps582_w_uv_second(geometry,uv_input,first_mask);
                if ((second.computed!=1u || second.issues!=0u)) { return a; }
                precise float mask3047 = sample_l0_side_grad(second.uv,second.dx,second.dy).r;
                qcm_ps582_w_Uvs uvs = qcm_ps582_w_uvs(first,second);
                qcm_ps582_e_Scalar absent_palette = (qcm_ps582_e_Scalar)0;
                weight=qcm_ps582_w_weight(geometry,uvs,qcm_ps582_w_WeightInput_make(
                    params.ps582_w_shape136,params.ps582_w_edge144,params.ps582_w_branch156,
                    record.packed204,record.gate),first_mask,qcm_ps582_e_Scalar_make(mask3047,record_sampler),
                    absent_palette,qcm_ps582_e_Scalar_make(params.ps582_w_scene246.y,scene_gate),
                    qcm_ps582_e_Scalar_make(params.ps582_w_scene244_x,scene_gate));
                if ((weight.computed!=1u || weight.issues!=0u)) { return a; }
                if ((weight.updates3108==1u)) {
                    qcm_ps582_ws_Plan plan = qcm_ps582_ws_sample_plan(wp,weight,uvs,record);
                    if ((plan.computed!=1u || plan.issues!=0u
                        || !all(params.ps582_w_record_desc.xyz==params.ps582_w_record_role_desc.xyz))) { return a; }
                    // Original ordered colour s9 / normal s9 / extra s11 Grad samples.
                    precise float4 colour3110 = sample_l0_color_grad(plan.uv,plan.dx,plan.dy);
                    qcm_ps582_ws_Colour cdecode = qcm_ps582_ws_colour_predecode(plan,record,qcm_ps582_ws_Sample_make(
                        colour3110,plan.descriptor_colour,9u,plan.uv,plan.dx,plan.dy,record_sampler));
                    precise float4 normal3130 = sample_ps582_normal_native_grad(plan.uv,plan.dx,plan.dy);
                    qcm_ps582_ws_Normal ndecode = qcm_ps582_ws_normal_predecode(plan,record,cdecode,qcm_ps582_ws_Sample_make(
                        normal3130,plan.descriptor_normal,9u,plan.uv,plan.dx,plan.dy,record_sampler));
                    precise float4 extra = sample_l0_side_grad(plan.uv,plan.dx,plan.dy);
                    surface=qcm_ps582_ws_record_surface(plan,weight,record,state,
                        ps582_wc_carry_input(carry),cdecode,ndecode,qcm_ps582_ws_Sample_make(extra,
                            plan.descriptor_extra,11u,plan.uv,plan.dx,plan.dy,record_sampler),
                        qcm_ps582_e_Word_make(params.ps582_w_surface_t42x,
                            ps582_wc_gate(params.ps582_w_surface_frame_gate)),
                        qcm_ps582_e_Vec2_make(params.ps582_w_scene27,
                            ps582_wc_gate(params.ps582_w_surface_frame_gate)),
                        qcm_ps582_e_Scalar_make(params.ps582_w_scene23_surface,
                            ps582_wc_gate(params.ps582_w_surface_frame_gate)));
                    prefix=qcm_ps582_ws_processed_prefix(surface);
                    qcm_ps582_w_EmissionPlan emission_plan = qcm_ps582_w_emission_plan(weight,uvs,
                        qcm_ps582_e_Word_make(params.ps582_w_record_desc.w,record.gate),
                        qcm_ps582_e_Word_make(params.ps582_w_descriptor260,record.gate),
                        qcm_ps582_e_Scalar_make(params.ps582_w_row268,record.gate));
                    if ((emission_plan.computed!=1u || emission_plan.issues!=0u
                        || emission_plan.lut3406!=0u)) { return a; }
                    qcm_ps582_e_Scalar driver = (qcm_ps582_e_Scalar)0;
                    qcm_ps582_w_EmissionSamplePlan emission_sample_plan = qcm_ps582_w_emission_sample_plan(emission_plan,driver);
                    qcm_ps582_e_Vec3 record_e = (qcm_ps582_e_Vec3)0;
                    if ((emission_sample_plan.enabled==1u)) {
                        if ((emission_sample_plan.descriptor!=params.ps582_w_record_role_desc.w)) { return a; }
                        record_e=qcm_ps582_e_Vec3_make(sample_l0_emissive_grad(emission_sample_plan.uv,
                            emission_sample_plan.dx,emission_sample_plan.dy).rgb,record_sampler);
                    }
                    qcm_ps582_w_Palette palette = (qcm_ps582_w_Palette)0;
                    target_e=qcm_ps582_w_emission_target(weight,emission_sample_plan,prefix,record_e,
                        qcm_ps582_e_Scalar_make(params.ps582_w_scale264,record.gate),
                        qcm_ps582_e_Scalar_make(params.ps582_w_scene4_x,scene_gate),palette,scene30);
                }
            }
            // Both rejection paths preserve every field; accepted surface phi already
            // happened in196. Do not call186 surface_phi a second time.
            state=qcm_ps582_w_record_apply(state,geometry,weight,prefix,target_e);
            carry=qcm_ps582_wc_record_carry(carry,geometry,weight,surface);
            qcm_ps582_w_Link next = qcm_ps582_w_next(link);
            if ((next.computed!=1u || next.issues!=0u || next.node!=0u)) { return a; }
        }
        completion=qcm_ps582_e_Word_make(1u,ps582_wc_derived(start.computed==1u && start.issues==0u
            && state.computed==1u && state.issues==0u && carry.computed==1u && carry.issues==0u));
    }
    qcm_ps582_w_Finish finished = qcm_ps582_w_finish(eligibility,initial,state,completion,coverage);
    qcm_ps582_wc_Final final_fields = qcm_ps582_wc_final(eligibility,finished,carry0,carry);
    qcm_ps582_wc_Response response = qcm_ps582_wc_response(final_fields);
    if ((response.computed!=1u || response.issues!=0u || final_fields.computed!=1u || final_fields.issues!=0u)) { return a; }
    qcm_ps582_pw_Result post = (qcm_ps582_pw_Result)0;
    if ((params.ps582_pw_enable==1u)) {
        // Missing Dual carrier is rejected BEFORE its zero normal can be consumed.
        // Pixel mesh_normal is center-interpolated mesh input, not native frame499.
        if ((!s.mesh_normal_available)) { return a; }
        qcm_ps582_e_Gate post_scope = ps582_wc_gate(params.ps582_pw_scope_gate);
        qcm_ps582_e_Gate post_geometry = ps582_wc_gate(params.ps582_pw_geometry_gate);
        qcm_ps582_frame_Quad post_quad = qcm_ps582_frame_Quad_make(
            qcm_ps582_e_Vec3_make(coarse_dx,post_geometry),
            qcm_ps582_e_Vec3_make(coarse_dy,post_geometry),
            qcm_ps582_e_Vec2_make(post_uv_dy,post_geometry),
            qcm_ps582_e_Vec2_make(post_uv_dx,post_geometry),post_geometry);
        if ((!s.sample_index_available || !s.mesh_tangent_available)) { return a; }
        qcm_ps582_pw_SourceCuts rain_cuts = ps582_pw_inputs(s);
        // Actual builtin SampleIndex plus independent authored semantic qualification.
        rain_cuts.sample106=qcm_ps582_e_Word_make(s.sample_index,ps582_wc_gate(params.ps582_pw_sample_gate));
        post=ps582rc_evaluate(qcm_ps582_pw_Upstream_make(profile,screen,class600,
            initial_carry,frame_finish,final_fields,response,post_scope),
            rain_cuts,post_quad,rain_noise,world_n,
            qcm_ps582_e_Vec4_make(s.mesh_tangent,post_geometry));
        if ((post.computed!=1u || post.issues!=0u)) { return a; }
        // Existing preview debug/Lit normal consumers execute normalize(N5416).
        // N5416 is the successful 3531 normal in the current preview world convention;
        // it is NEVER replaced by mesh/object normal4854.
        precise float post_norm2 = dot(post.material.normal_5416,post.material.normal_5416);
        if ((!qcm_ps582_e_finite(post_norm2) || post_norm2<=0.0)) { return a; }
    } else if ((params.ps582_pw_enable!=0u)) { return a; }
    precise float filtered_g = 0.0;
    bool filtered_g_available = false;
    if ((params.ps582_fg_enable==1u)) {
        qcm_ps582_e_Gate filter_quad_gate = ps582_wc_gate(params.ps582_fg_quad_gate);
        qcm_ps582_e_Gate filter_camera_gate = ps582_wc_gate(params.ps582_fg_camera_gate);
        // These two new runtime/geometry cuts admit authored origin1 only.
        // The general leaf accepts documented origin2 elsewhere; it must not
        // be borrowed as native or CPU-derived quad/camera qualification here.
        if ((filter_quad_gate.origin!=1u || filter_camera_gate.origin!=1u)) { return a; }
        qcm_ps582_post_ScalarResult filter_roughness = qcm_ps582_post_roughness_square(post.material);
        qcm_ps582_post_FilterResult filter_result = qcm_ps582_post_filter_g(filter_roughness,filter_normal,
            qcm_ps582_e_Scalar_make(params.ps582_fg_camera9_z,filter_camera_gate),
            qcm_ps582_e_Vec3_make(filter_dx,filter_quad_gate),
            qcm_ps582_e_Vec3_make(filter_dy,filter_quad_gate),filter_quad_gate);
        if ((filter_result.computed!=1u || filter_result.issues!=0u)) { return a; }
        // Independent preview-consumer domain, NOT an original G restriction.
        // No SAT, floor, upper cap, epsilon, or substitute source result.
        precise float preview_roughness = 1.0-filter_result.g_6152;
        if ((!qcm_ps582_e_finite(preview_roughness) || preview_roughness<=0.0)) { return a; }
        filtered_g=filter_result.g_6152;
        filtered_g_available=true;
    }
    // Explicit preview-opacity endpoint; no claim to recovered own prepass masks.
    qcm_ps582_e_Gate opacity_gate = ps582_wc_gate(params.ps582_w_opacity_gate);
    if ((qcm_ps582_e_gate(opacity_gate)!=0u || !qcm_ps582_e_finite(params.ps582_w_preview_opacity))) { return a; }
    a.albedo=final_fields.colour3534; a.reflectance=final_fields.s3543;
    a.smoothness=response.g3575; a.normal=final_fields.normal3531;
    a.occlusion=final_fields.ao3546; a.emissive=final_fields.emission3537;
    a.opacity=params.ps582_w_preview_opacity; a.coverage=final_fields.coverage3544;
    a.own_cd=response.cd3563; a.own_f0=response.f0_3572; a.own_response=true;
    // Complete non-display transportation, never a substitute for pending Side/lighting.
    a.own_mfp=final_fields.mfp3540; a.own_g_raw=final_fields.g3545;
    a.own_carry_rgb=final_fields.values3547;
    a.own_carry_scalars=float4(final_fields.scalar3550, final_fields.scalar3551, final_fields.scalar3552, final_fields.scene3553);
    if ((params.ps582_pw_enable==1u)) {
        a.own_cd=post.material.cd_5413; a.own_f0=post.material.f0_5410;
        a.smoothness=post.material.g_5419; a.normal=post.material.normal_5416;
        a.occlusion=post.material.scalar_5420;
        // Side is independent: retain original MFP3540 and the original E3537 once.
        a.own_side=post.material.side_4839;
        a.own_carry_rgb=float3(post.material.scalar_5421, post.material.scalar_5422, post.material.scalar_5423);
    }
    a.own_filtered_g=filtered_g;
    a.own_filtered_g_available=filtered_g_available;
    a.material_valid=true; return a;
}
SurfaceLitAttributes evaluate_material(Surface s) {
    // Entirely uniform domain selection. Profile0 uses the unchanged Pixel source.
    if ((params.ps582_rain_environment_profile!=1u || params.ps582_w_enable!=1u
        || params.ps582_pw_enable!=1u || params.ps582_fg_enable>1u)) {
        SurfaceLitAttributes invalid = surface_lit_defaults(s); invalid.material_valid=false; return invalid;
    }
    return ps582_wc_evaluate(s);
}

// Private own PS582 authored-environment rain reference composition.
// requires: qcm_ps582_post_wet_caller, qcm_ps582_rain, qcm_ps582_rain_log
// Strict reference Log-zero / restricted normative Legacy half domains.
// Original fast/native execution and later lighting/RT are not recovered.


// Original F945..974 four TextureLoads, not a freely authored Random629.
ps582rc_Noise ps582rc_noise(qcm_ps582_e_Screen screen) {
    ps582rc_Noise r = (ps582rc_Noise)0;
    r.issues=screen.issues | qcm_ps582_pw_authored(ps582_wc_gate(params.ps582_rain_noise_gate))
        | qcm_ps582_e_gate(ps582_source_gate(ps582_weather_assets_ready()))
        | qcm_ps582_e_gate(ps582_source_gate(engine_source_record_validated()));
    if ((screen.computed!=1u)) { r.issues=r.issues|qcm_ps582_e_UPSTREAM; }
    if ((r.issues!=0u)) { return r; }
    uint2 dim = ps582rc_noise_dimensions();
    if ((any(dim!=((uint2)(128u))) || engine_ps582_rain_noise_view_info().z!=64u)) {
        r.issues=qcm_ps582_e_UNQUALIFIED; return r;
    }
    precise float2 xy = screen.scaled_xy;
    precise float time = params.ps582_rain_scene39_z;
    if ((!qcm_ps582_e_finite2(xy) || !qcm_ps582_e_finite(time))) {
        r.issues=qcm_ps582_e_NONFINITE; return r;
    }
    if ((any(xy<((float2)(-2147483648.0))) || any(xy>=((float2)(2147483648.0))))) {
        r.issues=qcm_ps582_e_DOMAIN; return r;
    }
    // Four original ordered noise loads, statically spelled for FXC.
    {
        uint k = 0u;
        precise float2 origin = ((float2)(((int2)(xy)))); // %604..607 each iteration, signed truncation then I2F.
        precise float fk = float(k);
        precise float sx = fk*asfloat(0x42c13faau);
        precise float sy = fk*asfloat(0x4291e10eu);
        precise float px = sx+origin.x;
        precise float py = sy+origin.y;
        precise float rx = px%128.0;
        precise float ry = py%128.0;
        if ((!qcm_ps582_e_finite2(float2(sx, sy)) || !qcm_ps582_e_finite2(float2(px, py))
            || !qcm_ps582_e_finite2(float2(rx, ry)))) { r.issues=qcm_ps582_e_NONFINITE; return r; }
        // Reject unavailable coordinates; never clamp negative remainder to a valid texel.
        if ((rx<0.0 || ry<0.0 || rx>=128.0 || ry>=128.0)) { r.issues=qcm_ps582_e_DOMAIN; return r; }
        int2 texel = ((int2)(float2(rx, ry)));
        // Preserve source617..620 inside every original iteration, after XY conversion.
        precise float layer_remainder = time%64.0;
        if ((!qcm_ps582_e_finite(layer_remainder))) { r.issues=qcm_ps582_e_NONFINITE; return r; }
        if ((layer_remainder<0.0 || layer_remainder>=4294967296.0)) {
            r.issues=qcm_ps582_e_DOMAIN; return r;
        }
        uint layer = uint(layer_remainder);
        if ((layer>=64u)) { r.issues=qcm_ps582_e_DOMAIN; return r; }
        precise float sampled = load_ps582_rain_noise(texel,int(layer),0).r;
        if ((!qcm_ps582_e_finite(sampled))) { r.issues=qcm_ps582_e_NONFINITE; return r; }
        r.values[k]=sampled;
    }
    {
        uint k = 1u;
        precise float2 origin = ((float2)(((int2)(xy)))); // %604..607 each iteration, signed truncation then I2F.
        precise float fk = float(k);
        precise float sx = fk*asfloat(0x42c13faau);
        precise float sy = fk*asfloat(0x4291e10eu);
        precise float px = sx+origin.x;
        precise float py = sy+origin.y;
        precise float rx = px%128.0;
        precise float ry = py%128.0;
        if ((!qcm_ps582_e_finite2(float2(sx, sy)) || !qcm_ps582_e_finite2(float2(px, py))
            || !qcm_ps582_e_finite2(float2(rx, ry)))) { r.issues=qcm_ps582_e_NONFINITE; return r; }
        // Reject unavailable coordinates; never clamp negative remainder to a valid texel.
        if ((rx<0.0 || ry<0.0 || rx>=128.0 || ry>=128.0)) { r.issues=qcm_ps582_e_DOMAIN; return r; }
        int2 texel = ((int2)(float2(rx, ry)));
        // Preserve source617..620 inside every original iteration, after XY conversion.
        precise float layer_remainder = time%64.0;
        if ((!qcm_ps582_e_finite(layer_remainder))) { r.issues=qcm_ps582_e_NONFINITE; return r; }
        if ((layer_remainder<0.0 || layer_remainder>=4294967296.0)) {
            r.issues=qcm_ps582_e_DOMAIN; return r;
        }
        uint layer = uint(layer_remainder);
        if ((layer>=64u)) { r.issues=qcm_ps582_e_DOMAIN; return r; }
        precise float sampled = load_ps582_rain_noise(texel,int(layer),0).r;
        if ((!qcm_ps582_e_finite(sampled))) { r.issues=qcm_ps582_e_NONFINITE; return r; }
        r.values[k]=sampled;
    }
    {
        uint k = 2u;
        precise float2 origin = ((float2)(((int2)(xy)))); // %604..607 each iteration, signed truncation then I2F.
        precise float fk = float(k);
        precise float sx = fk*asfloat(0x42c13faau);
        precise float sy = fk*asfloat(0x4291e10eu);
        precise float px = sx+origin.x;
        precise float py = sy+origin.y;
        precise float rx = px%128.0;
        precise float ry = py%128.0;
        if ((!qcm_ps582_e_finite2(float2(sx, sy)) || !qcm_ps582_e_finite2(float2(px, py))
            || !qcm_ps582_e_finite2(float2(rx, ry)))) { r.issues=qcm_ps582_e_NONFINITE; return r; }
        // Reject unavailable coordinates; never clamp negative remainder to a valid texel.
        if ((rx<0.0 || ry<0.0 || rx>=128.0 || ry>=128.0)) { r.issues=qcm_ps582_e_DOMAIN; return r; }
        int2 texel = ((int2)(float2(rx, ry)));
        // Preserve source617..620 inside every original iteration, after XY conversion.
        precise float layer_remainder = time%64.0;
        if ((!qcm_ps582_e_finite(layer_remainder))) { r.issues=qcm_ps582_e_NONFINITE; return r; }
        if ((layer_remainder<0.0 || layer_remainder>=4294967296.0)) {
            r.issues=qcm_ps582_e_DOMAIN; return r;
        }
        uint layer = uint(layer_remainder);
        if ((layer>=64u)) { r.issues=qcm_ps582_e_DOMAIN; return r; }
        precise float sampled = load_ps582_rain_noise(texel,int(layer),0).r;
        if ((!qcm_ps582_e_finite(sampled))) { r.issues=qcm_ps582_e_NONFINITE; return r; }
        r.values[k]=sampled;
    }
    {
        uint k = 3u;
        precise float2 origin = ((float2)(((int2)(xy)))); // %604..607 each iteration, signed truncation then I2F.
        precise float fk = float(k);
        precise float sx = fk*asfloat(0x42c13faau);
        precise float sy = fk*asfloat(0x4291e10eu);
        precise float px = sx+origin.x;
        precise float py = sy+origin.y;
        precise float rx = px%128.0;
        precise float ry = py%128.0;
        if ((!qcm_ps582_e_finite2(float2(sx, sy)) || !qcm_ps582_e_finite2(float2(px, py))
            || !qcm_ps582_e_finite2(float2(rx, ry)))) { r.issues=qcm_ps582_e_NONFINITE; return r; }
        // Reject unavailable coordinates; never clamp negative remainder to a valid texel.
        if ((rx<0.0 || ry<0.0 || rx>=128.0 || ry>=128.0)) { r.issues=qcm_ps582_e_DOMAIN; return r; }
        int2 texel = ((int2)(float2(rx, ry)));
        // Preserve source617..620 inside every original iteration, after XY conversion.
        precise float layer_remainder = time%64.0;
        if ((!qcm_ps582_e_finite(layer_remainder))) { r.issues=qcm_ps582_e_NONFINITE; return r; }
        if ((layer_remainder<0.0 || layer_remainder>=4294967296.0)) {
            r.issues=qcm_ps582_e_DOMAIN; return r;
        }
        uint layer = uint(layer_remainder);
        if ((layer>=64u)) { r.issues=qcm_ps582_e_DOMAIN; return r; }
        precise float sampled = load_ps582_rain_noise(texel,int(layer),0).r;
        if ((!qcm_ps582_e_finite(sampled))) { r.issues=qcm_ps582_e_NONFINITE; return r; }
        r.values[k]=sampled;
    }
    r.computed=1u; return r;
}

uint ps582rc_environment_issues() {
    uint i = qcm_ps582_pw_authored(ps582_wc_gate(params.ps582_rain_environment_gate))
        |qcm_ps582_pw_authored(ps582_wc_gate(params.ps582_rain_field_gate));
    if ((params.ps582_rain_environment_profile!=1u || params.ps582_rain_class_code>7u)) {
        i=i|qcm_ps582_e_DOMAIN;
    }
    precise float4 region = params.ps582_rain_class_region;
    if ((!qcm_ps582_e_finite4(region))) { return i|qcm_ps582_e_NONFINITE; }
    if ((any(region.xy<((float2)(0.0))) || any(region.zw>((float2)(1.0)))
        || any(region.xy>region.zw))) { i=i|qcm_ps582_e_DOMAIN; }
    precise float3 hp = params.ps582_rain_height_profile;
    precise float3 sb = params.ps582_rain_scatter_base;
    precise float3 sx = params.ps582_rain_scatter_dx;
    precise float3 sy = params.ps582_rain_scatter_dy;
    precise float3 ab = params.ps582_rain_absorb_base;
    precise float3 ax = params.ps582_rain_absorb_dx;
    precise float3 ay = params.ps582_rain_absorb_dy;
    if ((!qcm_ps582_e_finite3(hp) || !qcm_ps582_e_finite3(sb) || !qcm_ps582_e_finite3(sx)
        || !qcm_ps582_e_finite3(sy) || !qcm_ps582_e_finite3(ab)
        || !qcm_ps582_e_finite3(ax) || !qcm_ps582_e_finite3(ay))) { return i|qcm_ps582_e_NONFINITE; }
    // Independent authored producer domain: finite absolute bound for all texel centers.
    // duv is in [-.5,.5]; this is a sufficient overflow restriction, not a source clamp.
    precise float height_bound = (abs(hp.x)+abs(hp.y)*0.5)+abs(hp.z)*0.5;
    precise float3 scatter_bound = (abs(sb)+abs(sx)*0.5)+abs(sy)*0.5;
    precise float3 absorb_bound = (abs(ab)+abs(ax)*0.5)+abs(ay)*0.5;
    if ((!qcm_ps582_e_finite(height_bound) || !qcm_ps582_e_finite3(scatter_bound)
        || !qcm_ps582_e_finite3(absorb_bound))) { i=i|qcm_ps582_e_NONFINITE; }
    if ((engine_preparation_extent.grid.z!=4u)) { i=i|qcm_ps582_e_UNQUALIFIED; }
    return i;
}

qcm_ps582_pw_Result ps582rc_evaluate(qcm_ps582_pw_Upstream u, qcm_ps582_pw_SourceCuts x,
    qcm_ps582_frame_Quad quad, ps582rc_Noise noise,
    qcm_ps582_w_Normal world_n, qcm_ps582_e_Vec4 object_tangent) {
    qcm_ps582_pw_Result r = (qcm_ps582_pw_Result)0;
    r.issues=ps582rc_environment_issues();
    if ((r.issues!=0u)) { return r; }
    qcm_ps582_pw_Begin b = qcm_ps582_pw_begin(u,x);
    r.issues=b.issues;
    if ((b.computed!=1u)) { r.issues=r.issues|qcm_ps582_e_UPSTREAM; }
    if ((r.issues!=0u)) { return r; }
    qcm_ps582_e_Gate g = u.same_source_scope;
    qcm_ps582_e_Scalar class_sample = (qcm_ps582_e_Scalar)0;
    qcm_ps582_e_Gate class_gate = (qcm_ps582_e_Gate)0;
    if ((b.class_plan.sample_required!=0u)) {
        uint2 dim = ps582rc_class_dimensions();
        uint samples = ps582rc_class_samples();
        uint4 view = engine_preparation_environment_class_view_info();
        if ((any(dim!=view.xy) || samples!=4u || samples!=engine_preparation_extent.grid.z
            || any(b.class_plan.texel>=dim) || b.class_plan.sample_index>=samples)) {
            r.issues=qcm_ps582_e_UNQUALIFIED|qcm_ps582_e_DOMAIN; return r;
        }
        class_gate=ps582_wc_gate(params.ps582_rain_environment_gate);
        class_sample=qcm_ps582_e_Scalar_make(engine_preparation_environment_class.Load(int2(b.class_plan.texel), int(b.class_plan.sample_index)).r,class_gate);
    }
    qcm_ps582_frame_Class class_state = qcm_ps582_frame_class_finish(b.class_plan,class_sample,class_gate);
    if ((class_state.computed!=1u || class_state.issues!=0u)) {
        r.issues=class_state.issues|qcm_ps582_e_UPSTREAM; return r;
    }
    if (((class_state.frame_word3623&237632u)!=0u)) {
        r.issues=qcm_ps582_pw_authored(x.camera6_xy3655.gate)|qcm_ps582_pw_authored(x.scene484_xyz.gate);
        if ((r.issues!=0u)) { return r; }
    }
    qcm_ps582_frame_FieldPlan field_plan = qcm_ps582_frame_field_plan(class_state,x.camera6_xy3655,
        qcm_ps582_e_Vec2_make(b.position.relative274_276_278.xy,g),x.scene484_xyz,x.same_source_scope);
    if ((field_plan.computed!=1u || field_plan.issues!=0u)) {
        r.issues=field_plan.issues|qcm_ps582_e_UPSTREAM; return r;
    }
    qcm_ps582_e_Scalar height_sample = (qcm_ps582_e_Scalar)0;
    qcm_ps582_e_Gate height_gate = (qcm_ps582_e_Gate)0;
    qcm_ps582_e_Vec2 transform = (qcm_ps582_e_Vec2)0;
    qcm_ps582_e_Scalar reference_z = (qcm_ps582_e_Scalar)0;
    if ((field_plan.height_request!=0u)) {
        height_gate=ps582_wc_gate(params.ps582_rain_field_gate);
        r.issues=qcm_ps582_pw_authored(height_gate);
        if ((r.issues!=0u)) { return r; }
        uint4 view = engine_preparation_environment_height_view_info();
        if ((any(ps582rc_height_dimensions()!=view.xy)
            || view.z!=1u || view.w!=1u)) {
            r.issues=qcm_ps582_e_UNQUALIFIED; return r;
        }
        height_sample=qcm_ps582_e_Scalar_make(engine_preparation_environment_height.SampleLevel(engine_preparation_environment_nearest, float3(field_plan.uv3677, 0.0), 0.0).r,height_gate);
        transform=qcm_ps582_e_Vec2_make(params.ps582_rain_scene473_zw,height_gate);
        reference_z=qcm_ps582_e_Scalar_make(params.ps582_rain_scene196_z,height_gate);
    }
    qcm_ps582_frame_Height height = qcm_ps582_frame_field_height(field_plan,height_sample,transform,reference_z,height_gate);
    if ((height.computed!=1u || height.issues!=0u)) { r.issues=height.issues|qcm_ps582_e_UPSTREAM; return r; }
    qcm_ps582_e_Vec3 scatter = (qcm_ps582_e_Vec3)0;
    qcm_ps582_e_Vec3 absorb = (qcm_ps582_e_Vec3)0;
    qcm_ps582_e_Gate rgb_gate = (qcm_ps582_e_Gate)0;
    if ((height.rgb_request!=0u)) {
        rgb_gate=ps582_wc_gate(params.ps582_rain_field_gate);
        uint4 sv = engine_preparation_environment_scatter_view_info();
        uint4 av = engine_preparation_environment_absorb_view_info();
        if ((any(ps582rc_scatter_dimensions()!=sv.xy)
            || any(ps582rc_absorb_dimensions()!=av.xy)
            || sv.z!=1u || av.z!=1u || sv.w!=1u || av.w!=1u)) {
            r.issues=qcm_ps582_e_UNQUALIFIED; return r;
        }
        // Two independent actual loads, original t68 THEN t69. The pure sum is t69+t68.
        scatter=qcm_ps582_e_Vec3_make(engine_preparation_environment_scatter.SampleLevel(engine_preparation_environment_nearest, height.uv3677, 0.0).rgb,rgb_gate);
        absorb=qcm_ps582_e_Vec3_make(engine_preparation_environment_absorb.SampleLevel(engine_preparation_environment_nearest, height.uv3677, 0.0).rgb,rgb_gate);
    }
    qcm_ps582_frame_Rgb rgb = qcm_ps582_frame_field_rgb(height,scatter,absorb,rgb_gate);
    qcm_ps582_frame_Rg rg = qcm_ps582_frame_field_rg(rgb,rgb_gate);
    qcm_ps582_frame_Field field = qcm_ps582_frame_field_finish(rg,
        qcm_ps582_e_Scalar_make(b.position.relative274_276_278.z,g),rgb_gate);
    r.issues=rgb.issues|rg.issues|field.issues;
    if ((rgb.computed!=1u || rg.computed!=1u || field.computed!=1u)) { r.issues=r.issues|qcm_ps582_e_UPSTREAM; }
    if ((r.issues!=0u)) { return r; }
    r.issues=qcm_ps582_pw_authored(x.camera6_xyz3733.gate)
        |qcm_ps582_pw_authored(quad.full_quad_scope)|qcm_ps582_pw_authored(quad.object_dx3739.gate)
        |qcm_ps582_pw_authored(quad.object_dy3742.gate)|qcm_ps582_pw_authored(quad.uv_dy3745.gate)
        |qcm_ps582_pw_authored(quad.uv_dx3747.gate);
    if ((r.issues!=0u)) { return r; }
    qcm_ps582_frame_Derivatives derivatives = qcm_ps582_frame_derivatives(u.profile,x.camera6_xyz3733,
        qcm_ps582_e_Vec3_make(b.position.relative274_276_278,g),quad,x.same_source_scope);
    if ((derivatives.computed!=1u || derivatives.issues!=0u)) { r.issues=derivatives.issues|qcm_ps582_e_UPSTREAM; return r; }
    // Global remap remains unsupported only AFTER all reached mandatory frame operations.
    if ((b.selected.no_descriptor630!=1u)) { r.issues=qcm_ps582_e_UNSUPPORTED; return r; }
    r.selected=b.selected; r.position=b.position; r.prefix=b.prefix;
    r.class_state=class_state; r.field=field; r.derivatives=derivatives;
    r.scalar4848=u.final_fields.scalar3550;
    r.scalar4849=u.initial_carry.scalar2433; r.scalar4850=u.initial_carry.scalar2434;
    r.issues=qcm_ps582_pw_authored(x.object_position67_69.gate)
        |qcm_ps582_pw_authored(x.object_normal64_66.gate)|qcm_ps582_pw_authored(x.front_sign203.gate)
        |qcm_ps582_frame_vec3_issues(x.object_position67_69)|qcm_ps582_frame_vec3_issues(x.object_normal64_66)
        |qcm_ps582_frame_scalar_issues(x.front_sign203)|noise.issues|world_n.issues;
    if ((noise.computed!=1u || world_n.computed!=1u)) { r.issues=r.issues|qcm_ps582_e_UPSTREAM; }
    if ((r.issues!=0u)) { return r; }
    if ((x.front_sign203.value!=1.0 && x.front_sign203.value!=-1.0)) { r.issues=qcm_ps582_e_DOMAIN; return r; }
    r.object_position4851=x.object_position67_69.value;
    r.object_normal4854=float3(x.object_normal64_66.value.x*x.front_sign203.value, x.object_normal64_66.value.y*x.front_sign203.value, x.object_normal64_66.value.z*x.front_sign203.value);
    r.literals4857_4860=((float4)(0.0)); // Exact no-global predecessor literals, not a guessed quaternion.
    if ((!qcm_ps582_e_finite3(r.object_normal4854) || !qcm_ps582_e_finite(r.scalar4848)
        || !qcm_ps582_e_finite(r.scalar4849) || !qcm_ps582_e_finite(r.scalar4850))) {
        r.issues=qcm_ps582_e_NONFINITE; return r;
    }
    // Mandatory original664..671 positive-length relative view, including non-rain paths.
    precise float length664 = dot(b.position.relative274_276_278,b.position.relative274_276_278);
    if ((!qcm_ps582_e_finite(length664))) { r.issues=qcm_ps582_e_NONFINITE; return r; }
    if ((length664<=0.0)) { r.issues=qcm_ps582_e_DOMAIN; return r; }
    precise float inverse665 = rsqrt(length664);
    precise float scaled666 = inverse665*b.position.relative274_276_278.x;
    precise float scaled668 = inverse665*b.position.relative274_276_278.y;
    precise float scaled670 = inverse665*b.position.relative274_276_278.z;
    precise float3 negative_view = float3(asfloat(0x80000000u)-scaled666, asfloat(0x80000000u)-scaled668, asfloat(0x80000000u)-scaled670);
    if ((!qcm_ps582_e_finite(inverse665) || !qcm_ps582_e_finite3(float3(scaled666, scaled668, scaled670))
        || !qcm_ps582_e_finite3(negative_view))) { r.issues=qcm_ps582_e_NONFINITE; return r; }
    qcm_ps582_post_Phi phi = qcm_ps582_post_Phi_make(qcm_ps582_e_Vec3_make(u.response.f0_3572,g),
        qcm_ps582_e_Vec3_make(b.prefix.cd3615,g),qcm_ps582_e_Vec3_make(b.prefix.side3619,g),
        qcm_ps582_e_Vec3_make(u.final_fields.normal3531,g),qcm_ps582_e_Scalar_make(u.response.g3575,g),
        qcm_ps582_e_Scalar_make(u.final_fields.ao3546,g),qcm_ps582_e_Scalar_make(u.final_fields.values3547.z,g),
        qcm_ps582_e_Scalar_make(u.final_fields.values3547.x,g),qcm_ps582_e_Scalar_make(u.final_fields.values3547.y,g),
        qcm_ps582_e_Scalar_make(field.coverage3729,g),g);
    qcm_ps582_e_Gate rain_scene = ps582_wc_gate(params.ps582_rain_scene_gate);
    qcm_ps582_e_Gate rain_reload = ps582_wc_gate(params.ps582_rain_t42_gate);
    if ((field.coverage3729!=0.0)) {
        r.issues=qcm_ps582_pw_authored(rain_scene)|qcm_ps582_pw_authored(rain_reload);
        if ((r.issues!=0u)) { return r; }
    }
    // Branch-only endpoints remain missing unless the source actually consumes them.
    qcm_ps582_rain_Prelude pre = qcm_ps582_rain_prelude(u.profile,qcm_ps582_rain_PreludeInput_make(
        qcm_ps582_e_Scalar_make(field.coverage3729,g),qcm_ps582_e_Vec3_make(negative_view,g),
        qcm_ps582_e_Vec3_make(u.final_fields.normal3531,g),qcm_ps582_e_Scalar_make(field.coverage3729,g),
        qcm_ps582_e_Vec3_make(r.object_normal4854,g),qcm_ps582_e_Word_make(params.ps582_rain_reload40_w,rain_reload),
        qcm_ps582_e_Scalar_make(u.response.s_minus_tenth3554,g),qcm_ps582_e_Vec2_make(params.ps582_rain_reload88_xy,rain_reload),
        qcm_ps582_e_Scalar_make(u.response.g3575,g),qcm_ps582_e_Scalar_make(u.final_fields.values3547.x,g),
        qcm_ps582_e_Vec3_make(derivatives.global_position3736,g),x.camera6_xyz3733,
        qcm_ps582_e_Vec3_make(params.ps582_rain_scene624_xyz,rain_scene),
        qcm_ps582_e_Scalar_make(params.ps582_rain_scene649_xy.x,rain_scene),g));
    if ((pre.computed!=1u || pre.issues!=0u)) { r.issues=pre.issues|qcm_ps582_e_UPSTREAM; return r; }
    qcm_ps582_rain_Effects effects = qcm_ps582_rain_effects(pre,qcm_ps582_e_Word_make(params.ps582_rain_scene619_x,rain_scene),
        qcm_ps582_e_Scalar_make(u.final_fields.s3543,g));
    if ((effects.computed!=1u || effects.issues!=0u)) { r.issues=effects.issues|qcm_ps582_e_UPSTREAM; return r; }
    qcm_ps582_rain_Plane plane = qcm_ps582_rain_plane(pre,effects,qcm_ps582_e_Vec3_make(r.object_position4851,g),
        qcm_ps582_e_Vec2_make(params.ps582_rain_scene621_xy,rain_scene),qcm_ps582_e_Scalar_make(noise.values.x,g));
    if ((plane.computed!=1u || plane.issues!=0u)) { r.issues=plane.issues|qcm_ps582_e_UPSTREAM; return r; }
    qcm_ps582_rain_DropPrelude drop_pre = qcm_ps582_rain_drop_prelude(plane,qcm_ps582_e_Scalar_make(params.ps582_rain_scene649_xy.y,rain_scene));
    if ((drop_pre.computed!=1u || drop_pre.issues!=0u)) { r.issues=drop_pre.issues|qcm_ps582_e_UPSTREAM; return r; }
    qcm_ps582_rain_log_State log_state = qcm_ps582_rain_log_produce(plane,drop_pre,g);
    if ((log_state.computed!=1u || log_state.issues!=0u)) { r.issues=log_state.issues|qcm_ps582_e_UPSTREAM; return r; }
    qcm_ps582_rain_Request drop_request = qcm_ps582_rain_log_request(plane,drop_pre,log_state);
    if ((drop_request.computed!=1u || drop_request.issues!=0u)) { r.issues=drop_request.issues|qcm_ps582_e_UPSTREAM; return r; }
    qcm_ps582_e_Vec4 drop_sample = (qcm_ps582_e_Vec4)0;
    qcm_ps582_e_Gate sampler_gate = ps582_wc_gate(params.ps582_rain_sampler_gate);
    if ((drop_request.required==1u && drop_request.computed==1u && drop_request.issues==0u)) {
        r.issues=qcm_ps582_pw_authored(sampler_gate)|qcm_ps582_e_gate(ps582_source_gate(ps582_weather_assets_ready()));
        if ((params.ps582_rain_sampler_profile!=1u)) { r.issues=r.issues|qcm_ps582_e_UNSUPPORTED; }
        if ((r.issues!=0u)) { return r; }
        drop_sample=qcm_ps582_e_Vec4_make(sample_ps582_rain_droplets_grad(drop_request.uv,
            drop_request.ddx,drop_request.ddy),sampler_gate);
    }
    qcm_ps582_rain_Procedural drop = qcm_ps582_rain_log_consume(plane,drop_pre,drop_request,log_state,
        qcm_ps582_e_Scalar_make(pre.mask4933,g),drop_sample,qcm_ps582_e_Vec2_make(params.ps582_rain_scene646_zw,rain_scene),g);
    if ((drop.computed!=1u || drop.issues!=0u)) { r.issues=drop.issues|qcm_ps582_e_UPSTREAM; return r; }
    qcm_ps582_rain_RivuletRequest rivulet_request = qcm_ps582_rain_rivulet_request(plane,pre,drop);
    if ((rivulet_request.computed!=1u || rivulet_request.issues!=0u)) { r.issues=rivulet_request.issues|qcm_ps582_e_UPSTREAM; return r; }
    qcm_ps582_e_Vec3 rivulet_sample = (qcm_ps582_e_Vec3)0;
    if ((rivulet_request.required==1u && rivulet_request.computed==1u && rivulet_request.issues==0u)) {
        r.issues=qcm_ps582_pw_authored(sampler_gate)|qcm_ps582_e_gate(ps582_source_gate(ps582_weather_assets_ready()));
        if ((params.ps582_rain_sampler_profile!=1u)) { r.issues=r.issues|qcm_ps582_e_UNSUPPORTED; }
        if ((r.issues!=0u)) { return r; }
        rivulet_sample=qcm_ps582_e_Vec3_make(sample_ps582_rain_rivulets_grad(rivulet_request.uv,
            rivulet_request.ddx,rivulet_request.ddy).rgb,sampler_gate);
    }
    qcm_ps582_rain_Procedural rivulet = qcm_ps582_rain_rivulet_consume(plane,pre,rivulet_request,rivulet_sample,
        qcm_ps582_e_Vec2_make(params.ps582_rain_scene647_yz,rain_scene),g);
    if ((rivulet.computed!=1u || rivulet.issues!=0u)) { r.issues=rivulet.issues|qcm_ps582_e_UPSTREAM; return r; }
    qcm_ps582_rain_Basis basis = (qcm_ps582_rain_Basis)0;
    if ((pre.near4936==1u && effects.enabled4953==1u)) {
        r.issues=qcm_ps582_pw_authored(object_tangent.gate)|qcm_ps582_rain_vec4(object_tangent);
        if ((r.issues!=0u)) { return r; }
        precise float3 on = x.object_normal64_66.value; precise float4 ot = object_tangent.value;
        precise float p282 = on.y*ot.z; precise float p283 = on.z*ot.y; precise float p284 = p282-p283;
        precise float p285 = on.z*ot.x; precise float p286 = on.x*ot.z; precise float p287 = p285-p286;
        precise float p288 = on.x*ot.y; precise float p289 = on.y*ot.x; precise float p290 = p288-p289;
        precise float3 ob = float3(p284*ot.w, p287*ot.w, p290*ot.w);
        if ((!qcm_ps582_e_finite3(float3(p282, p285, p288))
            || !qcm_ps582_e_finite3(float3(p283, p286, p289))
            || !qcm_ps582_e_finite3(float3(p284, p287, p290)) || !qcm_ps582_e_finite3(ob))) {
            r.issues=qcm_ps582_e_NONFINITE; return r;
        }
        basis=qcm_ps582_rain_Basis_make(qcm_ps582_e_Vec4_make(r.literals4857_4860,g),
            qcm_ps582_e_Vec3_make(ot.xyz,object_tangent.gate),qcm_ps582_e_Vec3_make(ob,object_tangent.gate),
            qcm_ps582_e_Vec3_make(r.object_normal4854,g),qcm_ps582_e_Vec3_make(world_n.basis204,g),
            qcm_ps582_e_Vec3_make(world_n.tangent2676,g),qcm_ps582_e_Vec3_make(world_n.bitangent2679,g),g);
    }
    qcm_ps582_rain_Result rain = qcm_ps582_rain_finish(pre,effects,plane,drop,rivulet,
        qcm_ps582_e_Vec2_make(params.ps582_rain_scene651_zw,rain_scene),basis);
    r.issues=pre.issues|effects.issues|plane.issues|drop_pre.issues|log_state.issues|drop_request.issues
        |drop.issues|rivulet_request.issues|rivulet.issues|rain.issues;
    if ((pre.computed!=1u || effects.computed!=1u || plane.computed!=1u || drop_pre.computed!=1u
        || log_state.computed!=1u || drop_request.computed!=1u || drop.computed!=1u
        || rivulet_request.computed!=1u || rivulet.computed!=1u || rain.computed!=1u)) {
        r.issues=r.issues|qcm_ps582_e_UPSTREAM;
    }
    if ((r.issues!=0u)) { return r; }
    qcm_ps582_post_Rain rain_packet = (qcm_ps582_post_Rain)0;
    if ((rain.rain_active==1u)) {
        rain_packet=qcm_ps582_post_Rain_make(qcm_ps582_e_Scalar_make(rain.original_view_dot4864,g),
            qcm_ps582_e_Scalar_make(rain.one_minus_mask4865,g),qcm_ps582_e_Scalar_make(rain.s_cubic_complement4878,g),
            qcm_ps582_e_Scalar_make(rain.amount4907,g),qcm_ps582_e_Scalar_make(rain.distance_fade4931,g),
            qcm_ps582_e_Scalar_make(rain.mask_max4933,g),qcm_ps582_e_Vec3_make(rain.normal5272,g),
            qcm_ps582_e_Scalar_make(rain.weight5275,g),qcm_ps582_e_Scalar_make(field.coverage3729,g),g);
    }
    r.material=qcm_ps582_post_material(u.profile,phi,rain_packet);
    r.issues=r.material.issues;
    if ((r.material.computed!=1u)) { r.issues=r.issues|qcm_ps582_e_UPSTREAM; }
    if ((r.issues!=0u)) { return r; }
    r.unchanged_emission3537=u.final_fields.emission3537;
    r.computed=1u; return r;
}

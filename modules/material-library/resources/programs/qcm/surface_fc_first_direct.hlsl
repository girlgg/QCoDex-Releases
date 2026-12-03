// FC preview formulas use current file layer operands.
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

SurfaceLitAttributes layered_base_material(Surface s) {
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

// Bound own atlas inputs; this function never changes generic coverage or opacity.




SurfaceLitAttributes fc_legacy_material(Surface s) { return layered_base_material(s); }

// Unapplied own fc bounded material caller. Scene output lighting remains generic preview.
// UV100/101 and UV1396/1397 are current-preview semantic endpoints, not recovered original VS/runtime values.
SurfaceLitAttributes fc_material(Surface s, float2 uv, float2 uv_dx, float2 uv_dy, float2 primary_dx, float2 primary_dy, float3 source_n, float3 normalised_n, float3 normal_dx, float3 normal_dy) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.material_valid=false;
    uint issues = select(qcm_fc_source_ready(), 0u, qcm_fc_MISSING)
        |qcm_fc_gate(params.fc_preview_gate,1u)|qcm_fc_gate(params.fc_sampler_gate,1u);
    if (issues!=0u) {return a;}
    // Generated helpers return slot defaults while texturing is disabled; that is not an own source emissive_sample.
    if (frame.light_count.y==0u) {return a;}
    // Runtime count is a labelled semantic t42+36 endpoint, not assumed from the physical header.
    // Primitive/weather/decal cut: original scene state values; no final RGB/F0/normal supplied.
    if (params.fc_runtime_count!=1u||params.fc_primitive_slot!=65535u||params.fc_scene_flags!=0u
        ||params.fc_scene24_x!=0u||params.fc_scene20_x!=0u||params.fc_source_debug!=0u
        ||(params.fc_entity183&6u)==6u) {return a;}
    if (!qcm_fc_finite2(uv)||!qcm_fc_finite2(uv_dx)||!qcm_fc_finite2(uv_dy)
        ||!qcm_fc_finite2(s.uv)||!qcm_fc_finite2(primary_dx)||!qcm_fc_finite2(primary_dy)
        ||!qcm_fc_finite4(s.color)||!qcm_fc_finite3(s.view_dir)) {return a;}
    // Original mandatory first Gate, then C, N, Side, optional Tx, prefix R5.
    precise float4 gate_sample = sample_fc_gate_grad(s.uv,primary_dx,primary_dy);
    uint channel = (params.l0_words.x>>4u)&7u;
    if (channel==4u) {channel=0u;}
    precise float colour = 0.0;
    switch (channel) {case 0u:{colour=s.color.r; break; }case 1u:{colour=s.color.g; break; }case 2u:{colour=s.color.b; break; }case 3u:{colour=s.color.a; break; }default:{return a;}}
    precise float gate_weight = colour*gate_sample.r;
    qcm_FcDecoded decoded = qcm_fc_decode(params.l0_r86,params.l0_r87,params.fc_r90,params.fc_r91,params.fc_r92,params.fc_r93);
    if (decoded.computed!=1u||decoded.issues!=0u) {return a;}
    precise float4 c = sample_l0_color_grad(uv,uv_dx,uv_dy);
    qcm_FcLocal coloured = qcm_fc_colour(params.l0_words,params.l0_r86,params.l0_r88,c);
    if (coloured.computed!=1u||coloured.issues!=0u) {return a;}
    precise float4 n = sample_l0_normal_grad(uv,uv_dx,uv_dy);
    qcm_FcLocal normaled = qcm_fc_normal(params.l0_r86,n,coloured);
    if (normaled.computed!=1u||normaled.issues!=0u) {return a;}
    precise float4 side = sample_fc_side_grad(uv,uv_dx,uv_dy);
    qcm_FcLocal sided = qcm_fc_side(params.l0_words,params.l0_r86,decoded,side,normaled);
    if (sided.computed!=1u||sided.issues!=0u) {return a;}
    precise float3 tx = ((float3)(0.0));
    if (qcm_fc_bit(params.l0_words.x,13u)) {tx=sample_fc_tx_grad(uv,uv_dx,uv_dy).rgb;}
    qcm_FcLocal local = qcm_fc_tx(params.l0_words,params.l0_r87,params.c8,tx,sided);
    if (local.computed!=1u||local.issues!=0u) {return a;}
    precise float4 prefix_sample = sample_fc_prefix_grad(s.uv,primary_dx,primary_dy);
    // Keep the old prepass cutout emissive_sample; it is distinct from source first-layer coverage=1.
    precise float opacity = sample_l0_opacity_mask_grad(uv,uv_dx,uv_dy).r;
    if (!qcm_fc_finite(gate_weight)||!qcm_fc_finite4(gate_sample)||!qcm_fc_finite4(prefix_sample)||!qcm_fc_finite(opacity)) {return a;}
    // Actual prefix bits1/2/28 stay on. Original F3424..3455 scalar producer is evaluated,
    // even though its later external visibility consumer is outside this bounded caller.
    precise float v2696 = params.fc_scene23_x;
    precise float v2701 = asfloat(params.fc_r36.x);precise float v2702 = asfloat(params.fc_r36.y);
    precise float v2704 = select(v2701>=0.0, v2701, v2696);
    precise float v2716 = v2704;precise float v2717 = v2702;precise float v2718 = 1.0;
    if (qcm_fc_bit(params.c8.z,28u)) {
        precise float v2710 = params.fc_entity184_185.x-v2696;precise float v2711 = v2710+v2704;
        precise float v2712 = v2711*params.fc_entity184_185.y;v2716=v2712+v2696;
        v2717=v2702*params.fc_entity184_185.y;v2718=params.fc_entity184_185.y;
    }
    precise float v2719 = 1.0-v2718;precise float v2720 = clamp(v2719,0.0,1.0);
    precise float v2721 = v2717*prefix_sample.r;precise float v2722 = v2721+v2716;
    if (!qcm_fc_finite(v2720)||!qcm_fc_finite(v2722)) {return a;}
    // Independent t8 values197..200 are source packed instance half words, origin1 preview input.
    uint4 instance_words = params.fc_instance_words;
    precise float v2781 = qcm_fc_half(instance_words.x&65535u);precise float v2783 = qcm_fc_half(instance_words.x>>16u);precise float v2785 = qcm_fc_half(instance_words.y&65535u);
    precise float3 instance_e = qcm_fc_packed3(instance_words.z);precise float instance_aux = qcm_fc_half(instance_words.w&65535u);
    if (!qcm_fc_finite3(float3(v2781, v2783, v2785))||!qcm_fc_finite3(instance_e)||!qcm_fc_finite(instance_aux)) {return a;}
    precise float3 postloop = float3(v2781*local.colour.r, v2783*local.colour.g, v2785*local.colour.b);
    qcm_FcFrame framed = qcm_fc_frame(local.normal_xy,s.raw_world_normal,s.world_tangent,s.front_facing,params.c8.y);
    if (framed.computed!=1u||framed.issues!=0u) {return a;}
    qcm_FcSplit split = qcm_fc_split(postloop,local.s,local.g,local.mfp,local.tx,local.thickness,params.c8);
    if (split.computed!=1u||split.issues!=0u) {return a;}
    qcm_FcRho rho = qcm_fc_rho(split.g,source_n,normalised_n,normal_dx,normal_dy,params.fc_stable9_z);
    if (rho.computed!=1u||rho.issues!=0u) {return a;}
    precise float ndv = clamp(dot(framed.n,s.view_dir),0.0,1.0);
    if (!qcm_fc_finite(ndv)) {return a;}
    precise float v7243 = ndv*0.984375;precise float v7244 = rho.rho*0.984375;
    precise float v7245 = v7243+0.0078125;precise float v7246 = v7244+0.0078125;
    precise float2 ba = sample_fc_brdf_energy_level(float2(v7245, v7246),0.0).ba;
    precise float3 film_rgb = ((float3)(0.0));
    if (local.film>0.0) {film_rgb=sample_fc_thin_film_level(float2(local.film, ndv),0.0).rgb;}
    qcm_FcLobe lobe = qcm_fc_lobe(split.f0,ba,local.film,film_rgb);
    if (lobe.computed!=1u||lobe.issues!=0u) {return a;}
    qcm_FcTransport transport = qcm_fc_transport(split.tx,ndv,local.extra_amount,local.amount,lobe.escape,1.0,params.c8.y);
    if (transport.computed!=1u||transport.issues!=0u) {return a;}
    a.albedo=postloop;a.reflectance=local.s;a.smoothness=split.g;a.normal=framed.n;
    a.occlusion=local.o;a.emissive=((float3)(0.0));a.opacity=opacity;a.coverage=1.0;
    a.transmittance=split.tx;
    a.fc_response_available=true;a.fc_cd=split.cd;a.fc_f0=split.f0;
    a.fc_transport_available=true;a.fc_transport=transport.value;
    a.fc_roughness=rho.roughness;a.material_valid=true;
    // Original medium UAVs/first-prior/additive amount RGB/dual RT are not emitted.
    return a;
}

// Bounded original prior response: native scene-grid/list/shadow/dual-RT production remains external.
// Default prior_mode0 calls the exact already-applied optical/generic preview route.
struct fc_LightSurface {
    SurfaceLitAttributes attributes;qcm_FcLocal local;qcm_FcSplit split;qcm_FcRho rho;float3 raw_n;
};fc_LightSurface fc_light_surface(Surface s, float2 uv, float2 uv_dx, float2 uv_dy, float2 primary_dx, float2 primary_dy, float3 source_n, float3 normalised_n, float3 normal_dx, float3 normal_dy) {
    fc_LightSurface layer_result = (fc_LightSurface)0;
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.material_valid=false;
    uint issues = select(qcm_fc_source_ready(), 0u, qcm_fc_MISSING)
        |qcm_fc_gate(params.fc_preview_gate,1u)|qcm_fc_gate(params.fc_sampler_gate,1u);
    if (issues!=0u) {layer_result.attributes=a;return layer_result;}
    // Generated helpers return slot defaults while texturing is disabled; that is not an own source emissive_sample.
    if (frame.light_count.y==0u) {layer_result.attributes=a;return layer_result;}
    // Runtime count is a labelled semantic t42+36 endpoint, not assumed from the physical header.
    // Primitive/weather/decal cut: original scene state values; no final RGB/F0/normal supplied.
    if (params.fc_runtime_count!=1u||params.fc_primitive_slot!=65535u||params.fc_scene_flags!=0u
        ||params.fc_scene24_x!=0u||params.fc_scene20_x!=0u||params.fc_source_debug!=0u
        ||(params.fc_entity183&6u)==6u) {layer_result.attributes=a;return layer_result;}
    if (!qcm_fc_finite2(uv)||!qcm_fc_finite2(uv_dx)||!qcm_fc_finite2(uv_dy)
        ||!qcm_fc_finite2(s.uv)||!qcm_fc_finite2(primary_dx)||!qcm_fc_finite2(primary_dy)
        ||!qcm_fc_finite4(s.color)||!qcm_fc_finite3(s.view_dir)) {layer_result.attributes=a;return layer_result;}
    // Original mandatory first Gate, then C, N, Side, optional Tx, prefix R5.
    precise float4 gate_sample = sample_fc_gate_grad(s.uv,primary_dx,primary_dy);
    uint channel = (params.l0_words.x>>4u)&7u;
    if (channel==4u) {channel=0u;}
    precise float colour = 0.0;
    switch (channel) {case 0u:{colour=s.color.r; break; }case 1u:{colour=s.color.g; break; }case 2u:{colour=s.color.b; break; }case 3u:{colour=s.color.a; break; }default:{layer_result.attributes=a;return layer_result;}}
    precise float gate_weight = colour*gate_sample.r;
    qcm_FcDecoded decoded = qcm_fc_decode(params.l0_r86,params.l0_r87,params.fc_r90,params.fc_r91,params.fc_r92,params.fc_r93);
    if (decoded.computed!=1u||decoded.issues!=0u) {layer_result.attributes=a;return layer_result;}
    precise float4 c = sample_l0_color_grad(uv,uv_dx,uv_dy);
    qcm_FcLocal coloured = qcm_fc_colour(params.l0_words,params.l0_r86,params.l0_r88,c);
    if (coloured.computed!=1u||coloured.issues!=0u) {layer_result.attributes=a;return layer_result;}
    precise float4 n = sample_l0_normal_grad(uv,uv_dx,uv_dy);
    qcm_FcLocal normaled = qcm_fc_normal(params.l0_r86,n,coloured);
    if (normaled.computed!=1u||normaled.issues!=0u) {layer_result.attributes=a;return layer_result;}
    precise float4 side = sample_fc_side_grad(uv,uv_dx,uv_dy);
    qcm_FcLocal sided = qcm_fc_side(params.l0_words,params.l0_r86,decoded,side,normaled);
    if (sided.computed!=1u||sided.issues!=0u) {layer_result.attributes=a;return layer_result;}
    precise float3 tx = ((float3)(0.0));
    if (qcm_fc_bit(params.l0_words.x,13u)) {tx=sample_fc_tx_grad(uv,uv_dx,uv_dy).rgb;}
    qcm_FcLocal local = qcm_fc_tx(params.l0_words,params.l0_r87,params.c8,tx,sided);
    if (local.computed!=1u||local.issues!=0u) {layer_result.attributes=a;return layer_result;}
    precise float4 prefix_sample = sample_fc_prefix_grad(s.uv,primary_dx,primary_dy);
    // Keep the old prepass cutout emissive_sample; it is distinct from source first-layer coverage=1.
    precise float opacity = sample_l0_opacity_mask_grad(uv,uv_dx,uv_dy).r;
    if (!qcm_fc_finite(gate_weight)||!qcm_fc_finite4(gate_sample)||!qcm_fc_finite4(prefix_sample)||!qcm_fc_finite(opacity)) {layer_result.attributes=a;return layer_result;}
    // Actual prefix bits1/2/28 stay on. Original F3424..3455 scalar producer is evaluated,
    // even though its later external visibility consumer is outside this bounded caller.
    precise float v2696 = params.fc_scene23_x;
    precise float v2701 = asfloat(params.fc_r36.x);precise float v2702 = asfloat(params.fc_r36.y);
    precise float v2704 = select(v2701>=0.0, v2701, v2696);
    precise float v2716 = v2704;precise float v2717 = v2702;precise float v2718 = 1.0;
    if (qcm_fc_bit(params.c8.z,28u)) {
        precise float v2710 = params.fc_entity184_185.x-v2696;precise float v2711 = v2710+v2704;
        precise float v2712 = v2711*params.fc_entity184_185.y;v2716=v2712+v2696;
        v2717=v2702*params.fc_entity184_185.y;v2718=params.fc_entity184_185.y;
    }
    precise float v2719 = 1.0-v2718;precise float v2720 = clamp(v2719,0.0,1.0);
    precise float v2721 = v2717*prefix_sample.r;precise float v2722 = v2721+v2716;
    if (!qcm_fc_finite(v2720)||!qcm_fc_finite(v2722)) {layer_result.attributes=a;return layer_result;}
    // Independent t8 values197..200 are source packed instance half words, origin1 preview input.
    uint4 instance_words = params.fc_instance_words;
    precise float v2781 = qcm_fc_half(instance_words.x&65535u);precise float v2783 = qcm_fc_half(instance_words.x>>16u);precise float v2785 = qcm_fc_half(instance_words.y&65535u);
    precise float3 instance_e = qcm_fc_packed3(instance_words.z);precise float instance_aux = qcm_fc_half(instance_words.w&65535u);
    if (!qcm_fc_finite3(float3(v2781, v2783, v2785))||!qcm_fc_finite3(instance_e)||!qcm_fc_finite(instance_aux)) {layer_result.attributes=a;return layer_result;}
    precise float3 postloop = float3(v2781*local.colour.r, v2783*local.colour.g, v2785*local.colour.b);
    qcm_FcFrame framed = qcm_fc_frame(local.normal_xy,s.raw_world_normal,s.world_tangent,s.front_facing,params.c8.y);
    if (framed.computed!=1u||framed.issues!=0u) {layer_result.attributes=a;return layer_result;}
    qcm_FcSplit split = qcm_fc_split(postloop,local.s,local.g,local.mfp,local.tx,local.thickness,params.c8);
    if (split.computed!=1u||split.issues!=0u) {layer_result.attributes=a;return layer_result;}
    qcm_FcRho rho = qcm_fc_rho(split.g,source_n,normalised_n,normal_dx,normal_dy,params.fc_stable9_z);
    if (rho.computed!=1u||rho.issues!=0u) {layer_result.attributes=a;return layer_result;}

    // Store actual own producer results once; invalid storage is never consumed.
    a.albedo=postloop;a.reflectance=local.s;a.smoothness=split.g;a.normal=framed.n;
    a.occlusion=local.o;a.emissive=((float3)(0.0));a.opacity=opacity;a.coverage=1.0;
    a.transmittance=split.tx;a.fc_response_available=true;a.fc_cd=split.cd;a.fc_f0=split.f0;
    a.fc_roughness=rho.roughness;a.material_valid=true;
    layer_result.attributes=a;layer_result.local=local;layer_result.split=split;layer_result.rho=rho;layer_result.raw_n=normalised_n;
    return layer_result;
}

SurfaceLitAttributes fc_prior_material(Surface s, fc_LightSurface layer_result, float ndv, float ndv_dx, float ndv_dy) {
    SurfaceLitAttributes a = layer_result.attributes;
    if (!a.material_valid) {return a;}
    a.material_valid=false;
    // These are original scene selectors supplied as explicit origin1 primitives.
    if (!qcm_fc_finite(params.fc_prior_scene42_y)||!qcm_fc_finite(params.fc_prior_scene235_y)
        ||!qcm_fc_finite2(params.fc_prior_scene383_zw)||!qcm_fc_finite4(params.fc_prior_scene384)||!qcm_fc_finite(params.fc_first_scene82_w)) {return a;}
    if (params.fc_prior_scene42_y>=1.0||params.fc_prior_scene724_x!=0u||params.fc_prior_scene235_y<1.0
        ||params.fc_cluster_count!=0u) {return a;}
    qcm_FcShCarrier sh = qcm_fc_sh_grid_carrier(params.fc_sh_l0,params.fc_sh_axis0,params.fc_sh_axis1,params.fc_sh_axis2,params.fc_sh_gate);
    qcm_FcSelfvisCarrier selfvis = qcm_fc_selfvis_carrier(params.fc_selfvis_word,params.fc_vertex_frame_word,params.fc_pose_q,params.fc_world_q,params.fc_selfvis_gate);
    qcm_FcPriorVisibility visibility = qcm_fc_prior_visibility(layer_result.raw_n,s.front_facing,selfvis,layer_result.local.o,params.fc_prior_scene42_y);
    qcm_FcShMaterial prior = qcm_fc_sh_material(layer_result.raw_n,a.normal,-s.view_dir,layer_result.split.cd,layer_result.split.f0,visibility,sh,
        params.fc_prior_scene30,params.fc_prior_scene30_w);
    if (prior.computed!=1u||prior.issues!=0u) {return a;}
    // Source mandatory luma/zero-E operations still execute in the mono0/FLAGS9-clear domain.
    precise float3 source_luma = float3(qcm_fc_lc_c(0x3e59b3d0u), qcm_fc_lc_c(0x3f371759u), qcm_fc_lc_c(0x3d93dd98u));
    precise float v7223 = dot(prior.diffuse,source_luma);precise float v7227 = dot(prior.reciprocal,source_luma);
    precise float3 v7231_33 = 1.0*((float3)(0.0));precise float v7240 = dot(prior.specular,source_luma);
    if (!qcm_fc_finite(v7223)||!qcm_fc_finite(v7227)||!qcm_fc_finite3(v7231_33)||!qcm_fc_finite(v7240)) {return a;}
    // Source first t31 BA emissive_sample follows SH material production. No duplicate producer/LUT call.
    precise float v7243 = ndv*0.984375;precise float v7244 = layer_result.rho.rho*0.984375;
    precise float v7245 = v7243+0.0078125;precise float v7246 = v7244+0.0078125;
    precise float2 ba = sample_fc_brdf_energy_level(float2(v7245, v7246),0.0).ba;
    precise float3 film_rgb = ((float3)(0.0));
    if (layer_result.local.film>0.0) {film_rgb=sample_fc_thin_film_level(float2(layer_result.local.film, ndv),0.0).rgb;}
    qcm_FcLobe lobe = qcm_fc_lobe(layer_result.split.f0,ba,layer_result.local.film,film_rgb);
    if (lobe.computed!=1u||lobe.issues!=0u) {return a;}
    // Source 7340..7345: the no-probe domain is derived, not a supplied finished seed.
    precise float v7290 = max(lobe.value.g,lobe.value.b);precise float v7291 = max(lobe.value.r,v7290);
    precise float v7328 = v7291*layer_result.rho.rho;precise float v7329 = v7328+layer_result.rho.rho;
    // scene flags64 clear selects scene384.zw; still execute the original independent 7342 filter.
    precise float v7335 = params.fc_prior_scene384.z;precise float v7336 = params.fc_prior_scene384.w;
    precise float v7340 = v7335*layer_result.rho.rho;precise float v7341 = v7340+v7336;precise float v7342 = clamp(v7341,0.0,1.0);
    precise float v7343 = params.fc_prior_scene383_zw.x*v7329;precise float v7344 = v7343+params.fc_prior_scene383_zw.y;precise float v7345 = clamp(v7344,0.0,1.0);
    bool v7355 = v7342<1.0;
    if (!qcm_fc_finite(v7341)||!qcm_fc_finite(v7344)||v7345<1.0) {return a;}
    qcm_FcPrimitiveInputs primitive = qcm_FcPrimitiveInputs_make(params.fc_primitive8_12_16,params.fc_primitive32,params.fc_primitive48,
        params.fc_geometry0,params.fc_geometry16,params.fc_primitive_scene7,params.fc_primitive_scene8,params.fc_primitive_gate);
    qcm_FcPrimitiveColour accumulated = qcm_fc_prior_primitive(primitive,s.world_position,frame.camera_exposure.xyz,layer_result.raw_n,ndv,ndv_dx,ndv_dy,
        layer_result.local,layer_result.split,prior,lobe,layer_result.rho.roughness,1.0,params.c8.y);
    if (accumulated.computed!=1u||accumulated.issues!=0u) {return a;}
    // Own first/direct stage follows the real prior/primitive once. No supplied final RGB.
    qcm_FcFirstScene first_scene = qcm_FcFirstScene_make(float4(params.fc_first_scene82_xyz, params.fc_first_scene82_w),
        params.fc_first_scene83,params.fc_first_scene84,params.fc_first_kind85_x,params.fc_first_scale85_z,
        params.fc_first_scene392_z,params.fc_first_runtime40_y,params.fc_first_scene_gate,params.fc_first_runtime_gate);
    qcm_FcFirstResult first = qcm_fc_first_direct(first_scene,layer_result.local,layer_result.split,layer_result.rho,lobe,accumulated,a.normal,-s.view_dir,
        params.fc_prior_scene30.x,1.0,fc_brdf_energy_texture,fc_thin_film_texture,fc_brdf_energy_sampler);
    if (first.computed!=1u||first.issues!=0u) {return a;}
    a.fc_prior_available=true;a.fc_prior_diffuse=first.diffuse;a.fc_prior_specular=first.specular;
    a.fc_transport_available=true;a.fc_transport=accumulated.transmission;
    a.material_valid=true;return a;
}

SurfaceLitAttributes evaluate_material(Surface s) {
    if (params.fc_mode==0u) {return fc_legacy_material(s);}
    if (params.fc_mode==1u) {
        // Uniform parameter branch. Gather every preview derivative before varying qualification/return.
        precise float2 uv = s.uv*params.l0_uv.xy+params.l0_uv.zw;
        precise float2 uv_dx = ddx(uv);precise float2 uv_dy = ddy(uv);precise float2 primary_dx = ddx(s.uv);precise float2 primary_dy = ddy(s.uv);
        precise float3 source_n = s.raw_world_normal*select(s.front_facing, 1.0, -1.0);
        precise float len = dot(source_n,source_n);precise float3 normalised_n = source_n*rsqrt(len);
        precise float3 normal_dx = ddx_coarse(normalised_n);precise float3 normal_dy = ddy_coarse(normalised_n);
        if (params.fc_prior_mode==0u) {
        return fc_material(s,uv,uv_dx,uv_dy,primary_dx,primary_dy,source_n,normalised_n,normal_dx,normal_dy);
        }
        if (params.fc_prior_mode==1u) {
            fc_LightSurface layer_result = fc_light_surface(s,uv,uv_dx,uv_dy,primary_dx,primary_dy,source_n,normalised_n,normal_dx,normal_dy);
            precise float ndv = clamp(dot(layer_result.attributes.normal,s.view_dir),0.0,1.0);
            // Every invocation reaches these current-preview derivatives before the final varying rejection.
            precise float ndv_dx = ddx_coarse(ndv);precise float ndv_dy = ddy_coarse(ndv);
            return fc_prior_material(s,layer_result,ndv,ndv_dx,ndv_dy);
        }
        SurfaceLitAttributes rejected = surface_lit_defaults(s);rejected.material_valid=false;return rejected;
    }
    SurfaceLitAttributes rejected = surface_lit_defaults(s);rejected.material_valid=false;return rejected;
}
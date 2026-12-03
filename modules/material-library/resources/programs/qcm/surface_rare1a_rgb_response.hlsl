// rare1a RGB response preview formulas use current file layer operands.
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
    LayLayer result_value = (LayLayer)0;
    precise float m = select(lay_bit(flags, 12u), t.r, 1.0);                           // F1529, F2373-2377
    precise float3 tint = float3(lay_byte(r88.x, 0u), lay_byte(r88.x, 1u), lay_byte(r88.x, 2u));   // F1228-1237
    precise float3 reference = float3(lay_byte(r88.y, 0u), lay_byte(r88.y, 1u), lay_byte(r88.y, 2u)); // F1534-1547
    precise float3 slope = float3(lay_half_lo(r88.z), lay_half_hi(r88.z), lay_half_lo(r88.w));     // F1565-1575
    if (lay_bit(flags, 7u)) {
        precise float s0 = (c.a * float(r86.x & 255u) + float((r86.x >> 8u) & 255u)) * 0.003921568393707275; // F1805-1812
        if (lay_bit(flags, 29u)) {
            // Remap (F1813-1871).
            precise float3 x = saturate((qcm_native_approx_sqrt(c.rgb) - reference) * slope + tint);
            result_value.rgb = lerp(c.rgb, x * x, m);
            precise float alpha = (float(r88.x >> 24u) - float(r88.y >> 24u)) * 0.003921568859368563;
            result_value.s = s0 + (saturate(s0 + alpha) - s0) * m;
        } else if (lay_bit(flags, 31u)) {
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
    if (lay_bit(flags, 8u)) {
        // G, GA normal (F1961-2012); bytes 4..6 of r86 (+160).
        precise float g0 = (n.r * float(r86.y & 255u) + float((r86.y >> 8u) & 255u)) * 0.003921568393707275;
        precise float g = g0;
        if (lay_bit(flags, 30u)) {
            g = g0 + (saturate((g0 - lay_half_hi(r89.x)) * lay_half_lo(r89.x) + lay_half_lo(r89.y)) - g0) * m;
        }
        result_value.g = g;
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
        result_value.xy = local.xy * rsqrt(dot(local, local));
        result_value.o = n.b;
    } else {
        result_value.g = 0.3499999940395355;                                          // F2014
        result_value.xy = ((float2)(0.0));
        result_value.o = 1.0;
    }
    if (lay_bit(flags, 9u)) {
        // Emissive (F1933-1960): sample × r87 w1 colour × cb30.x (runtime).
        precise float3 sample_value = em.rgb;
        if (lay_bit(flags, 20u)) { sample_value *= params.emissive_bit20_scale; }
        result_value.e = sample_value * lay_packed3(r87.y) * params.emissive_scale;
    } else {
        result_value.e = ((float3)(0.0));
    }
    return result_value;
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
    LayLayer result_value = prev;
    precise float w7 = select(lay_bit(flags, 7u), w, 0.0);
    precise float w9 = select(lay_bit(flags, 9u), w, 0.0);
    uint mode = flags & 3u;
    if (mode == 0u) {
        result_value.rgb = prev.rgb + w7 * (cur.rgb - prev.rgb);
        result_value.s = prev.s + w7 * (cur.s - prev.s);
        result_value.e = prev.e + w9 * (cur.e - prev.e);
    } else if (mode == 1u) {
        result_value.rgb = (((float3)(1.0)) + w7 * (cur.rgb - ((float3)(1.0)))) * prev.rgb;
        result_value.e = (((float3)(1.0)) + w9 * (params.emissive_blend_scale * cur.e - ((float3)(1.0)))) * prev.e;
    } else if (mode == 2u) {
        precise float3 q = ((float3)(0.5)) + (sqrt(cur.rgb) - ((float3)(0.5))) * w7;
        result_value.rgb = ((((float3)(1.0)) - 2.0 * q) * prev.rgb + 2.0 * q) * prev.rgb;
    }
    bool normal_on = lay_bit(flags, 8u);
    precise float w25 = select(normal_on && lay_bit(flags, 25u), w, 0.0);
    precise float w26 = select(normal_on && lay_bit(flags, 26u), w, 0.0);
    precise float w27 = select(normal_on && lay_bit(flags, 27u), w, 0.0);
    uint aux = (flags >> 2u) & 3u;
    if (aux == 0u) {
        result_value.xy = prev.xy + w25 * (cur.xy - prev.xy);
        result_value.o = prev.o + w26 * (cur.o - prev.o);
        result_value.g = prev.g + w27 * (cur.g - prev.g);
    } else if (aux == 1u) {
        result_value.xy = prev.xy + w25 * cur.xy;
        result_value.o = prev.o + (min(prev.o, cur.o) - prev.o) * w26;
        result_value.g = prev.g + (lay_g_fit(cur.g, prev.g) - prev.g) * w27;
    } else if (aux == 2u) {
        result_value.xy = prev.xy + w25 * cur.xy;
        result_value.o = prev.o + (min(prev.o, cur.o) - prev.o) * w26;
        result_value.g = prev.g + w27 * (cur.g - prev.g);
    }
    return result_value;
}

bool lay_layer_active(uint4 words) {
    // exec bit13 (F1061-1066); flags and exec both 0 skip as well.
    return lay_bit(words.y, 13u) && (words.x | words.y) != 0u;
}

// Layer k > 0 weight (F1072-1093, F1095-1133, F1970-2020): COLOR channel
// sel = (flags >> 4) & 7 (4 = the layer index), times the gate's R at UV0,
// times the mask's R at the layer UV when flags bit10 (bit23 thresholds it).
float lay_layer_weight(Surface s, uint flags, uint k, float gate, float mask) {
    return qcm_layer_weight_initial(s.color, flags, k, gate, mask, params.layer_weight_scale,
                                    params.layer_weight_operation, params.layer_weight_scope);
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
    // Asset readiness is separate from caller sample/UV/frequency qualification.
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




SurfaceLitAttributes rare1a_base_material(Surface s) { return layered_base_material(s); }

// Own1a RGB material response; preview lighting and all old producer operations are retained.
SurfaceLitAttributes rare1a_previous_material(Surface s) {
    SurfaceLitAttributes a = rare1a_base_material(s);
    if (params.rare1a_rgb_profile==0u) {return a;}
    if (params.rare1a_rgb_profile!=1u || params.layer_count!=1.0
        || params.ps582_normal_frame!=0u
        || params.ps582_e_enable!=0u) {a.material_valid=false;return a;}
    if (!a.material_valid) {return a;}
    // Actual existing C/S producer output, once; no editable completed response.
    qcm_Rare1aRgbResponse response = qcm_rare1a_rgb_response(a.albedo,a.reflectance);
    if (response.computed!=1u || response.issues!=0u) {a.material_valid=false;return a;}
    a.rare1a_cd=response.cd; a.rare1a_f0=response.f0; a.rare1a_rgb_available=true;
    return a;
}

// Own actual38 finite sentinel/dry reference. Existing views consume only genuine computed surface fields.
// This is not the original/native VS frame, whole Lit or final double-RT consumer.
qcm_Rare1aEGate rare1a_runtime_gate() {
    uint policy = select(params.rare1a_preview_policy==1u, 1u, 0u);
    return qcm_Rare1aEGate_make(policy,policy,1u);
}
qcm_Rare1aEGate rare1a_asset_gate(bool resident) {
    uint ready = select(resident, 1u, 0u);return qcm_Rare1aEGate_make(ready,ready,2u);
}
SurfaceLitAttributes rare1a_reference_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);a.material_valid=false;a.rare1a_reference_profile=true;
    qcm_Rare1aEGate pg = rare1a_runtime_gate();qcm_Rare1aEGate rg = rare1a_asset_gate(engine_source_record_validated());
    uint layer[51] = {(uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0};
    layer[0u]=params.constant_registers[85].x;
    layer[1u]=params.constant_registers[85].y;
    layer[2u]=params.constant_registers[85].z;
    layer[3u]=params.constant_registers[85].w;
    layer[4u]=params.constant_registers[86].x;
    layer[5u]=params.constant_registers[86].y;
    layer[6u]=params.constant_registers[86].z;
    layer[7u]=params.constant_registers[86].w;
    layer[8u]=params.constant_registers[87].x;
    layer[9u]=params.constant_registers[87].y;
    layer[10u]=params.constant_registers[87].z;
    layer[11u]=params.constant_registers[87].w;
    layer[12u]=params.constant_registers[88].x;
    layer[13u]=params.constant_registers[88].y;
    layer[14u]=params.constant_registers[88].z;
    layer[15u]=params.constant_registers[88].w;
    layer[16u]=params.constant_registers[89].x;
    layer[17u]=params.constant_registers[89].y;
    layer[18u]=params.constant_registers[89].z;
    layer[19u]=params.constant_registers[89].w;
    layer[20u]=params.constant_registers[90].x;
    layer[21u]=params.constant_registers[90].y;
    layer[22u]=params.constant_registers[90].z;
    layer[23u]=params.constant_registers[90].w;
    layer[24u]=params.constant_registers[91].x;
    layer[25u]=params.constant_registers[91].y;
    layer[26u]=params.constant_registers[91].z;
    layer[27u]=params.constant_registers[91].w;
    layer[28u]=params.constant_registers[92].x;
    layer[29u]=params.constant_registers[92].y;
    layer[30u]=params.constant_registers[92].z;
    layer[31u]=params.constant_registers[92].w;
    layer[32u]=params.constant_registers[93].x;
    layer[33u]=params.constant_registers[93].y;
    layer[34u]=params.constant_registers[93].z;
    layer[35u]=params.constant_registers[93].w;
    layer[36u]=params.constant_registers[95].x;
    layer[37u]=params.constant_registers[95].y;
    layer[38u]=params.constant_registers[95].z;
    layer[39u]=params.constant_registers[95].w;
    // Tail11 storage words are unconsumed texture-address carrier bytes, never used as raw pointer values.
    qcm_Rare1aFRaw raw = qcm_Rare1aFRaw_make(params.constant_registers[8],params.constant_registers[36],params.constant_registers[77],layer,1u,rg);
    qcm_Rare1aFInstance inst = qcm_Rare1aFInstance_make(params.rare1a_packed225,params.rare1a_control211,params.rare1a_select208,params.rare1a_subindex197,
        params.rare1a_scope_flags,params.rare1a_scope_frame,params.rare1a_word189,params.rare1a_word190,pg);
    uint2 viewport = engine_viewport_extent();
    // This frame extent is uniform for the draw. An absent extent is rejected before division; never a fallback camera.
    if (any(viewport==((uint2)(0u)))) {return a;}
    precise float2 camera8 = ((float2)(1.0))/((float2)(viewport));
    qcm_Rare1aFScene scene = qcm_Rare1aFScene_make(params.rare1a_time,params.rare1a_scene30_x,params.rare1a_scene23_x,params.rare1a_scene39_z,
        params.rare1a_camera9_x,camera8,params.rare1a_camera5_x,params.rare1a_scene248_z,params.rare1a_scene24_x,params.rare1a_sh_red.x,
        params.rare1a_scene134,params.rare1a_scene135,params.rare1a_scene136,params.rare1a_selfvis_direction,pg,pg);
    qcm_Rare1aFMesh mesh = qcm_Rare1aFMesh_make(s.uv,s.color,s.fragment_position.xy,s.fragment_position.w,s.raw_world_normal,s.world_tangent,s.front_facing,pg,pg);
    qcm_Rare1aFAssetGates ag = qcm_Rare1aFAssetGates_make(rare1a_asset_gate(engine_rare1a_c_is_resident()),rare1a_asset_gate(engine_rare1a_n_is_resident()),
        rare1a_asset_gate(engine_rare1a_side_is_resident()),rare1a_asset_gate(engine_rare1a_tx_is_resident()),rare1a_asset_gate(engine_rare1a_gate_is_resident()),
        rare1a_asset_gate(engine_rare1a_mask_is_resident()),rare1a_asset_gate(engine_rare1a_r5_is_resident()),rare1a_asset_gate(engine_rare1a_noise_is_resident()));
    // The real first-chain implicit samples, in own source order, occur before any entry varying return.
    qcm_Rare1aFChain first = qcm_rare1a_first_chain(raw,inst,scene,mesh,ag,pg,engine_rare1a_noise_view_info(),rare1a_c_sampler,rare1a_side_sampler,
        rare1a_noise_texture,rare1a_gate_texture,rare1a_mask_texture,rare1a_c_texture,rare1a_n_texture,rare1a_side_texture,rare1a_tx_texture,rare1a_r5_texture);
    // Preserve the existing preview prepass opacity policy; this extra sample is not claimed to be own colour-PS coverage.
    precise float old_opacity = sample_l0_opacity_mask(s.uv*params.l0_uv.xy+params.l0_uv.zw).r;
    qcm_Rare1aPDryPlan plan = qcm_rare1a_p_dry_plan(params.rare1a_frame_word,inst.word190,first.class_state,pg,pg);
    qcm_Rare1aPDryGeometry geometry = qcm_rare1a_p_dry_geometry(params.rare1a_camera6,first.geometry.position323,pg,pg);
    precise float3 object_x = float3(ddx_coarse(geometry.position4273.x), ddx_coarse(geometry.position4273.y), ddx_coarse(geometry.position4273.z));
    precise float3 object_y = float3(ddy_coarse(geometry.position4273.x), ddy_coarse(geometry.position4273.y), ddy_coarse(geometry.position4273.z));
    precise float2 uv_y = float2(ddy_coarse(s.uv.x), ddy_coarse(s.uv.y));
    precise float2 uv_x = float2(ddx_coarse(s.uv.x), ddx_coarse(s.uv.y));
    qcm_Rare1aPDryFinal dry = qcm_rare1a_p_dry_finish(first.response,plan,geometry,s.mesh_normal,s.model_position,object_x,object_y,uv_y,uv_x,pg,pg);
    // Fine UV calls are still mandatory before the selected SELFVIS trace branch.
    precise float2 fine_x = float2(ddx_fine(s.uv.x), ddx_fine(s.uv.y));
    precise float2 fine_y = float2(ddy_fine(s.uv.x), ddy_fine(s.uv.y));
    qcm_Rare1aVPrelude visibility = qcm_rare1a_v_prelude(first.geometry.position323,dry.other5404,fine_x,fine_y,params.rare1a_camera9_z,
        params.rare1a_scene726_xy,params.rare1a_scene724_x,pg);
    qcm_Rare1aRSmoothness material_smoothness = qcm_rare1a_r_smoothness(dry.g5974,pg);
    qcm_Rare1aRNormal rnormal = qcm_rare1a_r_from_front(first.geometry,params.rare1a_camera9_z,pg);
    precise float3 normal_x = float3(ddx_coarse(rnormal.value.x), ddx_coarse(rnormal.value.y), ddx_coarse(rnormal.value.z));
    qcm_Rare1aRX abs_x = qcm_rare1a_r_x(normal_x,pg);
    precise float3 normal_y = float3(ddy_coarse(rnormal.value.x), ddy_coarse(rnormal.value.y), ddy_coarse(rnormal.value.z));
    qcm_Rare1aRoughness roughness = qcm_rare1a_r_finish(rnormal,abs_x,normal_y,material_smoothness,pg);
    qcm_Rare1aSHPlan sh_plan = qcm_rare1a_sh_plan(params.rare1a_selfvis95,params.rare1a_selfvis96,first.geometry.selfvis_direction287,rnormal,first.geometry.position323,pg);
    precise float clip_y = ddy_coarse(s.fragment_position.w);precise float clip_x = ddx_coarse(s.fragment_position.w);
    qcm_Rare1aSH sh = qcm_rare1a_sh_finish(sh_plan,dry,rnormal,first.geometry,visibility,params.rare1a_sh_red,params.rare1a_sh_green,params.rare1a_sh_blue,
        params.rare1a_scene30_x,params.rare1a_scene30_w,params.rare1a_scene724_x,params.rare1a_scene724_w,clip_y,clip_x,s.fragment_position.z,pg);
    // Original own t31 RG -> conditional t32 RGB, both s3/LOD0; actual asset gates are independent.
    qcm_Rare1aEPlan energy_plan = qcm_rare1a_e_plan(sh.nv,roughness.value6707,dry.film5976,sh.f0_selected,pg,raw.r8.z,rg);
    qcm_Rare1aEnergy energy = qcm_rare1a_e_sample(energy_plan,rare1a_energy_texture,rare1a_film_texture,rare1a_energy_sampler,
        rare1a_asset_gate(engine_rare1a_energy_is_resident()),rare1a_asset_gate(engine_rare1a_film_is_resident()),pg);
    qcm_Rare1aSelect selected = qcm_rare1a_select_direct(sh,energy,roughness.value6707,dry.classification4184,params.rare1a_scene234_x,
        params.rare1a_scene235_w,params.rare1a_scene383_zw,params.rare1a_scene384,pg);
    qcm_Rare1aMUpstream upstream = (qcm_Rare1aMUpstream)0;upstream.relative323=first.geometry.position323;upstream.normal6668=rnormal.value;
    upstream.cd5971=dry.cd5971;upstream.additive4002=first.post.additive4002;upstream.material5403=dry.extra5403;
    upstream.material5978=dry.modifier5978;upstream.roughness_inverse6706=roughness.inverse6706;
    upstream.reflection7267=sh.reflection7267;upstream.selected9856=selected.value9856;upstream.sidecolour2830=first.first.color_side2830;
    upstream.amount_scale2839=first.first.amount_scale2839;upstream.amount5977=dry.amount5977;upstream.f0_selected=sh.f0_selected;
    upstream.cd5394=dry.mfp5394;upstream.diffuse7271=sh.diffuse7271;upstream.gate=pg;
    upstream.issues=first.issues|dry.issues|geometry.issues|visibility.issues|roughness.issues|sh.issues|selected.issues;
    if (first.computed!=1u||dry.computed!=1u||geometry.computed!=1u||visibility.computed!=1u||roughness.computed!=1u||sh.computed!=1u||selected.computed!=1u) {upstream.issues|=1u;}
    if (upstream.issues==0u) {upstream.computed=1u;}
    qcm_Rare1aMInstanceRaw instance_raw = qcm_Rare1aMInstanceRaw_make(params.rare1a_instance_values.x,params.rare1a_instance_values.y,params.rare1a_instance_values.z,
        params.rare1a_descriptor_index,params.rare1a_instance_colour32,params.rare1a_instance_colour48,pg);
    qcm_Rare1aMDescriptorRaw descriptor = qcm_Rare1aMDescriptorRaw_make(params.rare1a_descriptor_index,params.rare1a_descriptor_centre_radius,params.rare1a_descriptor_packed,pg);
    qcm_Rare1aMSceneRaw middle_scene = qcm_Rare1aMSceneRaw_make(params.rare1a_scene196,params.rare1a_scene8,params.rare1a_scene7,pg);
    qcm_Rare1aMInstance instance = qcm_rare1a_m_instance(instance_raw,descriptor,middle_scene,upstream);
    // Original instance first, only then the actual NV coarse pair; no helper is replayed.
    precise float nv_x = ddx_coarse(sh.nv.value);precise float nv_y = ddy_coarse(sh.nv.value);
    qcm_Rare1aViewFresnel view = qcm_rare1a_e_view_fresnel(sh.nv,nv_x,nv_y,instance.instance12,middle_scene.scene7.yz,pg,pg);
    qcm_Rare1aMResponse response = qcm_rare1a_m_response(instance,middle_scene,upstream,sh.nv,view);
    qcm_Rare1aAmount amount = qcm_rare1a_e_amount(view,energy,upstream.reflection7267,upstream.selected9856,upstream.sidecolour2830,
        upstream.amount_scale2839,upstream.amount5977,pg);
    qcm_Rare1aMBasis basis = qcm_rare1a_m_basis(response,amount,upstream);
    qcm_Rare1aBeer tx = (qcm_Rare1aBeer)0;tx.value=dry.tx5397;tx.computed=dry.computed;tx.issues=dry.issues;
    qcm_Rare1aCoverage coverage = (qcm_Rare1aCoverage)0;coverage.value=first.post.coverage4015;coverage.computed=first.post.computed;coverage.issues=first.post.issues;
    qcm_Rare1aMDistribution middle = qcm_rare1a_m_distribution(basis,response,amount,energy,upstream,sh.nv,tx,coverage,raw.r8,rg);
    a.rare1a_dry=dry;a.rare1a_energy=energy;a.rare1a_middle=middle;a.rare1a_roughness=roughness;
    // Every varying return occurs after all actual implicit samples and mandatory derivatives.
    uint failures = upstream.issues|instance.issues|view.issues|response.issues|amount.issues|basis.issues|middle.issues;
    if (failures!=0u||middle.computed!=1u||any(viewport==((uint2)(0u)))||!s.mesh_normal_available||!qcm_rare1a_e_finite(old_opacity)) {return a;}
    if (params.ps582_normal_frame!=0u||params.ps582_e_enable!=0u||frame.light_count.y==0u) {return a;}
    a.albedo=dry.cd5971;a.normal=dry.normal5968;a.rare1a_cd=dry.cd5971;a.rare1a_f0=sh.f0_selected;
    a.rare1a_rgb_available=true;a.opacity=old_opacity;a.material_valid=true;return a;
}
SurfaceLitAttributes evaluate_material(Surface s) {
    if (params.rare1a_rgb_profile==2u) {return rare1a_reference_material(s);}
    return rare1a_previous_material(s);
}
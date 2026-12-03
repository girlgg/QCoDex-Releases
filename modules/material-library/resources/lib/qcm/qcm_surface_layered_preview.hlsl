// Complete value records and forward-used function declarations.
struct qcm_surface_lay_Layer {
    float3 rgb;
    float s;
    float g;
    float2 xy;
    // Occlusion: t72.b (F2017, consumed by lighting F5277 / F5424).
    float o;
    float3 e;
};
qcm_surface_lay_Layer qcm_surface_lay_Layer_make(float3 rgb, float s, float g, float2 xy, float o, float3 e);
float qcm_surface_lay_byte(uint word, uint index);
float qcm_surface_lay_half_lo(uint word);
float qcm_surface_lay_half_hi(uint word);
float3 qcm_surface_lay_packed3(uint word);
bool qcm_surface_lay_bit(uint word, uint bit);
qcm_surface_lay_Layer qcm_surface_lay_layer_local(uint4 words, uint4 r86, uint4 r87, uint4 r88, uint4 r89, float4 c, float4 n, float4 t, float4 em, bool layer0);
float qcm_surface_lay_g_fit(float g, float p);
qcm_surface_lay_Layer qcm_surface_lay_layer_blend_all(qcm_surface_lay_Layer prev, qcm_surface_lay_Layer cur, uint flags, float w);
bool qcm_surface_lay_layer_active(uint4 words);
bool qcm_surface_lay_layer_active_bit(uint4 words, uint execution_bit);
float qcm_surface_lay_layer_weight(Surface s, uint flags, uint k, float gate, float mask, float weight_scale, uint weight_operation, uint weight_scope);
float3 qcm_surface_lay_transmittance(uint4 words, uint4 r87, uint c8w1, float4 tx, float4 side);
qcm_ps582_e_Gate qcm_surface_ps582_e_gate(uint3 tags);
qcm_ps582_e_PairResult qcm_surface_ps582_e_preview(Surface s, float3 sampled_rgb);
// requires: qcm_layer_weight, mat_core, qcm_layered, qcm_ps582_normal_frame, qcm_ps582_own_emission
// Shared local preview implementation; native RGB response families remain distinct.
// The current program declares all referenced inputs; no captured material values live here.
// Shared layered preview formulas use current file layer operands.
// Shared local math does not make different native shader contracts interchangeable.
// Supported branches and runtime cuts are explicit; complete native frame execution remains unverified.


qcm_surface_lay_Layer qcm_surface_lay_Layer_make(float3 rgb, float s, float g, float2 xy, float o, float3 e) { qcm_surface_lay_Layer result_struct = {rgb, s, g, xy, o, e}; return result_struct; }

float qcm_surface_lay_byte(uint word, uint index) {
    return float((word >> (8u * index)) & 255u) / 255.0;
}

float qcm_surface_lay_half_lo(uint word) {
    return float2(f16tof32((word) & 65535u), f16tof32((word) >> 16u)).x;
}

float qcm_surface_lay_half_hi(uint word) {
    return float2(f16tof32((word) & 65535u), f16tof32((word) >> 16u)).y;
}

// 11/11/10 packed halves (F1182-1192): ((w << 4) & 32752), ((w >> 7) & 32752), (w >> 22) << 5.
float3 qcm_surface_lay_packed3(uint word) {
    return float3(qcm_surface_lay_half_lo((word << 4u) & 32752u), qcm_surface_lay_half_lo((word >> 7u) & 32752u), qcm_surface_lay_half_lo((word >> 22u) << 5u));
}

bool qcm_surface_lay_bit(uint word, uint bit) {
    return ((word >> bit) & 1u) != 0u;
}

// One layer's local values (F1522-2091). `c`, `n`, `t`, `em` are the colour,
// normal/G, tint-mask and emissive samples at the layer UV. Layers 1 and 2
// have no emissive slot (the binding budget); a layer > 0 with flags bit9 is
// rejected by the rules instead of being drawn without its term.
qcm_surface_lay_Layer qcm_surface_lay_layer_local(uint4 words, uint4 r86, uint4 r87, uint4 r88, uint4 r89, float4 c, float4 n, float4 t, float4 em, bool layer0) {
    uint flags = words.x;
    qcm_surface_lay_Layer result_value = (qcm_surface_lay_Layer)0;
    precise float m = select(qcm_surface_lay_bit(flags, 12u), t.r, 1.0);                           // F1529, F2373-2377
    precise float3 tint = float3(qcm_surface_lay_byte(r88.x, 0u), qcm_surface_lay_byte(r88.x, 1u), qcm_surface_lay_byte(r88.x, 2u));   // F1228-1237
    precise float3 reference = float3(qcm_surface_lay_byte(r88.y, 0u), qcm_surface_lay_byte(r88.y, 1u), qcm_surface_lay_byte(r88.y, 2u)); // F1534-1547
    precise float3 slope = float3(qcm_surface_lay_half_lo(r88.z), qcm_surface_lay_half_hi(r88.z), qcm_surface_lay_half_lo(r88.w));     // F1565-1575
    if (qcm_surface_lay_bit(flags, 7u)) {
        precise float s0 = (c.a * float(r86.x & 255u) + float((r86.x >> 8u) & 255u)) * 0.003921568393707275; // F1805-1812
        if (qcm_surface_lay_bit(flags, 29u)) {
            // Remap (F1813-1871).
            precise float3 x = saturate((qcm_native_approx_sqrt(c.rgb) - reference) * slope + tint);
            result_value.rgb = lerp(c.rgb, x * x, m);
            precise float alpha = (float(r88.x >> 24u) - float(r88.y >> 24u)) * 0.003921568859368563;
            result_value.s = s0 + (saturate(s0 + alpha) - s0) * m;
        } else if (qcm_surface_lay_bit(flags, 31u)) {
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
    if (qcm_surface_lay_bit(flags, 8u)) {
        // G, GA normal (F1961-2012); bytes 4..6 of r86 (+160).
        precise float g0 = (n.r * float(r86.y & 255u) + float((r86.y >> 8u) & 255u)) * 0.003921568393707275;
        precise float g = g0;
        if (qcm_surface_lay_bit(flags, 30u)) {
            g = g0 + (saturate((g0 - qcm_surface_lay_half_hi(r89.x)) * qcm_surface_lay_half_lo(r89.x) + qcm_surface_lay_half_lo(r89.y)) - g0) * m;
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
    if (qcm_surface_lay_bit(flags, 9u)) {
        // Emissive (F1933-1960): sample × r87 w1 colour × cb30.x (runtime).
        precise float3 sample_value = em.rgb;
        if (qcm_surface_lay_bit(flags, 20u)) { sample_value *= params.emissive_bit20_scale; }
        result_value.e = sample_value * qcm_surface_lay_packed3(r87.y) * params.emissive_scale;
    } else {
        result_value.e = ((float3)(0.0));
    }
    return result_value;
}

// Rational G blend of aux mode 1 (F2299-2317).
float qcm_surface_lay_g_fit(float g, float p) {
    precise float a = g + p;
    precise float q = g * g + p * p;
    precise float num = -0.5378680229187012 - 0.2197120040655136 * g * p + 1.2011669874191284 * a - 0.6588339805603027 * q;
    precise float den = 1.0 - 0.9708290100097656 * g * p - 0.10325700044631958 * a + 0.2540990114212036 * q;
    return saturate(num / den);
}

// Composite of layer k > 0 over `prev` with weight w (F2123-2377).
qcm_surface_lay_Layer qcm_surface_lay_layer_blend_all(qcm_surface_lay_Layer prev, qcm_surface_lay_Layer cur, uint flags, float w) {
    qcm_surface_lay_Layer result_value = prev;
    precise float w7 = select(qcm_surface_lay_bit(flags, 7u), w, 0.0);
    precise float w9 = select(qcm_surface_lay_bit(flags, 9u), w, 0.0);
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
    bool normal_on = qcm_surface_lay_bit(flags, 8u);
    precise float w25 = select(normal_on && qcm_surface_lay_bit(flags, 25u), w, 0.0);
    precise float w26 = select(normal_on && qcm_surface_lay_bit(flags, 26u), w, 0.0);
    precise float w27 = select(normal_on && qcm_surface_lay_bit(flags, 27u), w, 0.0);
    uint aux = (flags >> 2u) & 3u;
    if (aux == 0u) {
        result_value.xy = prev.xy + w25 * (cur.xy - prev.xy);
        result_value.o = prev.o + w26 * (cur.o - prev.o);
        result_value.g = prev.g + w27 * (cur.g - prev.g);
    } else if (aux == 1u) {
        result_value.xy = prev.xy + w25 * cur.xy;
        result_value.o = prev.o + (min(prev.o, cur.o) - prev.o) * w26;
        result_value.g = prev.g + (qcm_surface_lay_g_fit(cur.g, prev.g) - prev.g) * w27;
    } else if (aux == 2u) {
        result_value.xy = prev.xy + w25 * cur.xy;
        result_value.o = prev.o + (min(prev.o, cur.o) - prev.o) * w26;
        result_value.g = prev.g + w27 * (cur.g - prev.g);
    }
    return result_value;
}

bool qcm_surface_lay_layer_active_bit(uint4 words, uint execution_bit) {
    // The caller owns the native execution bit; empty control words always skip.
    return qcm_surface_lay_bit(words.y, execution_bit) && (words.x | words.y) != 0u;
}

bool qcm_surface_lay_layer_active(uint4 words) {
    // Existing preview family keeps execution bit 13 (F1061-1066).
    return qcm_surface_lay_layer_active_bit(words, 13u);
}

// Layer k > 0 weight (F1072-1093, F1095-1133, F1970-2020): COLOR channel
// sel = (flags >> 4) & 7 (4 = the layer index), times the gate's R at UV0,
// times the mask's R at the layer UV when flags bit10 (bit23 thresholds it).
float qcm_surface_lay_layer_weight(Surface s, uint flags, uint k, float gate, float mask, float weight_scale, uint weight_operation, uint weight_scope) {
    return qcm_layer_weight_initial(s.color, flags, k, gate, mask, weight_scale, weight_operation, weight_scope);
}

// Flags-bit13 transmittance of one layer in Beer-Lambert mode
// (material-layered-transmission.md; db35d68c 2934-2969, 3034-3128):
//   thickness d = flags bit14 ? max(t[L+188].a · f16 lo11(L+40), 1/255) : 1/255
//   c = r87 @L+32 bytes 0..2 / 255,  v = flags bit13 ? t[L+184].rgb · c² : 0
//   T = max(exp2(e · log2 v), 0),  e = (record+44 bit22 ? d : 1) · f16 mid11(L+40)
float3 qcm_surface_lay_transmittance(uint4 words, uint4 r87, uint c8w1, float4 tx, float4 side) {
    uint flags = words.x;
    precise float d = 0.003921568859368563;
    if ((flags & 0x7c000u) != 0u && qcm_surface_lay_bit(flags, 14u)) {
        d = max(side.a * qcm_surface_lay_packed3(r87.z).x, 0.003921568859368563);
    }
    if (!qcm_surface_lay_bit(flags, 13u)) {
        return ((float3)(0.0));
    }
    precise float3 c = float3(qcm_surface_lay_byte(r87.x, 0u), qcm_surface_lay_byte(r87.x, 1u), qcm_surface_lay_byte(r87.x, 2u));
    precise float3 v = tx.rgb * c * c;
    precise float e = select(qcm_surface_lay_bit(c8w1, 22u), d, 1.0) * qcm_surface_lay_packed3(r87.z).y;
    return select(v <= ((float3)(0.0)), ((float3)(0.0)), exp2(e * log2(max(v, ((float3)(1e-30))))));
}

// E2660 finite prefix only: actual current Pixel/UV and labelled authored runtime.
// All implicit material samples are obtained before this pure call or any failure.
qcm_ps582_e_Gate qcm_surface_ps582_e_gate(uint3 tags) {
    return qcm_ps582_e_Gate_make(tags.x, tags.y, tags.z);
}
qcm_ps582_e_PairResult qcm_surface_ps582_e_preview(Surface s, float3 sampled_rgb) {
    qcm_ps582_e_Profile profile = qcm_ps582_e_profile(qcm_ps582_e_ProfileInput_make(
        params.c8, params.l0_words.xy,
        params.l0_r87.y, params.l0_r87.z, params.ps582_e_material72,
        qcm_surface_ps582_e_gate(params.ps582_e_profile_gate)));
    qcm_ps582_e_Selected selected = qcm_ps582_e_Selected_make(params.ps582_e_selected_words,
        params.ps582_e_selected_indices.x, params.ps582_e_selected_indices.y,
        params.ps582_e_selected_indices.z, qcm_surface_ps582_e_gate(params.ps582_e_selected_gate));
    qcm_ps582_e_BoolResult class197 = qcm_ps582_e_class197(selected);
    qcm_ps582_e_Gate screen_gate = qcm_surface_ps582_e_gate(params.ps582_e_screen_gate);
    qcm_ps582_e_Screen screen = qcm_ps582_e_screen(profile, selected,
        qcm_ps582_e_Vec2_make(s.fragment_position.xy, screen_gate),
        qcm_ps582_e_Scalar_make(params.ps582_e_camera9_x, screen_gate),
        qcm_ps582_e_Vec2_make(params.ps582_e_camera8_zw, screen_gate));
    qcm_ps582_e_Class600Plan plan = qcm_ps582_e_class600_plan(screen,
        qcm_ps582_e_Word_make(params.ps582_e_scene24_x, qcm_surface_ps582_e_gate(params.ps582_e_scene24_gate)));
    // No global texture identity is guessed: value is a same-plan semantic cut.
    qcm_ps582_e_BoolResult class600 = qcm_ps582_e_class600(plan,
        qcm_ps582_e_Scalar_make(params.ps582_e_code81_r, qcm_surface_ps582_e_gate(params.ps582_e_code81_gate)),
        qcm_ps582_e_Scalar_make(params.ps582_e_scene348_x, qcm_surface_ps582_e_gate(params.ps582_e_scene348_gate)));
    qcm_ps582_e_RgbResult coefficient = qcm_ps582_e_coefficient(profile, selected, class197,
        qcm_ps582_e_Scalar_make(params.ps582_e_scene30_x, qcm_surface_ps582_e_gate(params.ps582_e_scene30_gate)));
    // Asset readiness is separate from caller sample/UV/frequency qualification.
    uint asset_issues = qcm_ps582_e_gate(qcm_surface_ps582_e_gate(params.ps582_e_asset_gate));
    qcm_ps582_e_Gate sample_gate = qcm_surface_ps582_e_gate(params.ps582_e_sample_gate);
    if ((asset_issues != 0u)) { sample_gate.provided = 0u; }
    qcm_ps582_e_RgbResult local_e = qcm_ps582_e_local(profile, coefficient, class600,
        qcm_ps582_e_Vec3_make(sampled_rgb, sample_gate));
    qcm_ps582_e_RgbResult loop_e = qcm_ps582_e_loop_single(profile, local_e,
        qcm_ps582_e_Word_make(params.ps582_e_runtime_count, qcm_surface_ps582_e_gate(params.ps582_e_count_gate)));
    qcm_ps582_e_PairResult overlay = qcm_ps582_e_overlay(profile, screen, loop_e,
        qcm_ps582_e_Vec3_make(params.ps582_e_postloop_rgb, qcm_surface_ps582_e_gate(params.ps582_e_postloop_gate)),
        qcm_ps582_e_Word_make(params.ps582_e_scene20_x, qcm_surface_ps582_e_gate(params.ps582_e_scene20_gate)),
        qcm_ps582_e_Vec4_make(params.ps582_e_processed_frame, qcm_surface_ps582_e_gate(params.ps582_e_frame_gate)));
    qcm_ps582_e_PairResult finished = qcm_ps582_e_instance_finish(profile, selected, class197, overlay);
    finished.issues = finished.issues | asset_issues;
    return finished;
}

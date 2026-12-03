// Forward-used scalar qualification helpers.
bool lay_bit(uint word, uint bit);
bool af43_finite4(float4 x);
// Source identity and mip readiness are established by the shared record codec
// and actual renderer uploads. Independent frame/SamplerState scopes stay explicit.
uint3 af43_global_source_tags() {
    bool ready = engine_af43_brdf_energy_has_source_mip(0u) && engine_af43_brdf_energy_has_source_mip_chain()
        && engine_af43_thin_film_has_source_mip(0u) && engine_af43_thin_film_has_source_mip_chain();
    return select(ready, uint3(1u, 1u, 2u), ((uint3)(0u)));
}
bool af43_layer_sources(bool side) {
    uint count = params.af43_runtime_count;
    if (count<1u || count>3u || float(count)>params.layer_count) { return false; }
    if (count>0u) {
        uint flags = params.constant_registers[85].x;
        if (!engine_af43_l0_gate_has_source_mip(0u)) { return false; }
        if (lay_bit(flags,7u) && !engine_af43_l0_color_has_source_mip(0u)) { return false; }
        if (lay_bit(flags,8u) && !engine_af43_l0_normal_has_source_mip(0u)) { return false; }
        if (lay_bit(flags,12u) && !engine_af43_l0_tint_has_source_mip(0u)) { return false; }
        if (side && (flags&507904u)!=0u && !engine_af43_l0_side_has_source_mip(0u)) { return false; }
    }
    if (count>1u) {
        uint flags = params.constant_registers[96].x;
        if (!engine_af43_l1_gate_has_source_mip(0u)) { return false; }
        if (lay_bit(flags,7u) && !engine_af43_l1_color_has_source_mip(0u)) { return false; }
        if (lay_bit(flags,8u) && !engine_af43_l1_normal_has_source_mip(0u)) { return false; }
        if (lay_bit(flags,12u) && !engine_af43_l1_tint_has_source_mip(0u)) { return false; }
        if (lay_bit(flags,10u) && !engine_af43_l1_mask_has_source_mip(0u)) { return false; }
        if (side && (flags&507904u)!=0u && !engine_af43_l1_side_has_source_mip(0u)) { return false; }
    }
    if (count>2u) {
        uint flags = params.constant_registers[107].x;
        if (!engine_af43_l2_gate_has_source_mip(0u)) { return false; }
        if (lay_bit(flags,7u) && !engine_af43_l2_color_has_source_mip(0u)) { return false; }
        if (lay_bit(flags,8u) && !engine_af43_l2_normal_has_source_mip(0u)) { return false; }
        if (lay_bit(flags,12u) && !engine_af43_l2_tint_has_source_mip(0u)) { return false; }
        if (lay_bit(flags,10u) && !engine_af43_l2_mask_has_source_mip(0u)) { return false; }
        if (side && (flags&507904u)!=0u && !engine_af43_l2_side_has_source_mip(0u)) { return false; }
    }
    return true;
}
// AF43 preview formulas use current file layer operands.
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
        params.c8, params.constant_registers[85].xy,
        params.constant_registers[87].y, params.constant_registers[87].z, params.ps582_e_material72,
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

SurfaceLitAttributes af43_legacy_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    precise float2 uv0 = s.uv * params.l0_uv.xy + params.l0_uv.zw;
    LayLayer acc = LayLayer_make(((float3)(0.0)), 0.0, 0.0, ((float2)(0.0)), 0.0, ((float3)(0.0)));
    precise float4 layer0_emissive_sample = ((float4)(0.0));
    if (lay_layer_active(params.constant_registers[85])) {
        precise float4 layer0_color_sample = sample_l0_color(uv0);
        precise float4 layer0_normal_sample = sample_l0_normal(uv0);
        precise float4 layer0_tint_sample = sample_l0_tint_mask(uv0);
        layer0_emissive_sample = sample_l0_emissive(uv0);
        acc = lay_layer_local(params.constant_registers[85], params.constant_registers[86], params.constant_registers[87], params.constant_registers[88], params.constant_registers[89],
                              layer0_color_sample, layer0_normal_sample, layer0_tint_sample, layer0_emissive_sample, true);
    }
    precise float2 uv1 = s.uv * params.l1_uv.xy + params.l1_uv.zw;
    LayLayer l1 = lay_layer_local(params.constant_registers[96], params.constant_registers[97], params.constant_registers[98], params.constant_registers[99], params.constant_registers[100],
        sample_l1_color(uv1), sample_l1_normal(uv1), sample_l1_tint_mask(uv1), ((float4)(0.0)), false);
    precise float w1 = lay_layer_weight(s, params.constant_registers[96].x, 1u, sample_l1_gate(s.uv).r, sample_l1_mask(uv1).r);
    if (params.layer_count > 1.5 && lay_layer_active(params.constant_registers[96]) && w1 >= 0.003921568859368563) {
        acc = lay_layer_blend_all(acc, l1, params.constant_registers[96].x, w1);
    }
    precise float2 uv2 = s.uv * params.l2_uv.xy + params.l2_uv.zw;
    LayLayer l2 = lay_layer_local(params.constant_registers[107], params.constant_registers[108], params.constant_registers[109], params.constant_registers[110], params.constant_registers[111],
        sample_l2_color(uv2), sample_l2_normal(uv2), sample_l2_tint_mask(uv2), ((float4)(0.0)), false);
    precise float w2 = lay_layer_weight(s, params.constant_registers[107].x, 2u, sample_l2_gate(s.uv).r, sample_l2_mask(uv2).r);
    if (params.layer_count > 2.5 && lay_layer_active(params.constant_registers[107]) && w2 >= 0.003921568859368563) {
        acc = lay_layer_blend_all(acc, l2, params.constant_registers[107].x, w2);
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
        precise float3 tr = lay_transmittance(params.constant_registers[85], params.constant_registers[87], params.c8.y,
            sample_l0_transmission(uv0), sample_l0_side(uv0));
        precise float cov = params.coverage
            * lay_layer_weight(s, params.constant_registers[85].x, 0u, sample_l0_gate(s.uv).r, sample_l0_weight_mask(uv0).r);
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

// Own af43 A2029-2140/A2381-2619 and A2746-3049 projected into
// the existing RGB/S/G/GA/o/E preview payload. Side/luma/postloop consumers
// and the retained Gate/Mask/coverage/surface_lit response are not restored here.
struct af43_OwnLayerResult {
    LayLayer value;
    uint computed;
    uint issues;
};
af43_OwnLayerResult af43_OwnLayerResult_make(LayLayer value, uint computed, uint issues) { af43_OwnLayerResult result_struct = {value, computed, issues}; return result_struct; }

af43_OwnLayerResult af43_own_failed(uint issue) {
    return af43_OwnLayerResult_make(
        LayLayer_make(((float3)(0.0)),0.0,0.0,((float2)(0.0)),0.0,((float3)(0.0))),
        0u,issue);
}
bool af43_own_value_finite(LayLayer v) {
    return qcm_af43_finite3(v.rgb) && qcm_af43_finite(v.s)
        && qcm_af43_finite(v.g) && qcm_af43_finite2(v.xy)
        && qcm_af43_finite(v.o) && qcm_af43_finite3(v.e);
}
// Only finite nonnegative x reaches this function: its int word is 0..7f7fffff,
// so ashr and the source sub nsw 1597463174 are in the signed defined domain.
// A2393-2419. This is the original word/Newton sequence, not generic sqrt.
float3 af43_own_word_sqrt(float3 x) {
    int3 word = asint(x);
    int3 half_word = word >> ((uint3)(1u));
    int3 inverse_word = ((int3)(1597463174))-half_word;
    precise float3 guess = asfloat(inverse_word);
    precise float3 first = guess*x;
    precise float3 half_guess = guess*((float3)(0.5));
    precise float3 product = half_guess*first;
    precise float3 correction = ((float3)(1.5))-product;
    return correction*first;
}

af43_OwnLayerResult af43_own_layer_local(uint4 words, uint4 r86, uint4 r88, uint4 r89, float4 c, float4 n, float4 t, float3 source_tint) {
    uint flags = words.x;
    // Actual 217 selected layers have E9 and normal-basis21 clear.
    // This bounded projection never claims the missing E/secondary basis branches.
    if ((flags & ((1u<<9u)|(1u<<21u))) != 0u) { return af43_own_failed(64u); }
    if (!af43_finite4(c) || !af43_finite4(n) || !af43_finite4(t)
        || !qcm_af43_finite3(source_tint)) { return af43_own_failed(4u); }
    precise float byte_scale = asfloat(0x3b808081u);
    precise float sample_scale = asfloat(0x3b808080u);
    // A2047-2118: unconditional relevant byte and Legacy half decodes.
    // Original Legacy subnormal/native behavior is not captured: use the same
    // explicit normal-or-zero half preview domain as the own UV producer.
    if (!qcm_af43_half_domain(r88.z) || !qcm_af43_half_domain(r88.z>>16u)
        || !qcm_af43_half_domain(r88.w) || !qcm_af43_half_domain(r89.x>>16u)
        || !qcm_af43_half_domain(r89.y) || !qcm_af43_half_domain(r89.x)) {
        return af43_own_failed(16u);
    }
    precise float3 reference = float3(float(r88.y&255u), float((r88.y>>8u)&255u), float((r88.y>>16u)&255u))*byte_scale;
    precise float3 raw_tint = float3(float(r88.x&255u), float((r88.x>>8u)&255u), float((r88.x>>16u)&255u))*byte_scale;
    precise float3 slope = float3(float2(f16tof32((r88.z) & 65535u), f16tof32((r88.z) >> 16u)).x, float2(f16tof32((r88.z) & 65535u), f16tof32((r88.z) >> 16u)).y, float2(f16tof32((r88.w) & 65535u), f16tof32((r88.w) >> 16u)).x);
    precise float g_reference = float2(f16tof32((r89.x) & 65535u), f16tof32((r89.x) >> 16u)).y;
    precise float g_bias = float2(f16tof32((r89.y) & 65535u), f16tof32((r89.y) >> 16u)).x;
    precise float g_scale = float2(f16tof32((r89.x) & 65535u), f16tof32((r89.x) >> 16u)).x;
    if (!qcm_af43_finite3(slope) || !qcm_af43_finite(g_reference)
        || !qcm_af43_finite(g_bias) || !qcm_af43_finite(g_scale)) {
        return af43_own_failed(4u);
    }
    precise float m = select(lay_bit(flags,12u), t.r, 1.0); // A2377-2378
    LayLayer value = LayLayer_make(((float3)(1.0)),asfloat(0x3d11e05fu),
        asfloat(0x3eb33333u),((float2)(0.0)),1.0,((float3)(0.0)));
    if (lay_bit(flags,7u)) {
        precise float s_mul = c.a*float(r86.x&255u);
        precise float s_add = s_mul+float((r86.x>>8u)&255u);
        precise float s0 = s_add*sample_scale; // A2387-2389
        if (!qcm_af43_finite(s_mul) || !qcm_af43_finite(s_add)
            || !qcm_af43_finite(s0)) { return af43_own_failed(4u); }
        if (lay_bit(flags,29u)) {
            // -0 carries a negative int word and would overflow the original sub nsw.
            if (!all(asuint(c.rgb)<((uint3)(0x80000000u)))) {
                return af43_own_failed(8u);
            }
            precise float3 root = af43_own_word_sqrt(c.rgb);
            precise float3 difference = root-reference;
            precise float3 scaled = difference*slope;
            precise float3 remapped = scaled+raw_tint; // A2426-2428: R88.x, NOT source_tint.
            if (!qcm_af43_finite3(root) || !qcm_af43_finite3(difference)
                || !qcm_af43_finite3(scaled) || !qcm_af43_finite3(remapped)) {
                return af43_own_failed(4u);
            }
            precise float3 clamped = saturate(remapped);
            precise float3 square = clamped*clamped;
            precise float3 delta = square-c.rgb;
            precise float3 weighted = delta*m;
            value.rgb=weighted+c.rgb; // original sub -> multiply -> add, no lerp.
            precise float alpha_difference = float(r88.x>>24u)-float(r88.y>>24u);
            precise float alpha_delta = alpha_difference*byte_scale;
            precise float s_offset = s0+alpha_delta;
            if (!qcm_af43_finite(s_offset)) { return af43_own_failed(4u); }
            precise float s_clamped = saturate(s_offset);
            precise float s_difference = s_clamped-s0;
            precise float s_weighted = s_difference*m;
            value.s=s_weighted+s0; // A2444-2450
            if (!qcm_af43_finite3(delta) || !qcm_af43_finite3(weighted)
                || !qcm_af43_finite(s_difference) || !qcm_af43_finite(s_weighted)) {
                return af43_own_failed(4u);
            }
        } else if (lay_bit(flags,31u)) {
            if (!all(source_tint>=((float3)(0.0)))
                || !all(c.rgb>=((float3)(0.0)))) { return af43_own_failed(8u); }
            precise float3 tint_root = sqrt(source_tint);
            precise float3 centered = tint_root+((float3)(-0.5));
            precise float3 weighted = centered*m;
            precise float3 q = weighted+((float3)(0.5));
            precise float3 root = sqrt(c.rgb);
            precise float3 twice = q*((float3)(2.0));
            precise float3 complement = ((float3)(1.0))-twice;
            precise float3 scaled = complement*root;
            precise float3 added = scaled+twice;
            precise float3 shaped = added*root;
            value.rgb=shaped*shaped;
            value.s=s0; // A2457-2489
            if (!qcm_af43_finite3(tint_root) || !qcm_af43_finite3(centered)
                || !qcm_af43_finite3(weighted) || !qcm_af43_finite3(q)
                || !qcm_af43_finite3(root) || !qcm_af43_finite3(twice)
                || !qcm_af43_finite3(complement) || !qcm_af43_finite3(scaled)
                || !qcm_af43_finite3(added) || !qcm_af43_finite3(shaped)) {
                return af43_own_failed(4u);
            }
        } else {
            precise float3 square = source_tint*source_tint;
            precise float3 delta = square+((float3)(-1.0));
            precise float3 weighted = m*delta;
            precise float3 factor = weighted+((float3)(1.0));
            value.rgb=factor*c.rgb;
            value.s=s0; // A2493-2507
            if (!qcm_af43_finite3(square) || !qcm_af43_finite3(delta)
                || !qcm_af43_finite3(weighted) || !qcm_af43_finite3(factor)) {
                return af43_own_failed(4u);
            }
        }
    }
    if (lay_bit(flags,8u)) {
        precise float strength = float((r86.y>>16u)&255u)*sample_scale;
        precise float g_mul = n.r*float(r86.y&255u);
        precise float g_add = g_mul+float((r86.y>>8u)&255u);
        precise float g0 = g_add*sample_scale;
        precise float center_g = n.g+(-0.5);
        precise float center_a = n.a+(-0.5);
        precise float scaled_g = center_g*strength;
        precise float scaled_a = center_a*strength;
        precise float offset_g = scaled_g+0.5;
        precise float offset_a = scaled_a+0.5;
        precise float twice_g = offset_g*2.0;
        precise float u = twice_g+(-1.0);
        precise float twice_a = offset_a*2.0;
        precise float v = twice_a+(-1.0);
        precise float sum = u+v;
        precise float a = sum*0.5;
        precise float difference = u-v;
        precise float b = difference*0.5;
        precise float z0 = 1.0-abs(a);
        precise float z = z0-abs(b);
        precise float length2 = dot(float3(a, b, z),float3(a, b, z));
        if (!qcm_af43_finite(g_mul) || !qcm_af43_finite(g_add)
            || !qcm_af43_finite(g0) || !qcm_af43_finite(center_g)
            || !qcm_af43_finite(center_a) || !qcm_af43_finite(scaled_g)
            || !qcm_af43_finite(scaled_a) || !qcm_af43_finite(offset_g)
            || !qcm_af43_finite(offset_a) || !qcm_af43_finite(twice_g)
            || !qcm_af43_finite(twice_a) || !qcm_af43_finite(u)
            || !qcm_af43_finite(v) || !qcm_af43_finite(sum)
            || !qcm_af43_finite(difference) || !qcm_af43_finite(a)
            || !qcm_af43_finite(b) || !qcm_af43_finite(z0)
            || !qcm_af43_finite(z) || !qcm_af43_finite(length2)) {
            return af43_own_failed(4u);
        }
        if (!(length2>0.0)) { return af43_own_failed(8u); }
        precise float inverse_length = rsqrt(length2);
        precise float x = a*inverse_length;
        precise float y = b*inverse_length;
        if (!qcm_af43_finite(inverse_length) || !qcm_af43_finite(x)
            || !qcm_af43_finite(y)) { return af43_own_failed(4u); }
        value.g=g0;
        if (lay_bit(flags,30u)) {
            precise float g_difference = g0-g_reference;
            precise float g_scaled = g_difference*g_scale;
            precise float g_offset = g_scaled+g_bias;
            if (!qcm_af43_finite(g_difference) || !qcm_af43_finite(g_scaled)
                || !qcm_af43_finite(g_offset)) { return af43_own_failed(4u); }
            precise float g_clamped = saturate(g_offset);
            precise float g_delta = g_clamped-g0;
            precise float g_weighted = g_delta*m;
            value.g=g_weighted+g0;
            if (!qcm_af43_finite(g_delta) || !qcm_af43_finite(g_weighted)) {
                return af43_own_failed(4u);
            }
        }
        // A2611-2613, after G's remap/phi: basis21 clear is [1,0;0,1].
        value.xy=float2(dot(float2(x, y),float2(1.0, 0.0)), dot(float2(x, y),float2(0.0, 1.0)));
        value.o=n.b;
    }
    // Actual FLAGS9 clear reaches original E phi 0; no fabricated E input.
    if (!af43_own_value_finite(value)) { return af43_own_failed(4u); }
    return af43_OwnLayerResult_make(value,1u,0u);
}

af43_OwnLayerResult af43_own_layer_fold(LayLayer prev, LayLayer cur, uint flags, float weight, float scene30_y) {
    if (!af43_own_value_finite(prev) || !af43_own_value_finite(cur)
        || !qcm_af43_finite(weight)) { return af43_own_failed(4u); }
    LayLayer value = prev;
    precise float wc = select(lay_bit(flags,7u), weight, 0.0);
    precise float we = select(lay_bit(flags,9u), weight, 0.0);
    uint mode = flags&3u;
    if (mode==0u) {
        precise float3 difference = cur.rgb-prev.rgb;
        precise float3 weighted = wc*difference;
        value.rgb=weighted+prev.rgb;
        precise float sd = cur.s-prev.s; precise float sw = wc*sd; value.s=sw+prev.s;
        precise float3 ed = cur.e-prev.e; precise float3 ew = we*ed; value.e=ew+prev.e;
        if (!qcm_af43_finite3(difference) || !qcm_af43_finite3(weighted)
            || !qcm_af43_finite(sd) || !qcm_af43_finite(sw)
            || !qcm_af43_finite3(ed) || !qcm_af43_finite3(ew)) {
            return af43_own_failed(4u);
        }
    } else if (mode==1u) {
        if (!qcm_af43_finite(scene30_y)) { return af43_own_failed(4u); }
        precise float3 difference = cur.rgb+((float3)(-1.0));
        precise float3 weighted = wc*difference;
        precise float3 factor = weighted+((float3)(1.0));
        value.rgb=factor*prev.rgb;
        precise float3 scaled_e = scene30_y*cur.e;
        precise float3 ed = scaled_e+((float3)(-1.0));
        precise float3 ew = ed*we;
        precise float3 ef = ew+((float3)(1.0));
        value.e=ef*prev.e; // no omission just because actual we=0
        if (!qcm_af43_finite3(difference) || !qcm_af43_finite3(weighted)
            || !qcm_af43_finite3(factor) || !qcm_af43_finite3(scaled_e)
            || !qcm_af43_finite3(ed) || !qcm_af43_finite3(ew)
            || !qcm_af43_finite3(ef)) { return af43_own_failed(4u); }
    } else if (mode==2u) {
        if (!all(cur.rgb>=((float3)(0.0)))) { return af43_own_failed(8u); }
        precise float3 root = sqrt(cur.rgb);
        precise float3 centered = root+((float3)(-0.5));
        precise float3 weighted = centered*wc;
        precise float3 q = weighted+((float3)(0.5));
        precise float3 twice = q*((float3)(2.0));
        precise float3 complement = ((float3)(1.0))-twice;
        precise float3 scaled = complement*prev.rgb;
        precise float3 added = scaled+twice;
        value.rgb=added*prev.rgb; // source mode2 has no final square
        if (!qcm_af43_finite3(root) || !qcm_af43_finite3(centered)
            || !qcm_af43_finite3(weighted) || !qcm_af43_finite3(q)
            || !qcm_af43_finite3(twice) || !qcm_af43_finite3(complement)
            || !qcm_af43_finite3(scaled) || !qcm_af43_finite3(added)) {
            return af43_own_failed(4u);
        }
    }
    bool normal_on = lay_bit(flags,8u);
    precise float wn = select(normal_on && lay_bit(flags,25u), weight, 0.0);
    precise float wo = select(normal_on && lay_bit(flags,26u), weight, 0.0);
    precise float wg = select(normal_on && lay_bit(flags,27u), weight, 0.0);
    uint aux = (flags>>2u)&3u;
    if (aux==0u) {
        precise float2 nd = cur.xy-prev.xy; precise float2 nw = wn*nd; value.xy=nw+prev.xy;
        precise float od = cur.o-prev.o; precise float ow = wo*od; value.o=ow+prev.o;
        precise float gd = cur.g-prev.g; precise float gw = wg*gd; value.g=gw+prev.g;
        if (!qcm_af43_finite2(nd) || !qcm_af43_finite2(nw)
            || !qcm_af43_finite(od) || !qcm_af43_finite(ow)
            || !qcm_af43_finite(gd) || !qcm_af43_finite(gw)) {
            return af43_own_failed(4u);
        }
    } else if (aux==1u) {
        precise float2 nw = wn*cur.xy; value.xy=nw+prev.xy;
        precise float minimum = min(prev.o,cur.o);
        precise float od = minimum-prev.o; precise float ow = od*wo; value.o=ow+prev.o;
        // A2946-2967. Every fit operation still executes when wg==0.
        precise float sum = cur.g+prev.g;
        precise float a = sum*asfloat(0x3f99bfd7u);
        precise float previous_square = prev.g*prev.g;
        precise float current_square = cur.g*cur.g;
        precise float squares = current_square+previous_square;
        precise float q = squares*asfloat(0x3f28a958u);
        precise float product = cur.g*prev.g;
        precise float p = product*asfloat(0x3e60fc2fu);
        precise float n0 = asfloat(0xbf09b1b8u)-p;
        precise float n1 = n0+a;
        precise float numerator = n1-q;
        precise float da = sum*asfloat(0x3dd37868u);
        precise float dq = squares*asfloat(0x3e821944u);
        precise float dp = product*asfloat(0x3f788840u);
        precise float d0 = 1.0-dp;
        precise float d1 = d0-da;
        precise float denominator = d1+dq;
        if (!qcm_af43_finite2(nw) || !qcm_af43_finite(od)
            || !qcm_af43_finite(ow) || !qcm_af43_finite(sum)
            || !qcm_af43_finite(a) || !qcm_af43_finite(previous_square)
            || !qcm_af43_finite(current_square) || !qcm_af43_finite(squares)
            || !qcm_af43_finite(q) || !qcm_af43_finite(product)
            || !qcm_af43_finite(p) || !qcm_af43_finite(n0)
            || !qcm_af43_finite(n1) || !qcm_af43_finite(numerator)
            || !qcm_af43_finite(da) || !qcm_af43_finite(dq)
            || !qcm_af43_finite(dp) || !qcm_af43_finite(d0)
            || !qcm_af43_finite(d1) || !qcm_af43_finite(denominator)) {
            return af43_own_failed(4u);
        }
        if (denominator==0.0) { return af43_own_failed(8u); }
        precise float ratio = numerator/denominator;
        if (!qcm_af43_finite(ratio)) { return af43_own_failed(4u); }
        precise float fit = saturate(ratio);
        precise float gd = fit-prev.g; precise float gw = gd*wg; value.g=gw+prev.g;
        if (!qcm_af43_finite(gd) || !qcm_af43_finite(gw)) {
            return af43_own_failed(4u);
        }
    } else if (aux==2u) {
        precise float2 nw = wn*cur.xy; value.xy=nw+prev.xy;
        precise float minimum = min(prev.o,cur.o);
        precise float od = minimum-prev.o; precise float ow = od*wo; value.o=ow+prev.o;
        precise float gd = cur.g-prev.g; precise float gw = wg*gd; value.g=gw+prev.g;
        if (!qcm_af43_finite2(nw) || !qcm_af43_finite(od)
            || !qcm_af43_finite(ow) || !qcm_af43_finite(gd)
            || !qcm_af43_finite(gw)) { return af43_own_failed(4u); }
    }
    if (!af43_own_value_finite(value)) { return af43_own_failed(4u); }
    return af43_OwnLayerResult_make(value,1u,0u);
}


// Source UV/tint and own C/S/G/GA/o + projected mode/aux fold.
// Source A1072-1176/1587-1590/1966-2027: bounded actual EXEC9/22 and FLAGS28/11 domain.
// Cache is original seed0 carried through every A3058 exit, not an authored result.
struct af43_OwnWeightResult { float value; uint computed; uint issues; };
af43_OwnWeightResult af43_OwnWeightResult_make(float value, uint computed, uint issues) { af43_OwnWeightResult result_struct = {value, computed, issues}; return result_struct; }
af43_OwnWeightResult af43_own_weight_failed(uint issues) {
    return af43_OwnWeightResult_make(0.0,0u,issues);
}
af43_OwnWeightResult af43_own_gate_weight(Surface s, uint4 words, uint k, float gate) {
    // EXEC24/25/26 consume their independent draw scope in the UV producer.
    // Unconsumed word bits are not a captured-instance qualification tuple.
    if (k>2u || lay_bit(words.y,9u) || lay_bit(words.y,22u) || lay_bit(words.x,28u)
        || (k>0u && lay_bit(words.x,11u))) { return af43_own_weight_failed(32u); }
    precise float colour = 1.0;
    uint selector = (words.x>>4u)&7u;
    if (selector==4u) {
        switch (k) { case 0u: {colour=s.color.x; break; } case 1u: {colour=s.color.y; break; } default: {colour=s.color.z; break; } }
    } else {
        switch (selector) { case 0u: {colour=s.color.x; break; } case 1u: {colour=s.color.y; break; }
            case 2u: {colour=s.color.z; break; } case 3u: {colour=s.color.w; break; } default: { break; } }
    }
    if (!qcm_af43_finite(gate) || !qcm_af43_finite(colour)) { return af43_own_weight_failed(4u); }
    precise float value = gate*colour; // A1133, before the original active test and later Mask sample.
    if (!qcm_af43_finite(value)) { return af43_own_weight_failed(4u); }
    return af43_OwnWeightResult_make(value,1u,0u);
}
af43_OwnWeightResult af43_own_mask_weight(float gate_weight, float mask, uint flags) {
    if (!qcm_af43_finite(gate_weight) || !qcm_af43_finite(mask)) { return af43_own_weight_failed(4u); }
    precise float sampled_mask = select(lay_bit(flags,23u), select(mask>asfloat(0x3f008081u), 1.0, 0.0), mask);
    precise float value = sampled_mask*gate_weight; // SSA %1517 at A2020: original Mask then Gate/COLOR product.
    if (!qcm_af43_finite(value)) { return af43_own_weight_failed(4u); }
    return af43_OwnWeightResult_make(value,1u,0u);
}

// Native Gate/Mask and bounded actual-domain weight now execute; coverage/frame/Side/luma/lighting/RT remain incomplete.
// Own af43 PS A512..531 / A3405..3443; bounded finite preview geometry.
// This function does not qualify the original sample-interpolated VS outputs.
struct af43_OwnFrameResult {
    float3 world;
    uint computed;
    uint issues;
};
af43_OwnFrameResult af43_OwnFrameResult_make(float3 world, uint computed, uint issues) { af43_OwnFrameResult result_struct = {world, computed, issues}; return result_struct; }
af43_OwnFrameResult af43_own_frame_failed(uint issues) {
    return af43_OwnFrameResult_make(((float3)(0.0)),0u,issues);
}
af43_OwnFrameResult af43_own_normal_frame(float2 ga, float3 raw_n, float4 tangent, uint front_facing, uint r8_y, uint3 geometry_gate) {
    uint gate_issues = qcm_af43_gate(geometry_gate,1u);
    if (gate_issues!=0u) { return af43_own_frame_failed(gate_issues); }
    if (front_facing>1u) { return af43_own_frame_failed(8u); }
    if (!qcm_af43_finite2(ga) || !qcm_af43_finite3(raw_n)
        || !qcm_af43_finite3(tangent.xyz) || !qcm_af43_finite(tangent.w)) {
        return af43_own_frame_failed(4u);
    }
    // A512..531: face sign only multiplies N. Cross uses the raw, unflipped N.
    precise float face_sign = select(front_facing==1u, 1.0, -1.0);
    precise float3 face_n = raw_n*face_sign;
    precise float cross_x = raw_n.y*tangent.z-raw_n.z*tangent.y;
    precise float cross_y = raw_n.z*tangent.x-raw_n.x*tangent.z;
    precise float cross_z = raw_n.x*tangent.y-raw_n.y*tangent.x;
    precise float3 raw_b = float3(cross_x*tangent.w, cross_y*tangent.w, cross_z*tangent.w);
    // A3405..3412: own 0.6 polynomial followed by the first Rsqrt.
    precise float ga_square = dot(ga,ga);
    precise float scaled_square = ga_square*asfloat(0x3f19999au);
    precise float z = 1.0-scaled_square;
    precise float local_square = dot(float3(ga, z),float3(ga, z));
    if (!qcm_af43_finite3(face_n) || !qcm_af43_finite3(raw_b)
        || !qcm_af43_finite(ga_square) || !qcm_af43_finite(z)
        || !qcm_af43_finite(local_square)) { return af43_own_frame_failed(4u); }
    if (local_square<=0.0) { return af43_own_frame_failed(8u); }
    precise float local_inverse = rsqrt(local_square);
    precise float local_x = local_inverse*ga.x;
    precise float local_y = local_inverse*ga.y;
    precise float local_z = z*local_inverse;
    // A3413..3423: R8.y bit12 flips T/B only on a back face, never N again.
    precise float tb_sign = select(face_sign<0.0 && (r8_y&4096u)!=0u, -1.0, 1.0);
    precise float3 adjusted_t = tb_sign*tangent.xyz;
    precise float3 adjusted_b = tb_sign*raw_b;
    // A3424..3438: T*x + N*z first, then add B*y; no basis normalization.
    precise float3 from_n = local_z*face_n;
    precise float3 from_t = local_x*adjusted_t;
    precise float3 t_plus_n = from_t+from_n;
    precise float3 from_b = local_y*adjusted_b;
    precise float3 world = t_plus_n+from_b;
    precise float world_square = dot(world,world);
    if (!qcm_af43_finite(local_inverse) || !qcm_af43_finite3(float3(local_x, local_y, local_z))
        || !qcm_af43_finite3(adjusted_t) || !qcm_af43_finite3(adjusted_b)
        || !qcm_af43_finite3(from_n) || !qcm_af43_finite3(from_t)
        || !qcm_af43_finite3(t_plus_n) || !qcm_af43_finite3(from_b)
        || !qcm_af43_finite3(world) || !qcm_af43_finite(world_square)) {
        return af43_own_frame_failed(4u);
    }
    if (world_square<=0.0) { return af43_own_frame_failed(8u); }
    // A3439..3443: the second Rsqrt is required after the frame combination.
    precise float world_inverse = rsqrt(world_square);
    precise float3 result = world*world_inverse;
    if (!qcm_af43_finite(world_inverse) || !qcm_af43_finite3(result)) {
        return af43_own_frame_failed(4u);
    }
    return af43_OwnFrameResult_make(result,1u,0u);
}

SurfaceLitAttributes af43_source_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    uint count = params.af43_runtime_count;
    uint tags = select(engine_source_record_validated(), 0u, 1u)
        | select(af43_layer_sources(false), 0u, 1u)
        | qcm_af43_gate(params.af43_runtime_gate, 1u)
        | qcm_af43_gate(params.af43_vertex_uv_gate, 1u)
        | qcm_af43_gate(params.af43_sampler_gate, 1u)
        | qcm_af43_gate(params.af43_color_gate, 1u);
    qcm_af43_UvTint uv0 = qcm_af43_UvTint_make(((float2)(0.0)),((float3)(0.0)),0u,1u);
    qcm_af43_UvTint uv1 = uv0;
    qcm_af43_UvTint uv2 = uv0;
    // Each selected original pure UV/tint producer is called exactly once.
    if (count >= 1u && count <= 3u) {
        uv0 = qcm_af43_uv_tint(params.constant_registers[85],params.constant_registers[86],params.constant_registers[88],
            params.constant_registers[89],params.constant_registers[91],params.constant_registers[95],s.uv,
            qcm_af43_Runtime_make(params.af43_l0_scope_flags,params.af43_l0_tint_word,
                params.af43_l0_uv_word,params.af43_l0_frame_word,params.af43_time504_w));
    }
    if (count >= 2u && count <= 3u) {
        uv1 = qcm_af43_uv_tint(params.constant_registers[96],params.constant_registers[97],params.constant_registers[99],
            params.constant_registers[100],params.constant_registers[102],params.constant_registers[106],s.uv,
            qcm_af43_Runtime_make(params.af43_l1_scope_flags,params.af43_l1_tint_word,
                params.af43_l1_uv_word,params.af43_l1_frame_word,params.af43_time504_w));
    }
    if (count == 3u) {
        uv2 = qcm_af43_uv_tint(params.constant_registers[107],params.constant_registers[108],params.constant_registers[110],
            params.constant_registers[111],params.constant_registers[113],params.constant_registers[117],s.uv,
            qcm_af43_Runtime_make(params.af43_l2_scope_flags,params.af43_l2_tint_word,
                params.af43_l2_uv_word,params.af43_l2_frame_word,params.af43_time504_w));
    }
    // Fine preview derivatives execute before any varying failure or texture rejection.
    // These are labelled preview implicit-footprint substitutes, not recovered native quads.
    precise float2 dx0 = ddx(uv0.uv); precise float2 dy0 = ddy(uv0.uv);
    precise float2 dx1 = ddx(uv1.uv); precise float2 dy1 = ddy(uv1.uv);
    precise float2 dx2 = ddx(uv2.uv); precise float2 dy2 = ddy(uv2.uv);
    precise float2 primary_dx = ddx(s.uv); precise float2 primary_dy = ddy(s.uv);
    LayLayer acc = LayLayer_make(((float3)(0.0)),0.0,0.0,((float2)(0.0)),0.0,((float3)(0.0)));
    bool samples_valid = true;
    bool selected_valid = count>=1u && count<=3u && float(count)<=params.layer_count
        && params.transmission_on==0u && params.rim_on==0u
        && params.ps582_normal_frame==0u && params.ps582_e_enable==0u;
    selected_valid=selected_valid && uv0.computed==1u && uv0.issues==0u;
    if (count>=2u) { selected_valid=selected_valid && uv1.computed==1u && uv1.issues==0u; }
    if (count==3u) { selected_valid=selected_valid && uv2.computed==1u && uv2.issues==0u; }
    // The literal old coverage preview stays at its original CPU-derived UV.
    precise float opacity = sample_l0_opacity_mask(s.uv*params.l0_uv.xy+params.l0_uv.zw).r;

    if (count > 0u) {
        precise float gate = sample_af43_l0_gate_grad(s.uv,primary_dx,primary_dy).r;
        af43_OwnWeightResult gate_weight = af43_own_gate_weight(s,params.constant_registers[85],0u,gate);
        samples_valid=samples_valid && gate_weight.computed==1u && gate_weight.issues==0u;
        // First layer bypasses Mask and cutoff, but original Gate/COLOR executes first.
        if (lay_layer_active(params.constant_registers[85])) {
            precise float4 colour = ((float4)(0.0));
            precise float4 tint_mask = ((float4)(1.0));
            precise float4 normal = ((float4)(0.0));
            // Own sampled subset A2358→A2373→A2559: C then tint mask then N.
            // Actual admitted FLAGS9 clear: the original E sample branch is absent.
            if (lay_bit(params.constant_registers[85].x,7u)) { colour=sample_af43_l0_color_grad(uv0.uv,dx0,dy0); }
            if (lay_bit(params.constant_registers[85].x,12u)) { tint_mask=sample_af43_l0_tint_grad(uv0.uv,dx0,dy0); }
            if (lay_bit(params.constant_registers[85].x,8u)) { normal=sample_af43_l0_normal_grad(uv0.uv,dx0,dy0); }
            samples_valid=samples_valid && af43_finite4(colour) && af43_finite4(tint_mask) && af43_finite4(normal);
            af43_OwnLayerResult local = af43_own_layer_local(params.constant_registers[85],params.constant_registers[86],
                params.constant_registers[88],params.constant_registers[89],colour,normal,tint_mask,uv0.tint);
            bool local_ready = local.computed==1u && local.issues==0u;
            samples_valid=samples_valid && local_ready;
            if (local_ready) {
                acc=local.value;
            }
        }
    }

    if (count > 1u) {
        precise float gate = sample_af43_l1_gate_grad(s.uv,primary_dx,primary_dy).r;
        af43_OwnWeightResult gate_weight = af43_own_gate_weight(s,params.constant_registers[96],1u,gate);
        samples_valid=samples_valid && gate_weight.computed==1u && gate_weight.issues==0u;
        if (lay_layer_active(params.constant_registers[96])) {
            af43_OwnWeightResult masked_weight = gate_weight;
            if (lay_bit(params.constant_registers[96].x,10u)) {
                precise float mask = sample_af43_l1_mask_grad(uv1.uv,dx1,dy1).r;
                if (gate_weight.computed==1u && gate_weight.issues==0u) {
                    masked_weight=af43_own_mask_weight(gate_weight.value,mask,params.constant_registers[96].x);
                }
            }
            precise float weight = masked_weight.value;
            samples_valid=samples_valid && masked_weight.computed==1u && masked_weight.issues==0u;
            if (masked_weight.computed==1u && masked_weight.issues==0u
                && weight >= asfloat(0x3b808081u)) {
            precise float4 colour = ((float4)(0.0));
            precise float4 tint_mask = ((float4)(1.0));
            precise float4 normal = ((float4)(0.0));
            // Own sampled subset A2358→A2373→A2559: C then tint mask then N.
            // Actual admitted FLAGS9 clear: the original E sample branch is absent.
            if (lay_bit(params.constant_registers[96].x,7u)) { colour=sample_af43_l1_color_grad(uv1.uv,dx1,dy1); }
            if (lay_bit(params.constant_registers[96].x,12u)) { tint_mask=sample_af43_l1_tint_grad(uv1.uv,dx1,dy1); }
            if (lay_bit(params.constant_registers[96].x,8u)) { normal=sample_af43_l1_normal_grad(uv1.uv,dx1,dy1); }
            samples_valid=samples_valid && af43_finite4(colour) && af43_finite4(tint_mask) && af43_finite4(normal);
            af43_OwnLayerResult local = af43_own_layer_local(params.constant_registers[96],params.constant_registers[97],
                params.constant_registers[99],params.constant_registers[100],colour,normal,tint_mask,uv1.tint);
            bool local_ready = local.computed==1u && local.issues==0u;
            samples_valid=samples_valid && local_ready;
            if (local_ready) {
                af43_OwnLayerResult folded = af43_own_layer_fold(acc,local.value,params.constant_registers[96].x,
                    weight,params.emissive_blend_scale);
                bool fold_ready = folded.computed==1u && folded.issues==0u;
                samples_valid=samples_valid && fold_ready;
                if (fold_ready) { acc=folded.value; }
            }
            }
        }
    }

    if (count > 2u) {
        precise float gate = sample_af43_l2_gate_grad(s.uv,primary_dx,primary_dy).r;
        af43_OwnWeightResult gate_weight = af43_own_gate_weight(s,params.constant_registers[107],2u,gate);
        samples_valid=samples_valid && gate_weight.computed==1u && gate_weight.issues==0u;
        if (lay_layer_active(params.constant_registers[107])) {
            af43_OwnWeightResult masked_weight = gate_weight;
            if (lay_bit(params.constant_registers[107].x,10u)) {
                precise float mask = sample_af43_l2_mask_grad(uv2.uv,dx2,dy2).r;
                if (gate_weight.computed==1u && gate_weight.issues==0u) {
                    masked_weight=af43_own_mask_weight(gate_weight.value,mask,params.constant_registers[107].x);
                }
            }
            precise float weight = masked_weight.value;
            samples_valid=samples_valid && masked_weight.computed==1u && masked_weight.issues==0u;
            if (masked_weight.computed==1u && masked_weight.issues==0u
                && weight >= asfloat(0x3b808081u)) {
            precise float4 colour = ((float4)(0.0));
            precise float4 tint_mask = ((float4)(1.0));
            precise float4 normal = ((float4)(0.0));
            // Own sampled subset A2358→A2373→A2559: C then tint mask then N.
            // Actual admitted FLAGS9 clear: the original E sample branch is absent.
            if (lay_bit(params.constant_registers[107].x,7u)) { colour=sample_af43_l2_color_grad(uv2.uv,dx2,dy2); }
            if (lay_bit(params.constant_registers[107].x,12u)) { tint_mask=sample_af43_l2_tint_grad(uv2.uv,dx2,dy2); }
            if (lay_bit(params.constant_registers[107].x,8u)) { normal=sample_af43_l2_normal_grad(uv2.uv,dx2,dy2); }
            samples_valid=samples_valid && af43_finite4(colour) && af43_finite4(tint_mask) && af43_finite4(normal);
            af43_OwnLayerResult local = af43_own_layer_local(params.constant_registers[107],params.constant_registers[108],
                params.constant_registers[110],params.constant_registers[111],colour,normal,tint_mask,uv2.tint);
            bool local_ready = local.computed==1u && local.issues==0u;
            samples_valid=samples_valid && local_ready;
            if (local_ready) {
                af43_OwnLayerResult folded = af43_own_layer_fold(acc,local.value,params.constant_registers[107].x,
                    weight,params.emissive_blend_scale);
                bool fold_ready = folded.computed==1u && folded.issues==0u;
                samples_valid=samples_valid && fold_ready;
                if (fold_ready) { acc=folded.value; }
            }
            }
        }
    }

    precise float3 world_n = s.world_normal;
    bool frame_valid = false;
    if (params.af43_frame_mode==0u) {
        // Retain the current source-mode1 generic frame when the own frame is off.
        precise float z = 1.0-0.6000000238418579*dot(acc.xy,acc.xy);
        precise float3 local_n = float3(acc.xy, z);
        precise float n2 = dot(local_n,local_n);
        if (qcm_af43_finite(n2) && n2>0.0) { world_n=mat_apply_normal(s,normalize(local_n),1.0); }
        frame_valid=qcm_af43_finite(n2) && n2>0.0;
    } else if (params.af43_frame_mode==1u) {
        af43_OwnFrameResult own_frame = af43_own_normal_frame(acc.xy,s.raw_world_normal,s.world_tangent,
            select(s.front_facing, 1u, 0u),params.c8.y,params.af43_frame_gate);
        frame_valid=own_frame.computed==1u && own_frame.issues==0u;
        if (frame_valid) { world_n=own_frame.world; }
    }
    precise float3 albedo = acc.rgb*params.color_factor.rgb;
    bool finished_valid = qcm_af43_finite3(albedo) && qcm_af43_finite(acc.s)
        && qcm_af43_finite(acc.g) && qcm_af43_finite2(acc.xy) && qcm_af43_finite(acc.o)
        && qcm_af43_finite3(acc.e) && qcm_af43_finite(opacity)
        && frame_valid && qcm_af43_finite3(world_n);
    a.opacity=opacity;
    a.material_valid=tags==0u && selected_valid && samples_valid && finished_valid;
    // No zero-result fallback: invalid payloads are not assigned to the material.
    // surface_lit rejects after the shared opacity derivative calls, before debug/shade.
    if (a.material_valid) {
        a.albedo=albedo; a.reflectance=acc.s; a.smoothness=acc.g;
        a.normal=world_n; a.occlusion=acc.o; a.emissive=acc.e;
    }
    return a;
}
bool af43_finite4(float4 x) {
    return qcm_af43_finite3(x.xyz) && qcm_af43_finite(x.w);
}
struct af43_SideColourResult {
    LayLayer value; float mask; float g_reference; float g_bias; float g_scale;
    uint computed; uint issues;
};
af43_SideColourResult af43_SideColourResult_make(LayLayer value, float mask, float g_reference, float g_bias, float g_scale, uint computed, uint issues) { af43_SideColourResult result_struct = {value, mask, g_reference, g_bias, g_scale, computed, issues}; return result_struct; }
af43_SideColourResult af43_side_colour_failed(uint issues) {
    return af43_SideColourResult_make(LayLayer_make(((float3)(0.0)),0.0,0.0,
        ((float2)(0.0)),0.0,((float3)(0.0))),0.0,0.0,0.0,0.0,0u,issues);
}

af43_SideColourResult af43_side_colour_local(uint4 words, uint4 r86, uint4 r88, uint4 r89, float4 c, float4 t, float3 source_tint) {
    uint flags = words.x;
    // Actual 217 selected layers have E9 and normal-basis21 clear.
    // This bounded projection never claims the missing E/secondary basis branches.
    if ((flags & ((1u<<9u)|(1u<<21u))) != 0u) { return af43_side_colour_failed(64u); }
    if (!af43_finite4(c) || !af43_finite4(t)
        || !qcm_af43_finite3(source_tint)) { return af43_side_colour_failed(4u); }
    precise float byte_scale = asfloat(0x3b808081u);
    precise float sample_scale = asfloat(0x3b808080u);
    // A2047-2118: unconditional relevant byte and Legacy half decodes.
    // Original Legacy subnormal/native behavior is not captured: use the same
    // explicit normal-or-zero half preview domain as the own UV producer.
    if (!qcm_af43_half_domain(r88.z) || !qcm_af43_half_domain(r88.z>>16u)
        || !qcm_af43_half_domain(r88.w) || !qcm_af43_half_domain(r89.x>>16u)
        || !qcm_af43_half_domain(r89.y) || !qcm_af43_half_domain(r89.x)) {
        return af43_side_colour_failed(16u);
    }
    precise float3 reference = float3(float(r88.y&255u), float((r88.y>>8u)&255u), float((r88.y>>16u)&255u))*byte_scale;
    precise float3 raw_tint = float3(float(r88.x&255u), float((r88.x>>8u)&255u), float((r88.x>>16u)&255u))*byte_scale;
    precise float3 slope = float3(float2(f16tof32((r88.z) & 65535u), f16tof32((r88.z) >> 16u)).x, float2(f16tof32((r88.z) & 65535u), f16tof32((r88.z) >> 16u)).y, float2(f16tof32((r88.w) & 65535u), f16tof32((r88.w) >> 16u)).x);
    precise float g_reference = float2(f16tof32((r89.x) & 65535u), f16tof32((r89.x) >> 16u)).y;
    precise float g_bias = float2(f16tof32((r89.y) & 65535u), f16tof32((r89.y) >> 16u)).x;
    precise float g_scale = float2(f16tof32((r89.x) & 65535u), f16tof32((r89.x) >> 16u)).x;
    if (!qcm_af43_finite3(slope) || !qcm_af43_finite(g_reference)
        || !qcm_af43_finite(g_bias) || !qcm_af43_finite(g_scale)) {
        return af43_side_colour_failed(4u);
    }
    precise float m = select(lay_bit(flags,12u), t.r, 1.0); // A2377-2378
    LayLayer value = LayLayer_make(((float3)(1.0)),asfloat(0x3d11e05fu),
        asfloat(0x3eb33333u),((float2)(0.0)),1.0,((float3)(0.0)));
    if (lay_bit(flags,7u)) {
        precise float s_mul = c.a*float(r86.x&255u);
        precise float s_add = s_mul+float((r86.x>>8u)&255u);
        precise float s0 = s_add*sample_scale; // A2387-2389
        if (!qcm_af43_finite(s_mul) || !qcm_af43_finite(s_add)
            || !qcm_af43_finite(s0)) { return af43_side_colour_failed(4u); }
        if (lay_bit(flags,29u)) {
            // -0 carries a negative int word and would overflow the original sub nsw.
            if (!all(asuint(c.rgb)<((uint3)(0x80000000u)))) {
                return af43_side_colour_failed(8u);
            }
            precise float3 root = af43_own_word_sqrt(c.rgb);
            precise float3 difference = root-reference;
            precise float3 scaled = difference*slope;
            precise float3 remapped = scaled+raw_tint; // A2426-2428: R88.x, NOT source_tint.
            if (!qcm_af43_finite3(root) || !qcm_af43_finite3(difference)
                || !qcm_af43_finite3(scaled) || !qcm_af43_finite3(remapped)) {
                return af43_side_colour_failed(4u);
            }
            precise float3 clamped = saturate(remapped);
            precise float3 square = clamped*clamped;
            precise float3 delta = square-c.rgb;
            precise float3 weighted = delta*m;
            value.rgb=weighted+c.rgb; // original sub -> multiply -> add, no lerp.
            precise float alpha_difference = float(r88.x>>24u)-float(r88.y>>24u);
            precise float alpha_delta = alpha_difference*byte_scale;
            precise float s_offset = s0+alpha_delta;
            if (!qcm_af43_finite(s_offset)) { return af43_side_colour_failed(4u); }
            precise float s_clamped = saturate(s_offset);
            precise float s_difference = s_clamped-s0;
            precise float s_weighted = s_difference*m;
            value.s=s_weighted+s0; // A2444-2450
            if (!qcm_af43_finite3(delta) || !qcm_af43_finite3(weighted)
                || !qcm_af43_finite(s_difference) || !qcm_af43_finite(s_weighted)) {
                return af43_side_colour_failed(4u);
            }
        } else if (lay_bit(flags,31u)) {
            if (!all(source_tint>=((float3)(0.0)))
                || !all(c.rgb>=((float3)(0.0)))) { return af43_side_colour_failed(8u); }
            precise float3 tint_root = sqrt(source_tint);
            precise float3 centered = tint_root+((float3)(-0.5));
            precise float3 weighted = centered*m;
            precise float3 q = weighted+((float3)(0.5));
            precise float3 root = sqrt(c.rgb);
            precise float3 twice = q*((float3)(2.0));
            precise float3 complement = ((float3)(1.0))-twice;
            precise float3 scaled = complement*root;
            precise float3 added = scaled+twice;
            precise float3 shaped = added*root;
            value.rgb=shaped*shaped;
            value.s=s0; // A2457-2489
            if (!qcm_af43_finite3(tint_root) || !qcm_af43_finite3(centered)
                || !qcm_af43_finite3(weighted) || !qcm_af43_finite3(q)
                || !qcm_af43_finite3(root) || !qcm_af43_finite3(twice)
                || !qcm_af43_finite3(complement) || !qcm_af43_finite3(scaled)
                || !qcm_af43_finite3(added) || !qcm_af43_finite3(shaped)) {
                return af43_side_colour_failed(4u);
            }
        } else {
            precise float3 square = source_tint*source_tint;
            precise float3 delta = square+((float3)(-1.0));
            precise float3 weighted = m*delta;
            precise float3 factor = weighted+((float3)(1.0));
            value.rgb=factor*c.rgb;
            value.s=s0; // A2493-2507
            if (!qcm_af43_finite3(square) || !qcm_af43_finite3(delta)
                || !qcm_af43_finite3(weighted) || !qcm_af43_finite3(factor)) {
                return af43_side_colour_failed(4u);
            }
        }
    }
    if (!af43_own_value_finite(value)) { return af43_side_colour_failed(4u); }
    return af43_SideColourResult_make(value,m,g_reference,g_bias,g_scale,1u,0u);
}

af43_OwnLayerResult af43_side_normal_local(uint4 words, uint4 r86, float4 n, af43_SideColourResult colour) {
    if (colour.computed!=1u || colour.issues!=0u) { return af43_own_failed(colour.issues|32u); }
    if (!af43_finite4(n)) { return af43_own_failed(4u); }
    uint flags = words.x; precise float sample_scale = asfloat(0x3b808080u);
    LayLayer value = colour.value; precise float m = colour.mask;
    precise float g_reference = colour.g_reference; precise float g_bias = colour.g_bias; precise float g_scale = colour.g_scale;
    if (lay_bit(flags,8u)) {
        precise float strength = float((r86.y>>16u)&255u)*sample_scale;
        precise float g_mul = n.r*float(r86.y&255u);
        precise float g_add = g_mul+float((r86.y>>8u)&255u);
        precise float g0 = g_add*sample_scale;
        precise float center_g = n.g+(-0.5);
        precise float center_a = n.a+(-0.5);
        precise float scaled_g = center_g*strength;
        precise float scaled_a = center_a*strength;
        precise float offset_g = scaled_g+0.5;
        precise float offset_a = scaled_a+0.5;
        precise float twice_g = offset_g*2.0;
        precise float u = twice_g+(-1.0);
        precise float twice_a = offset_a*2.0;
        precise float v = twice_a+(-1.0);
        precise float sum = u+v;
        precise float a = sum*0.5;
        precise float difference = u-v;
        precise float b = difference*0.5;
        precise float z0 = 1.0-abs(a);
        precise float z = z0-abs(b);
        precise float length2 = dot(float3(a, b, z),float3(a, b, z));
        if (!qcm_af43_finite(g_mul) || !qcm_af43_finite(g_add)
            || !qcm_af43_finite(g0) || !qcm_af43_finite(center_g)
            || !qcm_af43_finite(center_a) || !qcm_af43_finite(scaled_g)
            || !qcm_af43_finite(scaled_a) || !qcm_af43_finite(offset_g)
            || !qcm_af43_finite(offset_a) || !qcm_af43_finite(twice_g)
            || !qcm_af43_finite(twice_a) || !qcm_af43_finite(u)
            || !qcm_af43_finite(v) || !qcm_af43_finite(sum)
            || !qcm_af43_finite(difference) || !qcm_af43_finite(a)
            || !qcm_af43_finite(b) || !qcm_af43_finite(z0)
            || !qcm_af43_finite(z) || !qcm_af43_finite(length2)) {
            return af43_own_failed(4u);
        }
        if (!(length2>0.0)) { return af43_own_failed(8u); }
        precise float inverse_length = rsqrt(length2);
        precise float x = a*inverse_length;
        precise float y = b*inverse_length;
        if (!qcm_af43_finite(inverse_length) || !qcm_af43_finite(x)
            || !qcm_af43_finite(y)) { return af43_own_failed(4u); }
        value.g=g0;
        if (lay_bit(flags,30u)) {
            precise float g_difference = g0-g_reference;
            precise float g_scaled = g_difference*g_scale;
            precise float g_offset = g_scaled+g_bias;
            if (!qcm_af43_finite(g_difference) || !qcm_af43_finite(g_scaled)
                || !qcm_af43_finite(g_offset)) { return af43_own_failed(4u); }
            precise float g_clamped = saturate(g_offset);
            precise float g_delta = g_clamped-g0;
            precise float g_weighted = g_delta*m;
            value.g=g_weighted+g0;
            if (!qcm_af43_finite(g_delta) || !qcm_af43_finite(g_weighted)) {
                return af43_own_failed(4u);
            }
        }
        // A2611-2613, after G's remap/phi: basis21 clear is [1,0;0,1].
        value.xy=float2(dot(float2(x, y),float2(1.0, 0.0)), dot(float2(x, y),float2(0.0, 1.0)));
        value.o=n.b;
    }
    // Actual FLAGS9 clear reaches original E phi 0; no fabricated E input.
    if (!af43_own_value_finite(value)) { return af43_own_failed(4u); }
    return af43_OwnLayerResult_make(value,1u,0u);
}
// Original prior+first reference. Scene fields/SH are raw semantic inputs, never a finished seed.
qcm_af43_OriginalDualOutput af43_original_light(Surface s, qcm_af43_SurfaceSplit surface, qcm_af43_SideValues side_values, float scalar5421, float coverage3545, float3 emissive3538, qcm_af43_CachePair cache, qcm_af43_WordScalar exec_lane, qcm_af43_PriorAAPair aa, float3 face_n, float3 world_n, float3 negative_view, qcm_af43_ViewFrame vf, float3 relative_world, float ndv_dx, float ndv_dy, bool producer_valid) {
    qcm_af43_OriginalDualOutput r = qcm_af43_OriginalDualOutput_make(((float4)(0.0)),((float4)(0.0)),0u,0u);
    r.issues=qcm_af43_gate(params.af43_light_runtime_gate,1u)
        |qcm_af43_gate(params.af43_sh_gate,1u)|qcm_af43_gate(params.af43_entity_gate,1u);
    if (r.issues!=0u) {return r;}
    if (!producer_valid) {r.issues=32u;return r;}
    if ((params.c8.z&1048576u)!=0u || params.af43_light_target>1u) {
        r.issues=64u;return r;
    }
    // All current own accepted first layers set original coverage1. No editable coverage or cache.
    qcm_af43_WordScalar lobe = qcm_af43_lobe_no_material_environment(cache,params.af43_instance_environment_index,
        relative_world,params.af43_scene726_xy,params.af43_scene724_x,params.af43_light_runtime_gate);
    float3 sh[9] = {params.af43_sh_c0, params.af43_sh_c1, params.af43_sh_c2, params.af43_sh_c3, params.af43_sh_c4, params.af43_sh_c5, params.af43_sh_c6, params.af43_sh_c7, params.af43_sh_c8};
    // VS normals are unflipped; PS face_n retains the front-face sign independently.
    // Current normal730/768 is preview geometry, not native vertex interpolation.
    precise float3 vertex_n = face_n*select(s.front_facing, 1.0, -1.0);
    qcm_af43_VertexPrior vertex = qcm_af43_vs_semantic_prior(sh,vertex_n,vertex_n,
        params.af43_vs_orientation499,params.af43_vs_selfvis160,params.af43_vs_quaternion337,
        params.af43_vs_instance1063,params.af43_vs_scene392_x,params.af43_vs_scene403_x,
        params.af43_sh_gate,params.af43_aa_gate);
    if (vertex.computed!=1u || vertex.issues!=0u) {r.issues=vertex.issues|32u;return r;}
    if (!qcm_af43_finite(params.af43_camera5_x)) {r.issues=4u;return r;}
    // A914..942 plus no-MS classification A3649. Existing scene24.low5==0 proves mono=false.
    uint class3649 = select(params.af43_camera5_x!=0.0, 64u, 0u)
        |select(vertex.irradz6.x<=-0.0, 256u, 0u);
    qcm_af43_SideResult side = qcm_af43_SideResult_make(side_values,1u,0u);
    qcm_af43_ProcessedMaterial m = qcm_af43_pack_first_processed(world_n,surface,side,scalar5421,coverage3545,
        exec_lane,lobe,class3649,aa.aa6153,params.af43_light_runtime_gate);
    // Raw class-header, decal, environment/weather domain is still guarded by the actual Side caller.
    qcm_af43_MediumPayload medium = qcm_af43_medium_payload(surface.medium3598,coverage3545,s.fragment_position.w,
        params.af43_light_camera8_z,params.af43_light_scene133_z,params.af43_light_scene273_xy,
        0.0,surface.diffuse3564,params.af43_light_runtime_gate,params.af43_light_runtime_gate);
    if (medium.computed!=1u || medium.issues!=0u) {r.issues=medium.issues|32u;return r;}
    qcm_af43_PriorInterpolants interp = qcm_af43_PriorInterpolants_make(vertex.irradz6,vertex.highlight7,vertex.selfvis8,
        vertex.selfvis9_x,vertex.selfvis11_x,select(s.front_facing, 1.0, -1.0),params.af43_sh_gate);
    qcm_af43_PriorBaseScene base_scene = qcm_af43_PriorBaseScene_make(params.af43_light_mode42_y,
        params.af43_light_scene30_x,params.af43_light_scene30_y,params.af43_light_scene30_w,
        params.af43_scene724_x,params.af43_light_scene724_w,params.af43_light_runtime_gate);
    qcm_af43_PriorPolicy policy = qcm_af43_PriorPolicy_make(params.af43_light_scene234_x,params.af43_light_scene235_y,
        params.af43_light_scene383_zw,params.af43_light_scene384,((uint2)(0u)),s.sample_index,
        params.af43_light_runtime_gate,((uint3)(0u)));
    qcm_af43_PriorEntity entity = qcm_af43_PriorEntity_make(params.af43_light_entity08,params.af43_light_entity20_index,
        params.af43_light_entity32,params.af43_light_entity48,params.af43_light_bone0,
        params.af43_light_bone16,params.af43_entity_gate);
    qcm_af43_PriorSeedScene seed_scene = qcm_af43_PriorSeedScene_make(relative_world,params.af43_light_scene196,
        params.af43_light_scene8,params.af43_light_scene7,ndv_dx,ndv_dy,
        params.af43_light_runtime_gate,params.af43_aa_gate);
    // Own global t31 BA and conditional t32 RGB are actually sampled by the original callee.
    qcm_af43_PriorSeed seed = qcm_af43_prior_environment_unbuffered(params.c8.z,m,aa,surface.diffuse3564,
        emissive3538,face_n,vf,interp,base_scene,policy,entity,seed_scene,
        af43_brdf_energy_texture,af43_thin_film_texture,af43_brdf_energy_sampler,
        params.af43_light_runtime_gate,af43_global_source_tags(),params.af43_sampler_gate);
    if (seed.computed!=1u || seed.issues!=0u) {r.issues=seed.issues|32u;return r;}
    qcm_af43_FirstLightFields light = qcm_af43_first_scene_fields(params.af43_light_scene82,params.af43_light_scene83,
        params.af43_light_scene84,params.af43_light_scene85_x,params.af43_light_scene85_z,
        params.af43_light_scene30_x,params.af43_scene724_x);
    qcm_af43_FirstAccumulated first = qcm_af43_first_accumulate_unbuffered(seed.seed9439,m,vf,negative_view,
        light,params.c8.y,seed.spectral9445,af43_brdf_energy_texture,af43_thin_film_texture,
        af43_brdf_energy_sampler,af43_global_source_tags(),params.af43_sampler_gate,
        params.af43_light_runtime_gate,params.af43_light_runtime_gate);
    qcm_af43_AfterLocalLights after = qcm_af43_no_local_lights(first,params.af43_light_scene71_x,params.af43_light_runtime_gate);
    // Original2436==0 is a proved carry under retained C8.bit30clear, not an editable result.
    return qcm_af43_output_nonmono(after,surface.diffuse3564,params.af43_light_instance4_gain,
        class3649,0.0,medium,params.c8.z,params.af43_light_runtime_gate,params.af43_light_runtime_gate);
}

SurfaceLitAttributes af43_side_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    uint count = params.af43_runtime_count;
    uint tags = select(engine_source_record_validated(), 0u, 1u)
        | select(af43_layer_sources(false), 0u, 1u)
        | qcm_af43_gate(params.af43_runtime_gate, 1u)
        | qcm_af43_gate(params.af43_vertex_uv_gate, 1u)
        | qcm_af43_gate(params.af43_sampler_gate, 1u)
        | qcm_af43_gate(params.af43_color_gate, 1u)
        | select(af43_layer_sources(true), 0u, 1u)
        | qcm_af43_gate(params.af43_selected_colour_gate, 1u)
        | qcm_af43_gate(params.af43_scene_domain_gate, 1u)
        | qcm_af43_gate(params.af43_aa_gate, 1u);
    qcm_af43_UvTint uv0 = qcm_af43_UvTint_make(((float2)(0.0)),((float3)(0.0)),0u,1u);
    qcm_af43_UvTint uv1 = uv0;
    qcm_af43_UvTint uv2 = uv0;
    // Each selected original pure UV/tint producer is called exactly once.
    if (count >= 1u && count <= 3u) {
        uv0 = qcm_af43_uv_tint(params.constant_registers[85],params.constant_registers[86],params.constant_registers[88],
            params.constant_registers[89],params.constant_registers[91],params.constant_registers[95],s.uv,
            qcm_af43_Runtime_make(params.af43_l0_scope_flags,params.af43_l0_tint_word,
                params.af43_l0_uv_word,params.af43_l0_frame_word,params.af43_time504_w));
    }
    if (count >= 2u && count <= 3u) {
        uv1 = qcm_af43_uv_tint(params.constant_registers[96],params.constant_registers[97],params.constant_registers[99],
            params.constant_registers[100],params.constant_registers[102],params.constant_registers[106],s.uv,
            qcm_af43_Runtime_make(params.af43_l1_scope_flags,params.af43_l1_tint_word,
                params.af43_l1_uv_word,params.af43_l1_frame_word,params.af43_time504_w));
    }
    if (count == 3u) {
        uv2 = qcm_af43_uv_tint(params.constant_registers[107],params.constant_registers[108],params.constant_registers[110],
            params.constant_registers[111],params.constant_registers[113],params.constant_registers[117],s.uv,
            qcm_af43_Runtime_make(params.af43_l2_scope_flags,params.af43_l2_tint_word,
                params.af43_l2_uv_word,params.af43_l2_frame_word,params.af43_time504_w));
    }
    // Fine preview derivatives execute before any varying failure or texture rejection.
    // These are labelled preview implicit-footprint substitutes, not recovered native quads.
    precise float2 dx0 = ddx(uv0.uv); precise float2 dy0 = ddy(uv0.uv);
    precise float2 dx1 = ddx(uv1.uv); precise float2 dy1 = ddy(uv1.uv);
    precise float2 dx2 = ddx(uv2.uv); precise float2 dy2 = ddy(uv2.uv);
    precise float2 primary_dx = ddx(s.uv); precise float2 primary_dy = ddy(s.uv);
    // Original AA raw face normal normalization precedes six coarse derivatives.
    // Current VS N/front and quad are explicitly authored-preview inputs.
    qcm_af43_AANormal aa_normal = qcm_af43_antialias_normal(s.raw_world_normal*select(s.front_facing, 1.0, -1.0));
    precise float3 aa_dx = ddx_coarse(aa_normal.value); precise float3 aa_dy = ddy_coarse(aa_normal.value);
    qcm_af43_SideValues side_acc = qcm_af43_side_zero();
    qcm_af43_CachePair light_cache = qcm_af43_cache_pair_zero();
    qcm_af43_WordScalar light_exec = qcm_af43_WordScalar_make(0.0,1u,0u);
    precise float light_coverage = 0.0;
    LayLayer acc = LayLayer_make(((float3)(0.0)),0.0,0.0,((float2)(0.0)),0.0,((float3)(0.0)));
    bool samples_valid = true;
    bool selected_valid = count>=1u && count<=3u && float(count)<=params.layer_count
        && params.transmission_on==0u && params.rim_on==0u
        && params.ps582_normal_frame==0u && params.ps582_e_enable==0u;
    // Bounded source primitive domain, not forced ready or authored finished values.
    // Bit30 terrain sample is absent in the own151 snapshot; decal needs actual
    // R8.bit29 bypass or original instance165=65535 (scene5 zero alone is insufficient).
    selected_valid=selected_valid && (params.c8.x&1073741824u)==0u
        && ((params.c8.x&536870912u)!=0u || params.af43_instance_decal_index==65535u)
        && (params.af43_scene20_x&48u)==0u && (params.af43_scene24_x&31u)==0u
        && (params.af43_class_header&237632u)==0u
        && params.af43_instance_environment_index==65535u;
    selected_valid=selected_valid && uv0.computed==1u && uv0.issues==0u;
    if (count>=2u) { selected_valid=selected_valid && uv1.computed==1u && uv1.issues==0u; }
    if (count==3u) { selected_valid=selected_valid && uv2.computed==1u && uv2.issues==0u; }
    // The literal old coverage preview stays at its original CPU-derived UV.
    precise float opacity = sample_l0_opacity_mask(s.uv*params.l0_uv.xy+params.l0_uv.zw).r;

    if (count > 0u) {
        precise float gate = sample_af43_l0_gate_grad(s.uv,primary_dx,primary_dy).r;
        af43_OwnWeightResult gate_weight = af43_own_gate_weight(s,params.constant_registers[85],0u,gate);
        samples_valid=samples_valid && gate_weight.computed==1u && gate_weight.issues==0u;
        // First layer bypasses Mask and cutoff, but original Gate/COLOR executes first.
        if (lay_layer_active(params.constant_registers[85])) {
            // Own Side half/byte reloads execute before C/tint/N/Side samples.
            qcm_af43_SideDecoded side_decoded = qcm_af43_side_decode(params.constant_registers[86].z,params.constant_registers[86].w,
                params.constant_registers[87].x,params.constant_registers[87].w,params.constant_registers[90].w,params.constant_registers[93].y);
            precise float4 colour = ((float4)(0.0));
            precise float4 tint_mask = ((float4)(1.0));
            precise float4 normal = ((float4)(0.0));
            // Own sampled subset A2358→A2373→A2559: C then tint mask then N.
            // Actual admitted FLAGS9 clear: the original E sample branch is absent.
            if (lay_bit(params.constant_registers[85].x,7u)) { colour=sample_af43_l0_color_grad(uv0.uv,dx0,dy0); }
            if (lay_bit(params.constant_registers[85].x,12u)) { tint_mask=sample_af43_l0_tint_grad(uv0.uv,dx0,dy0); }
            af43_SideColourResult colour_local = af43_side_colour_local(params.constant_registers[85],params.constant_registers[86],
                params.constant_registers[88],params.constant_registers[89],colour,tint_mask,uv0.tint);
            qcm_af43_WordScalar luma = qcm_af43_colour_luma(colour_local.value.rgb);
            if (lay_bit(params.constant_registers[85].x,8u)) { normal=sample_af43_l0_normal_grad(uv0.uv,dx0,dy0); }
            af43_OwnLayerResult local = af43_side_normal_local(params.constant_registers[85],params.constant_registers[86],normal,colour_local);
            precise float3 side_sample = ((float3)(0.0));
            if ((params.constant_registers[85].x&507904u)!=0u) {
                side_sample=sample_af43_l0_side_grad(uv0.uv,dx0,dy0).rgb;
            }
            qcm_af43_SideResult side_local = qcm_af43_side_local(params.constant_registers[85].x,params.constant_registers[85].x,
                side_decoded,colour_local.value.rgb,luma.value,side_sample);
            bool side_ready = side_decoded.computed==1u && side_decoded.issues==0u
                && luma.computed==1u && luma.issues==0u
                && side_local.computed==1u && side_local.issues==0u;
            samples_valid=samples_valid && side_ready && af43_finite4(colour)
                && af43_finite4(tint_mask) && af43_finite4(normal);
            bool local_ready = local.computed==1u && local.issues==0u;
            samples_valid=samples_valid && local_ready;
            if (local_ready) {
                acc=local.value;
                if (side_ready) { side_acc=side_local.value; }
                if (params.af43_lighting_mode==1u) {
                    qcm_af43_WordScalar own_exec = qcm_af43_exec_flag_local(params.constant_registers[85].y);
                    light_exec=qcm_af43_exec_flag_accepted(light_exec,own_exec,true,params.constant_registers[85].x,gate_weight.value);
                    light_cache=qcm_af43_cache_pair_accepted(light_cache,true,params.constant_registers[85].x,gate_weight.value);
                    light_coverage=1.0; // Original2076 ->2394 accepted first-layer phi.
                    samples_valid=samples_valid && light_exec.computed==1u && light_exec.issues==0u
                        && light_cache.computed==1u && light_cache.issues==0u;
                }
            }
        }
    }

    if (count > 1u) {
        precise float gate = sample_af43_l1_gate_grad(s.uv,primary_dx,primary_dy).r;
        af43_OwnWeightResult gate_weight = af43_own_gate_weight(s,params.constant_registers[96],1u,gate);
        samples_valid=samples_valid && gate_weight.computed==1u && gate_weight.issues==0u;
        if (lay_layer_active(params.constant_registers[96])) {
            // Own Side half/byte reloads execute before C/tint/N/Side samples.
            qcm_af43_SideDecoded side_decoded = qcm_af43_side_decode(params.constant_registers[97].z,params.constant_registers[97].w,
                params.constant_registers[98].x,params.constant_registers[98].w,params.constant_registers[101].w,params.constant_registers[104].y);
            af43_OwnWeightResult masked_weight = gate_weight;
            if (lay_bit(params.constant_registers[96].x,10u)) {
                precise float mask = sample_af43_l1_mask_grad(uv1.uv,dx1,dy1).r;
                if (gate_weight.computed==1u && gate_weight.issues==0u) {
                    masked_weight=af43_own_mask_weight(gate_weight.value,mask,params.constant_registers[96].x);
                }
            }
            precise float weight = masked_weight.value;
            samples_valid=samples_valid && masked_weight.computed==1u && masked_weight.issues==0u;
            if (masked_weight.computed==1u && masked_weight.issues==0u
                && weight >= asfloat(0x3b808081u)) {
            precise float4 colour = ((float4)(0.0));
            precise float4 tint_mask = ((float4)(1.0));
            precise float4 normal = ((float4)(0.0));
            // Own sampled subset A2358→A2373→A2559: C then tint mask then N.
            // Actual admitted FLAGS9 clear: the original E sample branch is absent.
            if (lay_bit(params.constant_registers[96].x,7u)) { colour=sample_af43_l1_color_grad(uv1.uv,dx1,dy1); }
            if (lay_bit(params.constant_registers[96].x,12u)) { tint_mask=sample_af43_l1_tint_grad(uv1.uv,dx1,dy1); }
            af43_SideColourResult colour_local = af43_side_colour_local(params.constant_registers[96],params.constant_registers[97],
                params.constant_registers[99],params.constant_registers[100],colour,tint_mask,uv1.tint);
            qcm_af43_WordScalar luma = qcm_af43_colour_luma(colour_local.value.rgb);
            if (lay_bit(params.constant_registers[96].x,8u)) { normal=sample_af43_l1_normal_grad(uv1.uv,dx1,dy1); }
            af43_OwnLayerResult local = af43_side_normal_local(params.constant_registers[96],params.constant_registers[97],normal,colour_local);
            precise float3 side_sample = ((float3)(0.0));
            if ((params.constant_registers[96].x&507904u)!=0u) {
                side_sample=sample_af43_l1_side_grad(uv1.uv,dx1,dy1).rgb;
            }
            qcm_af43_SideResult side_local = qcm_af43_side_local(params.constant_registers[96].x,params.constant_registers[96].x,
                side_decoded,colour_local.value.rgb,luma.value,side_sample);
            bool side_ready = side_decoded.computed==1u && side_decoded.issues==0u
                && luma.computed==1u && luma.issues==0u
                && side_local.computed==1u && side_local.issues==0u;
            samples_valid=samples_valid && side_ready && af43_finite4(colour)
                && af43_finite4(tint_mask) && af43_finite4(normal);
            bool local_ready = local.computed==1u && local.issues==0u;
            samples_valid=samples_valid && local_ready;
            if (local_ready) {
                af43_OwnLayerResult folded = af43_own_layer_fold(acc,local.value,params.constant_registers[96].x,
                    weight,params.emissive_blend_scale);
                bool fold_ready = folded.computed==1u && folded.issues==0u;
                samples_valid=samples_valid && fold_ready;
                qcm_af43_SideResult folded_side = qcm_af43_side_fold(side_acc,side_local.value,params.constant_registers[96].x,weight);
                bool side_fold_ready = side_ready && folded_side.computed==1u && folded_side.issues==0u;
                samples_valid=samples_valid && side_fold_ready;
                if (fold_ready) { acc=folded.value; }
                if (side_fold_ready) { side_acc=folded_side.value; }
                if (params.af43_lighting_mode==1u) {
                    qcm_af43_WordScalar own_exec = qcm_af43_exec_flag_local(params.constant_registers[96].y);
                    light_exec=qcm_af43_exec_flag_accepted(light_exec,own_exec,false,params.constant_registers[96].x,weight);
                    light_cache=qcm_af43_cache_pair_accepted(light_cache,false,params.constant_registers[96].x,weight);
                    
                    samples_valid=samples_valid && light_exec.computed==1u && light_exec.issues==0u
                        && light_cache.computed==1u && light_cache.issues==0u;
                }
            }
            }
        }
    }

    if (count > 2u) {
        precise float gate = sample_af43_l2_gate_grad(s.uv,primary_dx,primary_dy).r;
        af43_OwnWeightResult gate_weight = af43_own_gate_weight(s,params.constant_registers[107],2u,gate);
        samples_valid=samples_valid && gate_weight.computed==1u && gate_weight.issues==0u;
        if (lay_layer_active(params.constant_registers[107])) {
            // Own Side half/byte reloads execute before C/tint/N/Side samples.
            qcm_af43_SideDecoded side_decoded = qcm_af43_side_decode(params.constant_registers[108].z,params.constant_registers[108].w,
                params.constant_registers[109].x,params.constant_registers[109].w,params.constant_registers[112].w,params.constant_registers[115].y);
            af43_OwnWeightResult masked_weight = gate_weight;
            if (lay_bit(params.constant_registers[107].x,10u)) {
                precise float mask = sample_af43_l2_mask_grad(uv2.uv,dx2,dy2).r;
                if (gate_weight.computed==1u && gate_weight.issues==0u) {
                    masked_weight=af43_own_mask_weight(gate_weight.value,mask,params.constant_registers[107].x);
                }
            }
            precise float weight = masked_weight.value;
            samples_valid=samples_valid && masked_weight.computed==1u && masked_weight.issues==0u;
            if (masked_weight.computed==1u && masked_weight.issues==0u
                && weight >= asfloat(0x3b808081u)) {
            precise float4 colour = ((float4)(0.0));
            precise float4 tint_mask = ((float4)(1.0));
            precise float4 normal = ((float4)(0.0));
            // Own sampled subset A2358→A2373→A2559: C then tint mask then N.
            // Actual admitted FLAGS9 clear: the original E sample branch is absent.
            if (lay_bit(params.constant_registers[107].x,7u)) { colour=sample_af43_l2_color_grad(uv2.uv,dx2,dy2); }
            if (lay_bit(params.constant_registers[107].x,12u)) { tint_mask=sample_af43_l2_tint_grad(uv2.uv,dx2,dy2); }
            af43_SideColourResult colour_local = af43_side_colour_local(params.constant_registers[107],params.constant_registers[108],
                params.constant_registers[110],params.constant_registers[111],colour,tint_mask,uv2.tint);
            qcm_af43_WordScalar luma = qcm_af43_colour_luma(colour_local.value.rgb);
            if (lay_bit(params.constant_registers[107].x,8u)) { normal=sample_af43_l2_normal_grad(uv2.uv,dx2,dy2); }
            af43_OwnLayerResult local = af43_side_normal_local(params.constant_registers[107],params.constant_registers[108],normal,colour_local);
            precise float3 side_sample = ((float3)(0.0));
            if ((params.constant_registers[107].x&507904u)!=0u) {
                side_sample=sample_af43_l2_side_grad(uv2.uv,dx2,dy2).rgb;
            }
            qcm_af43_SideResult side_local = qcm_af43_side_local(params.constant_registers[107].x,params.constant_registers[107].x,
                side_decoded,colour_local.value.rgb,luma.value,side_sample);
            bool side_ready = side_decoded.computed==1u && side_decoded.issues==0u
                && luma.computed==1u && luma.issues==0u
                && side_local.computed==1u && side_local.issues==0u;
            samples_valid=samples_valid && side_ready && af43_finite4(colour)
                && af43_finite4(tint_mask) && af43_finite4(normal);
            bool local_ready = local.computed==1u && local.issues==0u;
            samples_valid=samples_valid && local_ready;
            if (local_ready) {
                af43_OwnLayerResult folded = af43_own_layer_fold(acc,local.value,params.constant_registers[107].x,
                    weight,params.emissive_blend_scale);
                bool fold_ready = folded.computed==1u && folded.issues==0u;
                samples_valid=samples_valid && fold_ready;
                qcm_af43_SideResult folded_side = qcm_af43_side_fold(side_acc,side_local.value,params.constant_registers[107].x,weight);
                bool side_fold_ready = side_ready && folded_side.computed==1u && folded_side.issues==0u;
                samples_valid=samples_valid && side_fold_ready;
                if (fold_ready) { acc=folded.value; }
                if (side_fold_ready) { side_acc=folded_side.value; }
                if (params.af43_lighting_mode==1u) {
                    qcm_af43_WordScalar own_exec = qcm_af43_exec_flag_local(params.constant_registers[107].y);
                    light_exec=qcm_af43_exec_flag_accepted(light_exec,own_exec,false,params.constant_registers[107].x,weight);
                    light_cache=qcm_af43_cache_pair_accepted(light_cache,false,params.constant_registers[107].x,weight);
                    
                    samples_valid=samples_valid && light_exec.computed==1u && light_exec.issues==0u
                        && light_cache.computed==1u && light_cache.issues==0u;
                }
            }
            }
        }
    }

    precise float3 world_n = s.world_normal;
    bool frame_valid = false;
    if (params.af43_frame_mode==0u) {
        // Retain the current source-mode1 generic frame when the own frame is off.
        precise float z = 1.0-0.6000000238418579*dot(acc.xy,acc.xy);
        precise float3 local_n = float3(acc.xy, z);
        precise float n2 = dot(local_n,local_n);
        if (qcm_af43_finite(n2) && n2>0.0) { world_n=mat_apply_normal(s,normalize(local_n),1.0); }
        frame_valid=qcm_af43_finite(n2) && n2>0.0;
    } else if (params.af43_frame_mode==1u) {
        af43_OwnFrameResult own_frame = af43_own_normal_frame(acc.xy,s.raw_world_normal,s.world_tangent,
            select(s.front_facing, 1u, 0u),params.c8.y,params.af43_frame_gate);
        frame_valid=own_frame.computed==1u && own_frame.issues==0u;
        if (frame_valid) { world_n=own_frame.world; }
    }
    // Original selected191..194 half producer, then the qualified no-decal phis.
    // Scene-domain rejects unsupported operations instead of accepting free final C/N.
    qcm_af43_InitialColour initial_colour = qcm_af43_initial_colour(acc.rgb,params.af43_selected191_194);
    precise float3 albedo = initial_colour.colour2644;
    qcm_af43_SurfaceSplit surface = qcm_af43_surface_split(albedo,acc.s,side_acc.medium,params.c8.x);
    precise float smoothness3576 = saturate(acc.g); // Own A4411: SAT(%3546), prior to AA.
    qcm_af43_WordScalar filtered_g = qcm_af43_WordScalar_make(0.0,0u,0u);
    qcm_af43_PriorAAPair original_aa = qcm_af43_PriorAAPair_make(0.0,qcm_af43_WordScalar_make(0.0,0u,0u),0u,0u);
    qcm_af43_OriginalDualOutput original_output = qcm_af43_OriginalDualOutput_make(((float4)(0.0)),((float4)(0.0)),0u,0u);
    if (params.af43_lighting_mode==0u) {
        filtered_g=qcm_af43_antialias_smoothness(aa_normal.value,aa_dx,aa_dy,
            params.af43_aa_pixel_scale,smoothness3576,params.af43_aa_gate);
    } else if (params.af43_lighting_mode==1u) {
        original_aa=qcm_af43_prior_aa_pair(aa_normal.value,aa_dx,aa_dy,
            params.af43_aa_pixel_scale,smoothness3576,params.af43_aa_gate);
        filtered_g=original_aa.aa6153;
        // Explicit preview-world units are an input producer, not a source frame capture.
        precise float3 relative_world = (s.world_position-frame.camera_exposure.xyz)*params.af43_light_world_scale;
        precise float view_length2 = dot(relative_world,relative_world);
        precise float3 negative_view = ((float3)(0.0));
        bool geometry_valid = qcm_af43_finite(view_length2) && view_length2>0.0
            && qcm_af43_finite(params.af43_light_world_scale) && params.af43_light_world_scale>0.0;
        if (geometry_valid) {negative_view=relative_world*rsqrt(view_length2);}
        qcm_af43_ViewFrame vf = qcm_af43_view_frame(world_n,negative_view);
        // Actual two preview coarse derivatives execute before any varying rejection.
        precise float ndv_dx = ddx_coarse(vf.ndv_sat);precise float ndv_dy = ddy_coarse(vf.ndv_sat);
        geometry_valid=geometry_valid && vf.computed==1u && vf.issues==0u;
        bool producer_valid = selected_valid && samples_valid && frame_valid && geometry_valid
            && params.af43_frame_mode==1u
            && lay_layer_active(params.constant_registers[85]) && light_coverage==1.0;
        original_output=af43_original_light(s,surface,side_acc,acc.o,light_coverage,acc.e,
            light_cache,light_exec,original_aa,aa_normal.value,world_n,
            negative_view,vf,relative_world,ndv_dx,ndv_dy,producer_valid);
        samples_valid=samples_valid && original_output.computed==1u && original_output.issues==0u;
    } else {samples_valid=false;}
    samples_valid=samples_valid && initial_colour.computed==1u && initial_colour.issues==0u
        && surface.computed==1u && surface.issues==0u
        && aa_normal.computed==1u && aa_normal.issues==0u
        && filtered_g.computed==1u && filtered_g.issues==0u;
    bool finished_valid = qcm_af43_finite3(albedo) && qcm_af43_finite(acc.s)
        && qcm_af43_finite(acc.g) && qcm_af43_finite2(acc.xy) && qcm_af43_finite(acc.o)
        && qcm_af43_finite3(acc.e) && qcm_af43_finite(opacity)
        && frame_valid && qcm_af43_finite3(world_n);
    a.opacity=opacity;
    a.material_valid=tags==0u && selected_valid && samples_valid && finished_valid;
    // No zero-result fallback: invalid payloads are not assigned to the material.
    // surface_lit rejects after the shared opacity derivative calls, before debug/shade.
    if (a.material_valid) {
        a.albedo=albedo; a.reflectance=acc.s; a.smoothness=smoothness3576;
        a.normal=world_n; a.occlusion=acc.o; a.emissive=acc.e;
        a.af43_surface=true; a.af43_diffuse=surface.diffuse3564;
        a.af43_f0=surface.f0_3573; a.af43_filtered_g=filtered_g.value;
        // Original output payloads are material values; native UAV/MRT commit is not claimed.
        if (params.af43_lighting_mode==1u) {
            a.af43_original_light=true;
            a.af43_target0=original_output.target0.xyz;a.af43_target1=original_output.target1.xyz;
            a.af43_target=params.af43_light_target;
        }

    }
    return a;
}

SurfaceLitAttributes evaluate_material(Surface s) {
    if (params.af43_source_mode==0u) { return af43_legacy_material(s); }
    if (params.af43_source_mode==1u) {
        if (params.af43_side_mode==0u) { return af43_source_material(s); }
        if (params.af43_side_mode==1u) { return af43_side_material(s); }
    }
    SurfaceLitAttributes a = surface_lit_defaults(s); a.material_valid=false; return a;
}
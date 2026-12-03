// Complete value records and forward-used function declarations.
struct LayLayer {
    float3 rgb;
    float s;
    float g;
    float2 xy;
    // Occlusion: t72.b (F2017, consumed by lighting F5277 / F5424).
    float o;
    float3 e;
};



struct SkinF586SampleAddress {
    uint issues; uint2 pixel; uint2 grid; uint word; bool eligible;
};
struct SkinF586MrtOutput {
    float3 specular : SV_Target0;
    float3 diffuse : SV_Target1;
    uint coverage : SV_Coverage;
    float depth : SV_Depth;
};
uint file_f586c_raw_ready();
uint file_f586c_brdf_ready();
uint file_f586_h_ready();
uint file_f586c_assets_ready();
LayLayer LayLayer_make(float3 rgb, float s, float g, float2 xy, float o, float3 e);
float lay_byte(uint word, uint index);
float lay_half_lo(uint word);
float lay_half_hi(uint word);
float3 lay_packed3(uint word);
bool lay_bit(uint word, uint bit);
LayLayer lay_layer_local(uint4 words, uint4 r86, uint4 r87, uint4 r88, uint4 r89, float4 c, float4 n, float4 t, float4 em, bool layer0);
float lay_g_fit(float g, float p);
LayLayer lay_layer_blend_all(LayLayer prev, LayLayer cur, uint flags, float w);
bool lay_layer_active(uint4 words);
float lay_layer_weight(Surface s, uint flags, uint k, float gate, float mask);
float3 lay_transmittance(uint4 words, uint4 r87, uint c8w1, float4 tx, float4 side);
qcm_ps582_e_Gate ps582_e_gate(uint3 tags);
qcm_ps582_e_PairResult ps582_e_preview(Surface s, float3 sampled_rgb);
SurfaceLitAttributes f586c_legacy_material(Surface s);
SkinF586Derivatives SkinF586Derivatives_make(bool provided, float3 geometric_operand, float nv_operand, float3 geometric_x, float3 geometric_y, float nv_x, float nv_y);
bool f586c_raw_branch();
bool f586c_sample_domain(float4 c, float4 n, float4 side);
float4 f586c_raw_uv();
SkinF586Local f586c_local(Surface s, float4 c, float4 n, float4 side);
SkinF586Derivatives f586c_coarse_derivatives(float3 geo, float nv);
SkinF586ProducerInputs f586c_preview_inputs(Surface s);
SkinF586Producer f586c_produce(Surface s, SurfaceSkinF586Attributes a, SkinF586Derivatives derivatives, SkinF586ProducerInputs input);
SkinF586Producer f586c_render_producer(Surface s, SurfaceSkinF586Attributes a);
SurfaceF586ContinuationAttributes evaluate_material(Surface s);
SkinF586SampleAddress f586c_sss_replay_address(Surface s);
qcm_SkinLocalRow f586c_local_row(uint media_height);
uint3 f586_query_2d(Texture2D<float4> image, uint mip) { uint w,h,levels; image.GetDimensions(mip,w,h,levels); return uint3(w,h,levels); }
uint f586_status_count() { uint count,stride; engine_preparation_skin_status.GetDimensions(count,stride); return count; }
uint f586_status_or(uint word,uint flags) { uint previous; InterlockedOr(engine_preparation_skin_status[word],flags,previous); return previous; }
// Current file validity and uploaded source mips replace CPU proof parameters.
uint file_f586c_raw_ready() { return select(engine_source_record_validated(), 1u, 0u); }
uint file_f586c_brdf_ready() { return select(engine_brdf_energy_has_source_mip(0u) && engine_brdf_energy_has_source_mip_chain(), 1u, 0u); }
uint file_f586_h_ready() { return select(engine_f586_h_lut_has_source_mip(0u) && engine_f586_h_lut_has_source_mip_chain(), 1u, 0u); }
uint file_f586c_assets_ready() { return select(engine_f586c_color_has_source_mip(0u) && engine_f586c_normal_has_source_mip(0u) && engine_f586c_side_has_source_mip(0u), 1u, 0u); }
// F586 preview formulas use current file layer operands.
// Shared local math does not make different native shader contracts interchangeable.
// Supported branches and runtime cuts are explicit; complete native frame execution remains unverified.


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
        case 0u: { colour = s.color.r; }
        case 1u: { colour = s.color.g; }
        case 2u: { colour = s.color.b; }
        case 3u: { colour = s.color.a; }
        default: { colour = 1.0; }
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

SurfaceLitAttributes f586c_legacy_material(Surface s) {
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

// Registered bounded own f586 side17 single-layer caller; no SSS replay.
// PS DXBC f586a61011d8aaf14f882caaf8cf9cec6dbd96d5080f800984cc209e3a4e70cc.
// Original text 7510f68685cb6c42aa7777bbd515712c050cf6f99fb2d54f856e419a61f60cb2.
// Authored preview caller: original S/D, typed aux, and main547b core resolve.
// Original frame recovery and whole-shader acceptance remain separate.
// All payloads are usable only when their public issues field is zero.

static const uint f586c_issue_missing_local = 0x10000u;
static const uint f586c_issue_local_branch = 0x20000u;
static const uint f586c_issue_local_domain = 0x40000u;
static const uint f586c_issue_preview_context = 0x80000u;
static const uint f586c_issue_derivative_operand = 0x100000u;
static const uint f586c_issue_sample_metadata = 0x200000u;


SkinF586Derivatives SkinF586Derivatives_make(bool provided, float3 geometric_operand, float nv_operand, float3 geometric_x, float3 geometric_y, float nv_x, float nv_y) { SkinF586Derivatives result_struct = {provided, geometric_operand, nv_operand, geometric_x, geometric_y, nv_x, nv_y}; return result_struct; }



bool f586c_raw_branch() {
    // Native feature domain for this transcribed C/N/Side branch. Coefficients
    // and scale/offset remain current file inputs; unsupported paths stay closed.
    return (params.c8.y & (4096u|4194304u)) == 0u && (params.c8.x & 131072u) == 0u
        && (params.l0_words.x & 16990592u) == 16990592u
        && (params.l0_words.x & (512u|1024u|2048u|4096u|8192u|32768u|262144u|2097152u|268435456u|536870912u|1073741824u|2147483648u)) == 0u
        && (params.l0_words.y & 8192u) != 0u && (params.l0_words.y & (64u|256u|512u|4194304u|16777216u|33554432u|67108864u|1073741824u)) == 0u
        && (params.l0_words.z >> 22u) == 0u
        && ((params.l0_r86.x >> 16u) & 255u) == 1u && (params.l0_r86.x >> 24u) == 1u
        && (params.l0_r89.y >> 16u) == 0u && params.l0_r89.z == 0u
        && params.l0_r89.w == 0x3c003c00u;
}

bool f586c_sample_domain(float4 c, float4 n, float4 side) {
    return qcm_skin_lighting_finite4(c) && qcm_skin_lighting_finite4(n)
        && qcm_skin_lighting_finite4(side)
        && all(c >= ((float4)(0.0))) && all(c <= ((float4)(1.0)))
        && all(n >= ((float4)(0.0))) && all(n <= ((float4)(1.0)))
        && all(side >= ((float4)(0.0))) && all(side <= ((float4)(1.0)));
}

float4 f586c_raw_uv() {
    return float4(float2(f16tof32(((params.l0_words.z << 4u) & 32752u) & 65535u), f16tof32(((params.l0_words.z << 4u) & 32752u) >> 16u)).x, float2(f16tof32(((params.l0_words.z >> 7u) & 32752u) & 65535u), f16tof32(((params.l0_words.z >> 7u) & 32752u) >> 16u)).x, float2(f16tof32((params.l0_words.w) & 65535u), f16tof32((params.l0_words.w) >> 16u)));
}

SkinF586Local f586c_local(Surface s, float4 c, float4 n, float4 side) {
    SkinF586Local result = (SkinF586Local)0;
    if ((file_f586c_assets_ready()) != 1u || (file_f586c_raw_ready()) != 1u) { result.issues |= f586c_issue_missing_local; }
    if (params.f586c_geometry_origin != 1u || params.f586c_sampler_origin != 1u) {
        result.issues |= f586c_issue_preview_context;
    }
    if (!f586c_raw_branch()) { result.issues |= f586c_issue_local_branch; }
    if (!f586c_sample_domain(c, n, side) || !qcm_skin_lighting_finite3(s.raw_world_normal)
        || !qcm_skin_lighting_finite4(s.world_tangent) || !qcm_skin_lighting_finite4(params.l0_uv)
        || any(params.l0_uv.xy <= ((float2)(0.0)))
        || any(asuint(params.l0_uv) != asuint(f586c_raw_uv()))) {
        result.issues |= f586c_issue_local_domain;
    }
    if (result.issues != 0u) { return result; }
    // Original basic color/S: native tint uses 3b808081, S/G use 3b808080.
    // No tint-mask, nonlinear color, G-remap or emission branch is admitted.
    precise float3 tint = float3(float(params.l0_r88.x & 255u), float((params.l0_r88.x >> 8u) & 255u), float((params.l0_r88.x >> 16u) & 255u)) * asfloat(0x3b808081u);
    result.color = (((float3)(1.0)) + 1.0 * (tint * tint - ((float3)(1.0)))) * c.rgb;
    result.reflectance = (c.a * float(params.l0_r86.x & 255u) + float((params.l0_r86.x >> 8u) & 255u))
        * asfloat(0x3b808080u);
    result.smoothness = (n.r * float(params.l0_r86.y & 255u) + float((params.l0_r86.y >> 8u) & 255u))
        * asfloat(0x3b808080u);
    // PS2573-2635: octahedral GA before the layer's identity rotation rows.
    precise float strength = float((params.l0_r86.y >> 16u) & 255u) * asfloat(0x3b808080u);
    precise float u = ((n.g - 0.5) * strength + 0.5) * 2.0 - 1.0;
    precise float v = ((n.a - 0.5) * strength + 0.5) * 2.0 - 1.0;
    precise float x = (u + v) * 0.5;
    precise float y = (u - v) * 0.5;
    precise float z = (1.0 - abs(x)) - abs(y);
    precise float3 oct = float3(x, y, z);
    precise float oct2 = dot(oct, oct);
    precise float raw_n2 = dot(s.raw_world_normal, s.raw_world_normal);
    if (!qcm_skin_lighting_finite3(oct) || !qcm_skin_lighting_finite(oct2)
        || !qcm_skin_lighting_finite(raw_n2) || oct2 <= 0.0 || raw_n2 <= 0.0) {
        result.issues = f586c_issue_local_domain; return result;
    }
    precise float2 xy = oct.xy * rsqrt(oct2);
    result.normal_xy = float2(dot(xy, float2(1.0, 0.0)), dot(xy, float2(0.0, 1.0)));
    result.micro_shadow = n.b;
    // Qualify the same original world-source norm before the unchecked pure
    // mapping helper. No epsilon, GS tangent repair or sign(Tw) substitution.
    precise float front_sign = select(s.front_facing, 1.0, -1.0);
    precise float3 raw_n = s.raw_world_normal;
    precise float3 raw_t = s.world_tangent.xyz;
    precise float3 raw_b = float3(raw_n.y * raw_t.z - raw_n.z * raw_t.y, raw_n.z * raw_t.x - raw_n.x * raw_t.z, raw_n.x * raw_t.y - raw_n.y * raw_t.x) * s.world_tangent.w;
    precise float local_z = 1.0 - dot(result.normal_xy, result.normal_xy) * asfloat(0x3f19999au);
    precise float3 local_source = float3(result.normal_xy, local_z);
    precise float local2 = dot(local_source, local_source);
    if (!qcm_skin_lighting_finite3(local_source) || !qcm_skin_lighting_finite(local2) || local2 <= 0.0) {
        result.issues = f586c_issue_local_domain; return result;
    }
    precise float inv_local = rsqrt(local2);
    precise float3 local_n = float3(inv_local * result.normal_xy.x, inv_local * result.normal_xy.y, local_z * inv_local);
    // Current c8.y bit12 is clear: no back-tangent flip in this strict branch.
    precise float3 world_source = (local_n.x * raw_t + local_n.z * (raw_n * front_sign)) + local_n.y * raw_b;
    precise float world2 = dot(world_source, world_source);
    if (!qcm_skin_lighting_finite3(raw_b) || !qcm_skin_lighting_finite3(world_source)
        || !qcm_skin_lighting_finite(world2) || world2 <= 0.0) {
        result.issues = f586c_issue_local_domain; return result;
    }
    qcm_skin_f586_lod0_NormalFrame mapped = qcm_skin_f586_lod0_normal_frame(raw_n, raw_t, s.world_tangent.w,
        s.front_facing, params.c8.y, result.normal_xy);
    result.world_normal = mapped.world_normal;
    if (params.f586_sh_mode == 0) {
        result.geometric_normal = qcm_skin_f586_lod0_geometric_normal(raw_n, s.front_facing);
    } else if (params.f586_sh_mode == 1) {
        // Current interpolated preview RAW_NORMAL and front sign, not recovered VS semantics.
        result.sh_geometry = qcm_f586_post_single_geometry(qcm_F586PGate_make(1u,1u,1u),raw_n,s.front_facing);
        result.issues |= result.sh_geometry.issues;
        if (result.sh_geometry.computed != 1u) { result.issues |= f586c_issue_local_domain; }
        if (result.issues != 0u) { return result; }
        result.geometric_normal = result.sh_geometry.normal;
    } else {
        result.issues |= f586c_issue_local_domain; return result;
    }
    qcm_skin_f586_lod0_DiffuseF0 material_color = qcm_skin_f586_lod0_diffuse_f0(result.color, result.reflectance);
    result.diffuse = material_color.diffuse; result.f0 = material_color.f0;
    precise float thickness_half = float2(f16tof32(((params.l0_r87.z << 4u) & 32752u) & 65535u), f16tof32(((params.l0_r87.z << 4u) & 32752u) >> 16u)).x;
    if (!qcm_skin_lighting_finite(thickness_half) || thickness_half < 0.0) {
        result.issues = f586c_issue_local_domain; return result;
    }
    qcm_F586cSide side_inputs = qcm_f586c_side(true, params.l0_words.x, params.l0_words.y,
        params.l0_r86.z, params.l0_r86.w, params.l0_r87.x, params.l0_r87.z, params.l0_r87.w,
        params.f586c_r90.w, params.f586c_r93.y, result.color, side);
    result.issues |= side_inputs.issues;
    if (result.issues != 0u) { return result; }
    qcm_F586cMfp mfp = qcm_f586c_mfp(true, params.c8.x, result.diffuse, side_inputs.mean_free_path);
    result.issues |= mfp.issues;
    if (result.issues != 0u) { return result; }
    result.mean_free_path = mfp.value; result.thickness = side_inputs.thickness;
    result.h_amount = side_inputs.h_amount; result.h_material = side_inputs.h_material;
    result.h_rgb = side_inputs.h_rgb;
    // PS4663-4717: opaque Burley backDiffuse, not Beer/alpha/behind-scene color.
    result.back_transmission = qcm_skin_f586_lod0_burley_bit22_clear(result.diffuse,
        result.mean_free_path, result.thickness);
    result.ordinary_smoothness = qcm_skin_f586_lod0_smoothness_08(result.smoothness);
    if (!qcm_skin_lighting_finite3(result.color) || !qcm_skin_lighting_finite(result.reflectance)
        || !qcm_skin_lighting_finite(result.smoothness) || !qcm_skin_lighting_finite3(result.world_normal)
        || !qcm_skin_lighting_finite3(result.geometric_normal) || !qcm_skin_lighting_finite3(result.diffuse)
        || !qcm_skin_lighting_finite3(result.f0) || !qcm_skin_lighting_finite3(result.mean_free_path)
        || !qcm_skin_lighting_finite(result.thickness) || !qcm_skin_lighting_finite3(result.back_transmission)
        || !qcm_skin_lighting_finite(result.ordinary_smoothness)) {
        result.issues = f586c_issue_local_domain;
    }
    return result;
}



// Invoke unconditionally in the caller's valid fragment derivative stage,
// BEFORE any nonuniform issues branch. Arguments must already be qualified.
// geo=normalized signed rawN; nv=SAT(dot(mappedN,-normalize(cameraRelativeP))).
// Original dNv operand is %6658, not %6657/raw Nv. Sample-frequency derivatives
// remain an explicit preview quad policy; original GPU quad behavior unmeasured.
SkinF586Derivatives f586c_coarse_derivatives(float3 geo, float nv) {
    return SkinF586Derivatives_make(params.f586c_quad_origin == 1u, geo, nv, ddx_coarse(geo), ddy_coarse(geo),
        ddx_coarse(nv), ddy_coarse(nv));
}

// Authored endpoints stay visible and separately provided. This helper does
// not recover CB/entity/SH/probes/shadows, native matrix transforms or overlays.
SkinF586ProducerInputs f586c_preview_inputs(Surface s) {
    SkinF586ProducerInputs result = (SkinF586ProducerInputs)0;
    result.provided = params.authored_preview_ready == 1.0
        && params.f586c_runtime_origin == 1u;
    result.local_unmodified = params.local_unmodified_preview == 1.0;
    result.runtime_flags = params.runtime_flags;
    result.view_position_provided = params.view_position_ready == 1.0
        && qcm_skin_lighting_finite(params.position_units_scale) && params.position_units_scale > 0.0;
    // Generic display/world geometry is an explicit preview basis. This scale
    // supplies source-expression units; it is not the original reconstruction.
    result.camera_relative_position = (s.world_position - frame.camera_exposure.xyz) * params.position_units_scale;
    result.camera9_z = params.camera9_z;
    result.entity_k8 = params.entity_k8; result.entity_k16 = params.entity_k16;
    result.entity_e12 = params.entity_e12; result.entity_color = params.entity_color;
    result.entity48 = params.entity48;
    result.scene7_x = params.scene7_x; result.scene7_y = params.scene7_y; result.scene7_z = params.scene7_z;
    result.front_irradiance = params.front_irradiance;
    result.back_irradiance = params.back_irradiance; result.reflection_radiance = params.reflection_radiance;
    result.main.provided = params.main_ready == 1.0;
    result.main.direction = params.main_direction; result.main.control_w = params.main_control_w;
    result.main.radiance_rgb = params.main_radiance; result.main.exposure = params.main_exposure;
    result.main.width_normalization = params.main_width_normalization; result.main.cap_threshold = params.main_cap_threshold;
    result.main.smoothness_mode = params.main_smoothness_mode; result.main.smoothness_multiplier = params.main_smoothness_multiplier;
    result.main.visibility_provided = params.main_visibility_ready == 1.0;
    result.main.visibility_rgb = params.main_visibility;
    result.main.self_visibility_provided = params.self_visibility_ready == 1.0;
    result.main.self_visibility = params.self_visibility; result.main.scene724_x = params.scene724_x;
    // t31 samples are filled only by the real provider-bound texture below.
    result.local_list_provided = params.local_list_ready == 1.0; result.scene71_x = params.scene71_x;
    result.mfp_provided = params.mfp_ready == 1.0; result.camera8_z = params.camera8_z;
    result.scene133_z = params.scene133_z; result.scene273_x = params.scene273_x; result.scene273_y = params.scene273_y;
    result.mark = params.mark; result.instance_scale = params.instance_scale;
    result.sample_count = params.sample_count;
    return result;
}

// Callable bounded original producer, shared without parameter changes by
// primary shading and registered bounded replay. D/aux remain material-private.
// Caller must establish real required binding provenance AND propagate dynamic
// issues to visible inspection before accepting any native output. Invalid
// transport payloads must not be used as black, discard or legacy fallback.
SkinF586Producer f586c_produce(Surface s, SurfaceSkinF586Attributes a, SkinF586Derivatives derivatives, SkinF586ProducerInputs input) {
    SkinF586Producer result = (SkinF586Producer)0;
    result.issues = a.local.issues;
    if (!input.provided || !input.local_unmodified || !input.view_position_provided) {
        result.issues |= f586c_issue_preview_context;
    }
    // Only the investigated ordinary class and independent defer flag are
    // accepted by this bounded entry; other runtime feature bits are not guessed.
    if ((input.runtime_flags & ~128u) != 0u) { result.issues |= qcm_skin_lighting_issue_classification; }
    if (!s.sample_index_available || input.sample_count != 4u || s.sample_index >= input.sample_count) {
        result.issues |= f586c_issue_sample_metadata;
    }
    if (!derivatives.provided || any(asuint(derivatives.geometric_operand)
        != asuint(a.local.geometric_normal))) { result.issues |= f586c_issue_derivative_operand; }
    if (result.issues != 0u) { return result; }
    qcm_SkinLightScalar roughness = qcm_skin_lighting_filtered_roughness(true, a.local.ordinary_smoothness,
        a.local.geometric_normal, derivatives.geometric_x, derivatives.geometric_y, input.camera9_z);
    qcm_SkinLightScalar second = qcm_skin_lighting_second_smoothness(a.local.smoothness);
    result.issues |= roughness.issues | second.issues;
    if (result.issues != 0u) { return result; }
    // Side17 h terms come from the original side/coefficient leaf.
    // Aux/extraDiffuse/film/emission branches are inactive; frame h is distinct.
    result.material = qcm_f586c_material(true, params.c8, input.runtime_flags, params.l0_words.x, 1u,
        a.local.diffuse, a.local.f0, a.local.world_normal, a.local.micro_shadow, 1.0,
        roughness.value, second.value, a.local.back_transmission, ((float3)(0.0)),
        0.0, 0.0, 0.0, a.local.h_amount, a.local.h_material, a.local.h_rgb);
    result.view = qcm_skin_lighting_view(input.view_position_provided, result.material, input.camera_relative_position);
    result.issues |= result.material.issues | result.view.issues;
    if (result.issues != 0u) { return result; }
    if (asuint(derivatives.nv_operand) != asuint(result.view.nv)) {
        result.issues |= f586c_issue_derivative_operand; return result;
    }
    // PS7810-7883: DIRECT fragment builtin position.w. Never take its inverse
    // or substitute decoded depth/native distance. Unit/preview coefficients
    // are explicit input; sample-layer UAV addressing/storage belongs to caller.
    result.aux = qcm_skin_lighting_screen_mfp(result.material, input.mfp_provided,
        a.local.mean_free_path, s.fragment_position.w, input.camera8_z, input.scene133_z,
        input.scene273_x, input.scene273_y, input.mark);
    result.issues |= result.aux.issues;
    if ((file_f586c_brdf_ready()) != 1u || any(f586_query_2d(brdf_energy_texture, 0).xy != ((uint2)(64u)))
        || f586_query_2d(brdf_energy_texture, 0u).z != 1u) { result.issues |= qcm_skin_lighting_issue_missing_input; }
    if (result.issues != 0u) { return result; }
    qcm_SkinLightUV view_uv = qcm_skin_lighting_view_lut_uv(result.view.nv, roughness.value);
    result.issues |= view_uv.issues;
    if (result.issues != 0u) { return result; }
    // True t31 full RGBA16F, native s3 clamp/linear/LOD0. Pure energy reads B/A.
    precise float4 view_sample = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(view_uv.value, engine_texture_metrics.values[19]), 0.0);
    qcm_SkinLightScalar frame_h = qcm_skin_lighting_frame_h(true, derivatives.nv_x, derivatives.nv_y,
        input.entity_e12, input.scene7_y, input.scene7_z);
    precise float3 front_irradiance = input.front_irradiance;precise float3 back_irradiance = input.back_irradiance;
    precise float3 reflection_radiance = input.reflection_radiance;
    qcm_F586PostReflection reflection = (qcm_F586PostReflection)0;
    bool active_sh = params.f586_sh_mode==1&&(result.material.raw_r8.z&0x100000u)==0u;
    if (params.f586_reflection_mode!=0&&params.f586_reflection_mode!=1) {
        result.issues|=qcm_skin_lighting_issue_control;return result;
    }
    if (params.f586_reflection_mode==1&&params.f586_sh_mode!=1) {
        result.issues|=qcm_skin_lighting_issue_control;return result;
    }
    if (active_sh) {
        // Existing own local, preview runtime and true resource gates have
        // already passed. This is origin1 source-reference input, not native SH.
        qcm_F586PGate sh_gate = qcm_F586PGate_make(select(input.provided, 1u, 0u),1u,1u);
        qcm_F586PostSH sh = qcm_f586_post_single_sh(sh_gate,result.material,a.local.sh_geometry,
            params.f586_sh_selfvis0,s.front_facing,input.camera_relative_position,result.view,
            asuint(params.f586_sh_features3866),asuint(params.f586_sh_material_list172),
            params.f586_sh_scene726,params.f586_sh_scene42_y,params.f586_sh_selfvis_w,params.f586_sh_scalar77,a.local.ordinary_smoothness,
            params.f586_sh_scene30_xy,asuint(params.f586_sh_scene30_w),asuint(input.main.scene724_x),
            params.f586_sh_red,params.f586_sh_green,params.f586_sh_blue);
        result.issues|=sh.issues;if (sh.computed!=1u) {result.issues|=qcm_f586p_qualification;}
        if (result.issues!=0u) {return result;}
        front_irradiance=sh.front7232;back_irradiance=sh.back7236;
        if (params.f586_reflection_mode==1) {
            qcm_F586PostReflectionPlan reflection_plan = qcm_f586_post_reflection_plan(result.material,sh,result.view.nv,true,view_sample);
            result.issues|=reflection_plan.issues;if (reflection_plan.computed!=1u) {result.issues|=qcm_f586p_qualification;}
            if (result.issues!=0u) {return result;}
            precise float3 h_sample = ((float3)(0.0));bool h_sample_provided = false;
            if (reflection_plan.h_required) {
                if ((file_f586_h_ready())!=1u||any(f586_query_2d(f586_h_lut_texture, 0).xy!=((uint2)(64u)))||f586_query_2d(f586_h_lut_texture, 0u).z!=7u) {
                    result.issues|=qcm_skin_lighting_issue_missing_input;return result;
                }
                // Original t31 and t32 both use s3. Alias has no private SamplerState symbol.
                h_sample=f586_h_lut_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(reflection_plan.h_uv,engine_texture_metrics.values[24]), 0.0).rgb;
                h_sample_provided=true;
            }
            reflection=qcm_f586_post_reflection_direct(result.material,reflection_plan,h_sample_provided,h_sample,
                qcm_F586PWord_make(sh_gate,asuint(params.f586_reflection_scene234_x)),
                qcm_F586PScalar_make(sh_gate,params.f586_reflection_scene235_y),
                qcm_F586PVec4_make(sh_gate,params.f586_reflection_scene384),
                qcm_F586PVec2_make(sh_gate,params.f586_reflection_scene383_zw));
            result.issues|=reflection.issues;if (reflection.computed!=1u) {result.issues|=qcm_f586p_qualification;}
            if (result.issues!=0u) {return result;}
            reflection_radiance=reflection.radiance9699;
        }
    }
    qcm_SkinLightEntityResponse entity = qcm_skin_lighting_entity_response(true, a.local.diffuse, result.view.nv,
        front_irradiance, ((float3)(0.0)), input.entity_k8, input.entity_k16,
        input.entity_color, input.entity48, input.scene7_x, frame_h);
    qcm_SkinLightAmbientInputs ambient_inputs = qcm_SkinLightAmbientInputs_make(input.provided, front_irradiance,
        back_irradiance, reflection_radiance, entity, true, view_sample);
    if (active_sh&&params.f586_reflection_mode==1) {
        result.ambient=qcm_f586_post_ambient_reflection(result.material,result.view.nv,ambient_inputs,reflection);
    } else {
        result.ambient = qcm_skin_lighting_ambient(result.material, result.view.nv, ambient_inputs);
    }
    result.issues |= frame_h.issues | entity.issues | result.ambient.issues;
    if (result.issues != 0u) { return result; }
    if (result.material.h_material>0.0) {
        qcm_SkinLightMainInputs h_main_inputs = input.main;
        qcm_SkinLightMainHPlan h_main_plan = qcm_skin_lighting_main_h_plan(result.material,result.view,result.ambient,h_main_inputs);
        result.issues|=h_main_plan.issues;if (result.issues!=0u) {return result;}
        qcm_SkinLightMainHFresnel h_fresnel = (qcm_SkinLightMainHFresnel)0;
        bool h_energy_provided = false;precise float3 h_energy_rgb = ((float3)(0.0));
        if (h_main_plan.light_active) {
            if ((file_f586_h_ready())!=1u||any(f586_query_2d(f586_h_lut_texture, 0).xy!=((uint2)(64u)))||f586_query_2d(f586_h_lut_texture, 0u).z!=7u) {
                result.issues|=qcm_skin_lighting_issue_missing_input;return result;
            }
            precise float3 h_fresnel_rgb = f586_h_lut_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(h_main_plan.h_fresnel_uv,engine_texture_metrics.values[24]), 0.0).rgb;
            h_fresnel=qcm_skin_lighting_main_h_fresnel(h_main_plan.fresnel,result.material.f0,true,h_fresnel_rgb);
            result.issues|=h_fresnel.issues;if (result.issues!=0u) {return result;}
            h_main_inputs.t31_rgba=brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(h_main_plan.t31_uv,engine_texture_metrics.values[19]), 0.0);
            h_main_inputs.t31_sample_provided=true;
            h_energy_rgb=f586_h_lut_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(h_main_plan.h_energy_uv,engine_texture_metrics.values[24]), 0.0).rgb;
            h_energy_provided=true;
        }
        result.main=qcm_skin_lighting_main_h_finish(result.material,result.view,result.ambient,h_main_inputs,h_main_plan,
            h_fresnel,h_energy_provided,h_energy_rgb);
    } else {
    qcm_SkinLightMainInputs main_inputs = input.main;
    // Original main inactive gates must precede its LUT/half-vector branches.
    // Finite control/visibility qualification is still done by the pure main.
    bool main_samples = main_inputs.provided && qcm_skin_lighting_finite(main_inputs.control_w)
        && main_inputs.control_w >= -1.0;
    if (main_samples && main_inputs.control_w >= 0.0) {
        main_samples = main_inputs.visibility_provided && qcm_skin_lighting_finite3(main_inputs.visibility_rgb)
            && min(main_inputs.visibility_rgb.x, min(main_inputs.visibility_rgb.y, main_inputs.visibility_rgb.z))
                >= asfloat(0x38800000u);
    }
    if (main_samples) {
        precise float multiplier = select(main_inputs.smoothness_mode == 2, 1.0, main_inputs.smoothness_multiplier);
        precise float g1 = multiplier * (1.0 - roughness.value);
        precise float raw_nl = dot(main_inputs.direction, result.material.normal);
        qcm_SkinLightUV main_uv = qcm_skin_lighting_main_lut_uv(raw_nl, g1);
        result.issues |= main_uv.issues;
        if (result.issues != 0u) { return result; }
        main_inputs.t31_rgba = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(main_uv.value, engine_texture_metrics.values[19]), 0.0);
        main_inputs.t31_sample_provided = true;
    }
    result.main = qcm_skin_lighting_main(result.material, result.view, result.ambient, main_inputs);
    }
    uint local_issues = qcm_skin_lighting_local_list_issues(result.material, input.local_list_provided, input.scene71_x);
    qcm_SkinLightMain local = (qcm_SkinLightMain)0;
    if (input.scene71_x != 0 && (result.material.raw_r8.x & 0x10000000u) == 0u) {
        qcm_SkinLocalRow row = f586c_local_row(params.f586c_local_media_height_word);
        qcm_SkinLocalPlan plan = qcm_skin_lighting_local_plan(result.material,result.view,input.local_list_provided,input.scene71_x,row,input.camera_relative_position,result.material.occlusion,input.main.exposure,input.main.self_visibility_provided,input.main.self_visibility,input.main.scene724_x);
        local_issues=plan.issues;
        local.issues=plan.issues;
        if (plan.issues==0u&&plan.light_active) {
            precise float4 energy_sample = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(plan.uv,engine_texture_metrics.values[19]), 0.0);
            local=qcm_skin_lighting_local_finish(result.material,result.ambient,plan,true,energy_sample);
        }
        local_issues|=local.issues;
    }
    result.lighting=qcm_skin_lighting_local_add(qcm_skin_lighting_combine(result.ambient,result.main,local_issues),local);
    result.mrt = qcm_skin_lighting_terminal(result.material, result.lighting, result.aux,
        input.provided, input.instance_scale, input.runtime_flags);
    result.issues |= result.main.issues | local_issues | result.lighting.issues | result.mrt.issues;
    return result;
}

// Coarse derivatives are always evaluated before issue or visibility branches.
// This preliminary view uses the same mapped normal and original SAT Nv as
// the producer; it does not substitute the geometric normal or generic V.
SkinF586Producer f586c_render_producer(Surface s, SurfaceSkinF586Attributes a) {
    SkinF586ProducerInputs input = f586c_preview_inputs(s);
    qcm_SkinLightMaterial derivative_material = (qcm_SkinLightMaterial)0;
    derivative_material.issues = a.local.issues;
    derivative_material.normal = a.local.world_normal;
    qcm_SkinLightView derivative_view = qcm_skin_lighting_view(input.view_position_provided,
        derivative_material, input.camera_relative_position);
    SkinF586Derivatives derivatives = f586c_coarse_derivatives(a.local.geometric_normal, derivative_view.nv);
    SkinF586Producer result = f586c_produce(s, a, derivatives, input);
    result.issues |= derivative_view.issues;
    return result;
}


SurfaceF586ContinuationAttributes evaluate_material(Surface s) {
    SurfaceF586ContinuationAttributes result = (SurfaceF586ContinuationAttributes)0;
    result.profile = params.f586c_profile;
    if (params.f586c_profile == 0u) {
        result.legacy = f586c_legacy_material(s);
        return result;
    }
    if (params.f586c_profile != 1u) {
        result.local.issues = f586c_issue_preview_context;
        return result;
    }
    precise float4 raw_uv = f586c_raw_uv();
    precise float2 uv = s.uv * raw_uv.xy + raw_uv.zw;
    // Uniform profile selection precedes original implicit C/N/Side sampling.
    // No varying raw/UV/domain/readiness return precedes any implicit sample.
    // These are actual Native bound views, never generic texturing-toggle defaults.
    precise float4 c = f586c_color_texture.Sample(f586c_color_sampler, engine_physical_uv(uv, engine_texture_metrics.values[20]));
    precise float4 n = f586c_normal_texture.Sample(f586c_normal_sampler, engine_physical_uv(uv, engine_texture_metrics.values[21]));
    precise float4 side = f586c_side_texture.Sample(f586c_side_sampler, engine_physical_uv(uv, engine_texture_metrics.values[22]));
    result.local = f586c_local(s, c, n, side);
    return result;
}

// Registered own Side17 S/D and typed aux replay. Off has no producer/store.
static const uint f586c_sss_covered = 0x80000000u;
static const uint f586c_sss_d_valid = 0x40000000u;
static const uint f586c_sss_issue_replay_domain = 0x400000u;
static const uint f586c_sss_issue_competing_writer = 0x800000u;



// Software qualification precedes any storage side effect; read-only depth
// alone does not establish early fragment-store suppression. Device-Z is
// copied from the completed opaque sample, not reconstructed from linear R.
SkinF586SampleAddress f586c_sss_replay_address(Surface s) {
    SkinF586SampleAddress result = (SkinF586SampleAddress)0;
    uint2 viewport = engine_preparation_extent.viewport.xy;
    uint2 grid = engine_preparation_extent.grid.xy;
    if (!s.sample_index_available || s.sample_index >= 4u || frame.light_count.z != 4u
        || any(viewport == ((uint2)(0u))) || any(grid != viewport * 2u)
        || any(f586_query_2d(engine_scene_sample_depth, 0u).xy != grid)
        || !qcm_skin_lighting_finite4(s.fragment_position)
        || any(s.fragment_position.xy < ((float2)(0.0)))
        || any(s.fragment_position.xy >= ((float2)(viewport)))
        || params.preview_owner_domain_ready != 1.0) {
        result.issues = f586c_sss_issue_replay_domain;
        return result;
    }
    result.pixel = ((uint2)(s.fragment_position.xy));
    result.grid = result.pixel * 2u + uint2(s.sample_index & 1u, s.sample_index >> 1u);
    result.word = result.grid.y * grid.x + result.grid.x;
    if (result.word >= f586_status_count()) {
        result.issues = f586c_sss_issue_replay_domain;
        return result;
    }
    precise float2 pair = engine_scene_sample_depth.Load(int3(((int2)(result.grid)), 0)).rg;
    result.eligible = qcm_skin_lighting_finite(pair.y) && pair.y == s.fragment_position.z;
    return result;
}

void fs_f586c_sss_preparation(VertexOutput input, bool front_facing : SV_IsFrontFace, uint sample_index : SV_SampleIndex) {
    if (params.f586c_profile != 1u || params.f586c_sss_enable != 1u) { return; }
    Surface s = engine_surface(input, front_facing);
    s.sample_index = sample_index;
    s.sample_index_available = true;
    SurfaceF586ContinuationAttributes a = evaluate_material(s);
    SkinF586Producer produced = f586c_render_producer(s, SurfaceSkinF586Attributes_make(a.local));
    SkinF586SampleAddress address = f586c_sss_replay_address(s);
    if (address.issues != 0u || !address.eligible) { return; }
    uint old = f586_status_or(address.word, f586c_sss_covered | produced.issues);
    if ((old & f586c_sss_covered) != 0u) {
        // Two eligible skin invocations cannot silently race their aux stores.
        // An explicit issue rejects the cell, even if their colors look alike.
        f586_status_or(address.word, f586c_sss_issue_competing_writer);
        return;
    }
    if (produced.issues != 0u) { return; }
    engine_preparation_skin_aux[int3(((int2)(address.pixel)), int(sample_index))] = (produced.aux.aux_write);
    if (produced.aux.write_albedo) {
        engine_preparation_skin_albedo[int3(((int2)(address.pixel)), int(sample_index))] = (produced.aux.albedo_write);
    }
}



SkinF586MrtOutput fs_f586c_sss_mrt(VertexOutput input, bool front_facing : SV_IsFrontFace, uint sample_index : SV_SampleIndex) {
    if (params.f586c_profile != 1u || params.f586c_sss_enable != 1u) { discard; }
    Surface s = engine_surface(input, front_facing);
    s.sample_index = sample_index;
    s.sample_index_available = true;
    SurfaceF586ContinuationAttributes a = evaluate_material(s);
    SkinF586Producer produced = f586c_render_producer(s, SurfaceSkinF586Attributes_make(a.local));
    SkinF586SampleAddress address = f586c_sss_replay_address(s);
    SkinF586MrtOutput output = (SkinF586MrtOutput)0;
    output.coverage = 1u << sample_index;
    // The preview primary stores this exact fragment F32 depth. Keep the
    // read-only MRT depth test on that same source after software ownership
    // qualification; a separate fixed-function value could reject its color
    // writes after the status atomic. This is explicit preview transport.
    output.depth = s.fragment_position.z;
    if (address.issues != 0u) {
        output.specular = f586c_diagnostic(address.issues);
        return output;
    }
    if (!address.eligible) { discard; }
    if (produced.issues != 0u) {
        f586_status_or(address.word, f586c_sss_covered | produced.issues);
        output.specular = f586c_diagnostic(produced.issues);
        return output;
    }
    // D_VALID is never written by geometry or on a failed producer. Duplicate
    // replay writers remain unavailable; the later resolve observes the issue.
    uint old = f586_status_or(address.word, f586c_sss_d_valid);
    if ((old & f586c_sss_d_valid) != 0u) {
        f586_status_or(address.word, f586c_sss_issue_competing_writer);
        output.specular = f586c_diagnostic(f586c_sss_issue_competing_writer);
        return output;
    }
    output.specular = produced.mrt.target0.rgb;
    output.diffuse = produced.mrt.target1.rgb;
    return output;
}

// Explicit origin1 preview descriptor row; assets and material identity stay caller-owned.
qcm_SkinLocalRow f586c_local_row(uint media_height) {
    return qcm_SkinLocalRow_make(params.f586c_local_input_mode,params.f586c_local_row_flags,params.f586c_local_entity_flags,params.f586c_local_shadow_word,media_height,params.f586c_local_rgb,params.f586c_local_centre,params.f586c_local_axis,params.f586c_local_radius,params.f586c_local_padding,params.f586c_local_smoothness_multiplier,params.f586c_local_entity_shadow_scale,params.f586c_local_far_fade);
}
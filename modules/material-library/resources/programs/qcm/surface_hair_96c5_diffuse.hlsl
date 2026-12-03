// Resource adapters preserve actual dimensions, atomic prior state and tap order.
uint3 hair96_noise_dimensions() {
    uint width, height, layers, levels;
    mask_noise_texture.GetDimensions(0u, width, height, layers, levels);
    return uint3(width, height, layers);
}
uint2 hair96_depth_dimensions() {
    uint width, height, levels;
    engine_scene_sample_depth.GetDimensions(0u, width, height, levels);
    return uint2(width, height);
}
uint hair96_status_count() {
    uint count, stride;
    engine_preparation_skin_status.GetDimensions(count, stride);
    return count;
}
uint hair96_status_or(uint word, uint flags) {
    uint previous;
    InterlockedOr(engine_preparation_skin_status[word], flags, previous);
    return previous;
}
// Provider source validity and actual uploaded mip views are independent
// of authored runtime endpoints and original frame/SamplerState execution.
uint hair96_local_source() {
    return select(engine_source_record_validated() && engine_color_has_source_mip(0u)
        && engine_normal_has_source_mip(0u) && engine_mask_has_source_mip(0u) && engine_side_has_source_mip(0u), 1u, 0u);
}
uint hair96_noise_source() {
    return select(engine_mask_noise_has_source_mip(0u) && engine_mask_noise_has_source_mip_chain(), 1u, 0u);
}
uint hair96_brdf_source() {
    return select(engine_brdf_energy_has_source_mip(0u) && engine_brdf_energy_has_source_mip_chain(), 1u, 0u);
}
// Exact m8 own96c5 Target1-only; the primary source below remains legacy.
// 96c5 preview formulas use current file layer operands.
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
LayLayer lay_layer_local(uint4 words, uint4 r86, uint4 r87, uint4 r88, uint4 r89, float4 c, float4 n, float4 t, float4 em) {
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

Surface96c5DiffusePreviewAttributes evaluate_material(Surface s) {
    Surface96c5DiffusePreviewAttributes a = surface_lit_defaults(s);
    precise float2 uv0 = s.uv * params.l0_uv.xy + params.l0_uv.zw;
    LayLayer acc = LayLayer_make(((float3)(0.0)), 0.0, 0.0, ((float2)(0.0)), 0.0, ((float3)(0.0)));
    if (lay_layer_active(params.constant_registers[85])) {
        acc = lay_layer_local(params.constant_registers[85], params.constant_registers[86], params.constant_registers[87], params.constant_registers[88], params.constant_registers[89],
            sample_l0_color(uv0), sample_l0_normal(uv0), sample_l0_tint_mask(uv0), sample_l0_emissive(uv0));
    }
    precise float2 uv1 = s.uv * params.l1_uv.xy + params.l1_uv.zw;
    LayLayer l1 = lay_layer_local(params.l1_words, params.l1_r86, params.l1_r87, params.l1_r88, params.l1_r89,
        sample_l1_color(uv1), sample_l1_normal(uv1), sample_l1_tint_mask(uv1), ((float4)(0.0)));
    precise float w1 = lay_layer_weight(s, params.l1_words.x, 1u, sample_l1_gate(s.uv).r, sample_l1_mask(uv1).r);
    if (params.layer_count > 1u && lay_layer_active(params.l1_words) && w1 >= 0.003921568859368563) {
        acc = lay_layer_blend_all(acc, l1, params.l1_words.x, w1);
    }
    precise float2 uv2 = s.uv * params.l2_uv.xy + params.l2_uv.zw;
    LayLayer l2 = lay_layer_local(params.l2_words, params.l2_r86, params.l2_r87, params.l2_r88, params.l2_r89,
        sample_l2_color(uv2), sample_l2_normal(uv2), sample_l2_tint_mask(uv2), ((float4)(0.0)));
    precise float w2 = lay_layer_weight(s, params.l2_words.x, 2u, sample_l2_gate(s.uv).r, sample_l2_mask(uv2).r);
    if (params.layer_count > 2u && lay_layer_active(params.l2_words) && w2 >= 0.003921568859368563) {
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
    if (params.transmission_on != 0u && lay_bit(params.constant_registers[8].y, 22u)) {
        precise float3 tr = lay_transmittance(params.constant_registers[85], params.constant_registers[87], params.constant_registers[8].y,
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
    return a;
}

// The helpers below consume only named original-semantic preview inputs.
// Origin1=authored source endpoint,2=current-preview producer; neither is native GPU.
qcm_96c5_Gate hair96_gate(uint ready, uint origin) {
    return qcm_96c5_Gate_make(select(origin!=0u, ready, 0u),select(origin==1u || origin==2u, 1u, 0u));
}
qcm_96c5_Gate hair96_scope_gate(qcm_96c5_Gate g, uint q) {
    return qcm_96c5_Gate_make(g.provided,select(q==1u, g.qualified, 0u));
}
qcm_96c5_Raw hair96_raw() {
    return qcm_96c5_Raw_make(params.constant_registers[8],params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],params.constant_registers[88],
        params.constant_registers[89],params.constant_registers[90],params.constant_registers[91],params.constant_registers[92],params.constant_registers[93],
        qcm_96c5_Gate_make(hair96_local_source(),hair96_local_source()));
}
qcm_96c5_Scope hair96_scope() {
    qcm_96c5_Gate g = hair96_gate(params.scope_ready,params.scope_origin);
    return qcm_96c5_Scope_make(qcm_96c5_Gate_make(hair96_local_source(),hair96_local_source()),
        qcm_96c5_Integer_make(params.runtime_layer_count,g),
        hair96_scope_gate(g,params.first_layer_executed),hair96_scope_gate(g,params.kind6_inactive),
        hair96_scope_gate(g,params.instance_override_inactive),hair96_scope_gate(g,params.overlay_inactive),
        hair96_scope_gate(g,params.weather_inactive),hair96_scope_gate(g,params.coating_inactive),
        hair96_scope_gate(g,params.ordinary_ready),qcm_96c5_Integer_make(params.scene24_word,g));
}
qcm_96c5_Numeric hair96_numeric() {
    qcm_96c5_Gate g = hair96_gate(params.numeric_ready,params.numeric_origin);
    return qcm_96c5_Numeric_make(qcm_96c5_Integer_make(params.numeric_profile,g),
        hair96_scope_gate(g,params.own_main_nl_cache_ready),
        hair96_scope_gate(g,params.own_main_nv_cache_ready),
        hair96_scope_gate(g,params.own_ambient_cache_ready));
}
qcm_mask96_Origin hair96_mask_origin(uint ready, uint origin, bool qualified) {
    return qcm_mask96_Origin_make(ready==1u,origin,qualified);
}
qcm_mask96_Profile hair96_mask_profile() {
    bool valid = engine_source_record_validated();
    return qcm_mask96_m8_profile(qcm_mask96_ProfileInputs_make(qcm_mask_BoolInput_make(valid,valid),
        qcm_mask_WordsInput_make(valid,params.constant_registers[8]),qcm_mask_WordsInput_make(valid,params.constant_registers[85]),
        qcm_mask_WordsInput_make(valid,params.constant_registers[86]),qcm_mask_WordsInput_make(valid,params.constant_registers[88]),
        qcm_mask_WordsInput_make(valid,params.constant_registers[89]),qcm_mask_WordsInput_make(valid,params.constant_registers[95])));
}
qcm_mask96_Coverage hair96_mask(Surface s) {
    qcm_mask96_Profile profile = hair96_mask_profile();
    bool provided = params.mask_ready==1u;
    bool varying_ok = provided && params.mask_varying_qualified==1u;
    bool center = s.center_clip_position_available && s.sample_index_available;
    // Explicit endpoint cuts, not proof that generic UV/clip are native varyings.
    precise float2 texcoords = select(params.mask_texcoords_source==2u, s.center_uv, params.mask_texcoords_endpoint);
    precise float3 ip = select(params.mask_ip_source==2u, float3(s.center_clip_position.xy, s.center_clip_position.w), params.mask_ip_endpoint);
    bool color_ready = params.mask_color_ready==1u;
    qcm_mask_color_CenterScalar color = qcm_mask96_m8_color(profile,qcm_mask96_ColorInputs_make(
        qcm_mask_U32Input_make(color_ready,params.mask_color_route),
        hair96_mask_origin(params.mask_color_ready,params.mask_color_origin,params.mask_color_qualified==1u),
        qcm_mask_U32Input_make(params.mask_dynamic_ready==1u,params.mask_dynamic_word),
        hair96_mask_origin(params.mask_dynamic_ready,params.mask_dynamic_origin,params.mask_dynamic_qualified==1u),
        qcm_mask_color_VertexInputs_make(qcm_mask_U32Input_make(color_ready,params.mask_color_locator),
            qcm_mask_BoolInput_make(color_ready,params.mask_uniform_producer_qualified==1u),
            qcm_mask_U32Input_make(color_ready,params.mask_packed_color_word),
            qcm_mask_BoolInput_make(color_ready,params.mask_uniform_producer_qualified==1u)),
        qcm_mask_BoolInput_make(color_ready,params.mask_uniform_producer_qualified==1u),
        qcm_mask_ScalarInput_make(color_ready,params.mask_center_scalar),
        qcm_mask_BoolInput_make(color_ready,params.mask_center_scalar_qualified==1u),
        qcm_mask_BoolInput_make(provided,center)));
    bool time_ready = params.time_ready==1u && (params.time_origin==1u || params.time_origin==2u);
    qcm_mask_UV uv = qcm_mask96_m8_uv(profile,qcm_mask_Vec2Input_make(provided,texcoords),
        qcm_mask_BoolInput_make(provided,varying_ok && center),qcm_mask_ScalarInput_make(time_ready,params.scene504_w_time));
    // Actual fine derivatives of this exact final center PS UV, before discard.
    precise float2 fine_x = ddx_fine(uv.value);
    precise float2 fine_y = ddy_fine(uv.value);
    bool frame_ready = params.mask_frame_ready==1u;
    qcm_mask96_Plan plan = qcm_mask96_m8_plan(profile,color,qcm_mask96_PlanInputs_make(
        hair96_mask_origin(params.mask_ready,params.mask_varying_origin,varying_ok && center),
        hair96_mask_origin(params.mask_frame_ready,params.mask_frame_origin,params.mask_frame_qualified==1u),
        hair96_mask_origin(params.mask_derivative_ready,params.mask_derivative_origin,params.mask_derivative_qualified==1u && params.mask_derivative_origin==2u),
        qcm_mask_Vec2Input_make(provided,texcoords),qcm_mask_BoolInput_make(provided,varying_ok && center),
        qcm_mask_ScalarInput_make(time_ready,params.scene504_w_time),qcm_mask_Vec3Input_make(provided,ip),
        qcm_mask_BoolInput_make(provided,varying_ok && center),qcm_mask_Vec2Input_make(frame_ready,params.mask_camera6_xy),
        qcm_mask_ScalarInput_make(frame_ready,params.mask_camera7_x),qcm_mask_ScalarInput_make(frame_ready,params.mask_scene39_z),
        qcm_mask_ScalarInput_make(frame_ready,params.mask_scene39_w),qcm_mask_Vec2Input_make(params.mask_derivative_ready==1u,fine_x),
        qcm_mask_Vec2Input_make(params.mask_derivative_ready==1u,fine_y),qcm_mask_BoolInput_make(params.mask_derivative_ready==1u,params.mask_derivative_qualified==1u && params.mask_derivative_origin==2u),
        qcm_mask_ScalarInput_make(frame_ready,params.mask_camera7_z),qcm_mask_U32Input_make(frame_ready,params.mask_raw_camera7_w),
        qcm_mask_U32Input_make(true,frame.light_count.z),qcm_mask96_Origin_make(true,2u,true)));
    // All actual resource operations execute unconditionally at these planned addresses.
    // A failed plan supplies unconsumed safe coordinates, never successful mask0.
    precise float4 gathered = mask_noise_texture.GatherRed(mask_noise_sampler, float3(engine_physical_uv(plan.address.gather_uv,engine_mask_noise_metrics()), float(int(plan.address.layer_u32))));
    precise float m0 = mask_texture.SampleBias(mask_sampler, engine_physical_uv(plan.taps.uv0,engine_mask_metrics()), 0.0).r;
    precise float m1 = mask_texture.SampleBias(mask_sampler, engine_physical_uv(plan.taps.uv1,engine_mask_metrics()), 0.0).r;
    precise float m2 = mask_texture.SampleBias(mask_sampler, engine_physical_uv(plan.taps.uv2,engine_mask_metrics()), 0.0).r;
    precise float m3 = mask_texture.SampleBias(mask_sampler, engine_physical_uv(plan.taps.uv3,engine_mask_metrics()), 0.0).r;
    bool mask_bound = hair96_local_source()==1u;
    bool noise_bound = hair96_noise_source()==1u;
    qcm_mask96_ViewInputs views = qcm_mask96_ViewInputs_make(
        qcm_mask_WordsInput_make(noise_bound,uint4(hair96_noise_dimensions().xy, hair96_noise_dimensions().z, 0u)),
        qcm_mask_BoolInput_make(mask_bound && noise_bound,true),qcm_mask_BoolInput_make(noise_bound,true),
        qcm_mask_U32Input_make(params.mask_sampler_ready==1u,params.mask_sampler_policy),
        hair96_mask_origin(params.mask_sampler_ready,params.mask_sampler_origin,params.mask_sampler_qualified==1u),
        qcm_mask_BoolInput_make(params.mask_sampler_ready==1u,params.mask_sampler_qualified==1u));
    qcm_mask96_Samples samples = qcm_mask96_Samples_make(qcm_mask_Vec4Input_make(noise_bound,gathered),qcm_mask_BoolInput_make(noise_bound,true),
        qcm_mask_Vec4Input_make(mask_bound,float4(m0, m1, m2, m3)),qcm_mask_BoolInput_make(mask_bound,true),qcm_mask96_Origin_make(true,2u,true));
    qcm_mask96_Coverage result = qcm_mask96_m8_coverage(plan,views,samples);
    if (((params.mask_texcoords_source!=1u && params.mask_texcoords_source!=2u) ||
        (params.mask_ip_source!=1u && params.mask_ip_source!=2u))) {
        return qcm_mask96_coverage_failure(result.issues|qcm_mask_issue_qualification);
    }
    return result;
}
struct Hair96DiffuseMrtOutput {
    float3 diffuse : SV_Target1;
    uint coverage : SV_Coverage;
    float depth : SV_Depth;
};
Hair96DiffuseMrtOutput Hair96DiffuseMrtOutput_make(float3 diffuse, uint coverage, float depth) { Hair96DiffuseMrtOutput result_struct = {diffuse, coverage, depth}; return result_struct; }
Hair96DiffuseMrtOutput hair96_scene_mrt(Surface s, uint sample_index, uint input_coverage) {
    Surface96c5DiffusePreviewAttributes a = evaluate_material(s);
    float opacity_x = ddx_coarse(a.opacity), opacity_y = ddy_coarse(a.opacity);
    uint coverage = engine_coverage(a.opacity, opacity_x, opacity_y, params.engine_alpha_cutoff);
    qcm_SkinPreviewLight light = qcm_skin_preview_light(s, a.normal, surface_lit_roughness(a), surface_lit_f0(a), a.occlusion, float3(0, 0, 0));
    if (!engine_source_record_validated() || frame.light_count.z != 4u || sample_index >= 4u) discard;
    uint bit = 1u << sample_index;
    if ((coverage & input_coverage & bit) == 0u) discard;
    uint2 viewport = engine_preparation_extent.viewport.xy, grid = engine_preparation_extent.grid.xy;
    if (any(viewport == 0u) || any(viewport > 0x3fffffffu) || any(grid != viewport * 2u)
        || any(hair96_depth_dimensions() != grid) || grid.x == 0u
        || qcm_skin_preview_product_high(grid.x, grid.y) != 0u
        || !qcm_96c5_finite4(s.fragment_position) || any(s.fragment_position.xy < 0.0)
        || any(s.fragment_position.xy >= float2(viewport))) discard;
    uint2 cell = uint2(s.fragment_position.xy) * 2u + uint2(sample_index & 1u, sample_index >> 1u);
    uint word = cell.y * grid.x + cell.x;
    if (word >= hair96_status_count()) discard;
    float2 depth = engine_scene_sample_depth.Load(int3(cell, 0)).rg;
    // A donor must exactly match the completed masked primary sample. Skin
    // may admit raster rounding, but must not turn this front sample into SSS.
    if (!qcm_96c5_finite(depth.y) || depth.y != s.fragment_position.z) discard;
    float3 diffuse = light.diffuse * surface_lit_diffuse(a);
    if (!qcm_96c5_finite3(diffuse) || any(diffuse < 0.0)) discard;
    // Preview masked primaries follow skin in the opaque drawing order. A
    // qualified front donor supersedes a skin replay within its D32 rounding
    // window; resolve keeps the ordinary hair HDR and only neighbors read D.
    uint previous;
    InterlockedExchange(engine_preparation_skin_status[word], 0x60000000u, previous);
    return Hair96DiffuseMrtOutput_make(diffuse, coverage & input_coverage & bit, depth.y);
}
Hair96DiffuseMrtOutput fs_hair96_diffuse_mrt(VertexOutputDual input, bool front_facing : SV_IsFrontFace, uint sample_index : SV_SampleIndex, uint input_coverage : SV_Coverage) {
    Surface s = engine_surface_dual_at_sample(input,front_facing,sample_index);
    if (params.preview_scene == 1u && preparation_params.preview_scene == 1u) return hair96_scene_mrt(s, sample_index, input_coverage);
    qcm_mask96_Coverage mask_result = hair96_mask(s);
    qcm_96c5_Gate geometry_gate = hair96_gate(params.geometry_ready,params.geometry_origin);
    qcm_96c5_Gate position_gate = hair96_gate(params.position_ready,params.position_origin);
    qcm_96c5_Gate sample_gate = hair96_gate(params.sample_contract_ready,params.sample_contract_origin);
    precise float front_sign = select(s.front_facing, 1.0, -1.0);
    precise float3 ng_raw = s.raw_world_normal*front_sign;
    precise float3 tangent = s.world_tangent.xyz;
    // Original bitangent is built from raw normal before the front sign.
    precise float3 bitangent = cross(s.raw_world_normal,tangent)*s.world_tangent.w;
    qcm_96c5_VectorResult ng = qcm_96c5_normalize(ng_raw);
    precise float3 dx_ng = ddx_coarse(ng.value);
    precise float3 dy_ng = ddy_coarse(ng.value);
    precise float3 position = select(params.position_origin==2u, s.world_position-frame.camera_exposure.xyz, params.camera_relative_position_endpoint);
    precise float2 texcoords = select(params.color_texcoords_origin==2u, s.uv, params.color_texcoords_endpoint);
    qcm_96c5_ColorUV color_uv = qcm_96c5_color_uv(qcm_96c5_ColorUVInputs_make(hair96_raw(),texcoords,
        hair96_gate(params.color_texcoords_ready,params.color_texcoords_origin),
        qcm_96c5_Scalar_make(params.scene504_w_time,hair96_gate(params.time_ready,params.time_origin))));
    precise float4 c = color_texture.Sample(color_sampler, engine_physical_uv(color_uv.value,engine_color_metrics()));
    precise float4 n = normal_texture.Sample(normal_sampler, engine_physical_uv(color_uv.value,engine_normal_metrics()));
    precise float4 side = side_texture.Sample(side_sampler, engine_physical_uv(color_uv.value,engine_side_metrics()));
    qcm_96c5_Surface material = qcm_96c5_surface(qcm_96c5_SurfaceInputs_make(hair96_raw(),hair96_scope(),
        qcm_96c5_Row_make(c,qcm_96c5_Gate_make(hair96_local_source(),hair96_local_source())),
        qcm_96c5_Row_make(n,qcm_96c5_Gate_make(hair96_local_source(),hair96_local_source())),
        qcm_96c5_Row_make(side,qcm_96c5_Gate_make(hair96_local_source(),hair96_local_source())),
        params.instance_tint_words,hair96_gate(params.tint_ready,params.tint_origin),
        qcm_96c5_Vector_make(ng_raw,geometry_gate),qcm_96c5_Vector_make(tangent,geometry_gate),
        qcm_96c5_Vector_make(bitangent,geometry_gate),qcm_96c5_Scalar_make(front_sign,geometry_gate),sample_gate));
    qcm_96c5_Filtered filtered = qcm_96c5_filtered(material,qcm_96c5_FilterInputs_make(qcm_96c5_Vector_make(ng_raw,geometry_gate),
        qcm_96c5_Vector_make(dx_ng,geometry_gate),qcm_96c5_Vector_make(dy_ng,geometry_gate),
        qcm_96c5_Scalar_make(params.camera9_z,geometry_gate),hair96_scope_gate(hair96_gate(params.filter_quad_ready,params.filter_quad_origin),select(params.filter_quad_origin==2u, 1u, 0u))));
    qcm_96c5_View view = qcm_96c5_view(material,qcm_96c5_Vector_make(position,position_gate));
    // Coarse derivatives of this exact same own-material SAT Nv, before discard.
    precise float dx_nv = ddx_coarse(view.sat_nv);
    precise float dy_nv = ddy_coarse(view.sat_nv);
    qcm_96c5_Gate fg = hair96_gate(params.front_ready,params.front_origin);
    qcm_96c5_Front front = qcm_96c5_front(qcm_96c5_FrontInputs_make(qcm_96c5_Vector_make(params.front_cut_6644,fg),
        qcm_96c5_Vector_make(params.irradiance_cut_6647,fg),qcm_96c5_Scalar_make(params.scene30_x,fg),
        qcm_96c5_Integer_make(params.scene30_w_word,fg),qcm_96c5_Integer_make(params.mapped724_word,fg),
        qcm_96c5_Scalar_make(params.mapped724_w,fg),qcm_96c5_Scalar_make(params.source6118,fg),fg));
    qcm_96c5_Gate mg = hair96_gate(params.main_ready,params.main_origin);
    qcm_96c5_Gate lut_gate = hair96_gate(params.lut_sampler_ready,params.lut_sampler_origin);
    qcm_96c5_MainInputs main_before_sample = qcm_96c5_MainInputs_make(hair96_numeric(),qcm_96c5_Row_make(params.scene82,mg),
        qcm_96c5_Vector_make(params.scene83,mg),qcm_96c5_Integer_make(params.scene85_word,mg),qcm_96c5_Scalar_make(params.scene85_z,mg),
        qcm_96c5_LutSample_make(((float4)(0.0)),((float2)(0.0)),0.0,qcm_96c5_Gate_make(0u,0u)));
    // main_plan never consumes its LUT payload; the actual LUT follows its own UV.
    qcm_96c5_MainPlan main_plan = qcm_96c5_main_plan(material,filtered,view,front,main_before_sample);
    qcm_96c5_LutRequest ambient_request = qcm_96c5_lut_request(view.sat_nv,filtered.g);
    precise float4 ambient_lut = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(ambient_request.uv,engine_brdf_energy_metrics()), ambient_request.lod);
    precise float4 main_lut = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(main_plan.lut.uv,engine_brdf_energy_metrics()), main_plan.lut.lod);
    // All derivatives, implicit samples and Gather above precede every varying_ok discard.
    if ((mask_result.computed!=1u || mask_result.issues!=0u || mask_result.zero_coverage_discard!=0u ||
        frame.light_count.z!=4u || frame.light_count.y==0u || sample_index>=4u)) { discard; }
    uint bit = 1u<<sample_index;
    if (((input_coverage&bit)==0u || (mask_result.mask_bits&bit)==0u)) { discard; }
    uint2 viewport = engine_preparation_extent.viewport.xy;
    if ((any(viewport==((uint2)(0u))) || any(viewport>((uint2)(0x3fffffffu))))) { discard; }
    uint2 grid = engine_preparation_extent.grid.xy;
    if ((any(grid!=viewport*2u) || any(hair96_depth_dimensions()!=grid) ||
        !qcm_96c5_finite4(s.fragment_position) || any(s.fragment_position.xy<((float2)(0.0))) ||
        any(s.fragment_position.xy>=((float2)(viewport))))) { discard; }
    uint2 pixel = ((uint2)(s.fragment_position.xy));
    uint2 cell = pixel*2u+uint2(sample_index&1u, sample_index>>1u);
    if ((any(cell>=grid))) { discard; }
    // Exact u32 overflow check without the division form rejected by NVVM.
    if (grid.x == 0u || qcm_skin_preview_product_high(grid.x, grid.y) != 0u) { discard; }
    uint word = cell.y*grid.x+cell.x;
    if ((word>=hair96_status_count())) { discard; }
    precise float4 depth_pair = engine_scene_sample_depth.Load(int3(((int2)(cell)), 0));
    if ((!qcm_96c5_finite(depth_pair.g) || depth_pair.g!=s.fragment_position.z)) { discard; }
    if ((params.preview_d_ready!=1u || color_uv.computed!=1u || color_uv.issues!=0u ||
        ng.computed!=1u || material.computed!=1u || filtered.computed!=1u || view.computed!=1u ||
        front.computed!=1u || main_plan.computed!=1u || ambient_request.computed!=1u ||
        (material.issues|filtered.issues|view.issues|front.issues|main_plan.issues|ambient_request.issues)!=0u ||
        hair96_brdf_source()!=1u || qcm_96c5_gate(lut_gate)!=0u)) { discard; }
    qcm_96c5_Gate ag = hair96_gate(params.ambient_ready,params.ambient_origin);
    qcm_96c5_Gate quad = hair96_scope_gate(hair96_gate(params.same_nv_quad_ready,params.same_nv_quad_origin),select(params.same_nv_quad_origin==2u, 1u, 0u));
    qcm_96c5_AmbientInputs ambient_inputs = qcm_96c5_AmbientInputs_make(hair96_numeric(),
        qcm_96c5_LutSample_make(ambient_lut,ambient_request.uv,ambient_request.lod,lut_gate),
        qcm_96c5_Scalar_make(params.camera5_x,ag),qcm_96c5_Scalar_make(params.scene235_y,ag),params.scene383_zw,ag,
        qcm_96c5_Row_make(params.scene384,ag),qcm_96c5_Scalar_make(params.entity8,ag),qcm_96c5_Scalar_make(params.entity12,ag),
        qcm_96c5_Scalar_make(params.entity16,ag),qcm_96c5_Row_make(params.entity32,ag),qcm_96c5_Row_make(params.entity48,ag),
        qcm_96c5_Row_make(params.entity_environment,ag),params.entity_direction_words,ag,
        qcm_96c5_Vector_make(params.scene196,ag),qcm_96c5_Vector_make(position,position_gate),qcm_96c5_Row_make(params.scene8,ag),
        qcm_96c5_Vector_make(params.scene7,ag),qcm_96c5_Scalar_make(dx_nv,quad),qcm_96c5_Scalar_make(dy_nv,quad),quad);
    qcm_96c5_Ambient ambient = qcm_96c5_ambient(material,filtered,view,front,ambient_inputs);
    qcm_96c5_MainInputs main_inputs = qcm_96c5_MainInputs_make(hair96_numeric(),qcm_96c5_Row_make(params.scene82,mg),
        qcm_96c5_Vector_make(params.scene83,mg),qcm_96c5_Integer_make(params.scene85_word,mg),qcm_96c5_Scalar_make(params.scene85_z,mg),
        qcm_96c5_LutSample_make(main_lut,main_plan.lut.uv,main_plan.lut.lod,lut_gate));
    qcm_96c5_VectorResult main = qcm_96c5_main(material,view,main_plan,main_inputs);
    qcm_96c5_DResult incoming = qcm_96c5_d(material,ambient,main,
        qcm_96c5_Integer_make(params.local_light_count,hair96_gate(params.local_count_ready,params.local_count_origin)));
    qcm_96c5_Target1 terminal = qcm_96c5_target1(material,incoming,
        qcm_96c5_Scalar_make(params.entity_e,hair96_gate(params.entity_e_ready,params.entity_e_origin)),
        hair96_scope_gate(hair96_gate(params.scope_ready,params.scope_origin),params.ordinary_ready));
    if ((terminal.computed!=1u || terminal.issues!=0u || !qcm_96c5_finite4(terminal.rgba) ||
        any(terminal.rgba.xyz<((float3)(0.0))))) { discard; }
    uint old = hair96_status_or(word, 0x60000000u);
    bool old_donor = (old&0x20000000u)!=0u;
    bool old_dvalid = (old&0x40000000u)!=0u;
    // Normal Target1 replacement cannot resolve skin/hair mixed-role ownership.
    // Sticky issue bits are never cleared or promoted to successful donor evidence.
    if (((old&0x90000000u)!=0u || old_donor!=old_dvalid || (old&0x0fffffffu)!=0u)) {
        hair96_status_or(word, 0x800000u); discard;
    }
    return Hair96DiffuseMrtOutput_make(terminal.rgba.xyz,mask_result.mask_bits&bit,s.fragment_position.z);
}

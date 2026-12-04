// requires: cod_nog
// Complete value records and forward-used function declarations.
struct qcm_F323Layer {
    float3 rgb;
    float s;
    float g;
    float2 xy;
    // Occlusion: t72.b (F2017, consumed by lighting F5277 / F5424).
    float o;
    float3 e;
    bool valid;
};
struct qcm_F323Fit { float value; bool valid; };
struct qcm_F323Uv { float2 value; bool valid; };
qcm_F323Layer qcm_F323Layer_make(float3 rgb, float s, float g, float2 xy, float o, float3 e, bool valid);
float qcm_f323_byte(uint word, uint index);
float qcm_f323_half_lo(uint word);
float qcm_f323_half_hi(uint word);
float3 qcm_f323_packed3(uint word);
qcm_F323Layer qcm_f323_layer_local(uint4 words, uint4 r86, uint4 r87, uint4 r88, uint4 r89, float3 tint, float4 c, float4 n, float4 t, float4 em, bool layer0);
qcm_F323Fit qcm_F323Fit_make(float value, bool valid);
qcm_F323Fit qcm_f323_g_fit(float g, float p);
qcm_F323Layer qcm_f323_layer_blend_all(qcm_F323Layer prev, qcm_F323Layer cur, uint flags, float w);
qcm_F323Uv qcm_F323Uv_make(float2 value, bool valid);
bool qcm_f323_finite(float v);
bool qcm_f323_finite2(float2 v);
bool qcm_f323_finite3(float3 v);
bool qcm_f323_finite4(float4 v);
qcm_F323Uv qcm_f323_uv(uint4 words, uint4 r89, float2 uv, uint scope, uint instance_offset);
float3 qcm_f323_tint(uint4 words, uint4 r88, uint scope, uint instance_word);
bool qcm_f323_layer_valid(qcm_F323Layer l);
// requires: qcm_layered, qcm_f323_layer_ops
// F323 material-local layer algebra and raw UV decoding.
// The material provider validates active features; runtime endpoints remain preview inputs.
// Source: original f323 full DXIL; lighting/VS/native descriptor equivalence pending.

qcm_F323Layer qcm_F323Layer_make(float3 rgb, float s, float g, float2 xy, float o, float3 e, bool valid) { qcm_F323Layer result_struct = {rgb, s, g, xy, o, e, valid}; return result_struct; }

float qcm_f323_byte(uint word, uint index) {
    return float((word >> (8u * index)) & 255u) * 0.003921568859368563;
}

float qcm_f323_half_lo(uint word) {
    return float2(f16tof32((word) & 65535u), f16tof32((word) >> 16u)).x;
}

float qcm_f323_half_hi(uint word) {
    return float2(f16tof32((word) & 65535u), f16tof32((word) >> 16u)).y;
}

// 11/11/10 packed halves (SSA799..807): ((w << 4) & 32752), ((w >> 7) & 32752), (w >> 22) << 5.
float3 qcm_f323_packed3(uint word) {
    return float3(qcm_f323_half_lo((word << 4u) & 32752u), qcm_f323_half_lo((word >> 7u) & 32752u), qcm_f323_half_lo((word >> 22u) << 5u));
}



// One layer's local values (SSA1522..2091). `c`, `n`, `t`, `em` are the colour,
// normal/G, tint-mask and emissive samples at the layer UV. The admitted later layers
// have no emissive slot here; all own admitted flags bit9 are clear.
qcm_F323Layer qcm_f323_layer_local(uint4 words, uint4 r86, uint4 r87, uint4 r88, uint4 r89, float3 tint, float4 c, float4 n, float4 t, float4 em, bool layer0) {
    uint flags = words.x;
    qcm_F323Layer result_value = (qcm_F323Layer)0;
    result_value.valid = qcm_f323_finite3(tint);
    precise float m = select(qcm_lay_bit(flags, 12u), t.r, 1.0);                           // F1529, F2373-2377
    precise float3 reference = float3(qcm_f323_byte(r88.y, 0u), qcm_f323_byte(r88.y, 1u), qcm_f323_byte(r88.y, 2u)); // F1534-1547
    precise float3 slope = float3(qcm_f323_half_lo(r88.z), qcm_f323_half_hi(r88.z), qcm_f323_half_lo(r88.w));     // F1565-1575
    if (qcm_lay_bit(flags, 7u)) {
        precise float s0 = (c.a * float(r86.x & 255u) + float((r86.x >> 8u) & 255u)) * 0.003921568393707275; // F1805-1812
        if (qcm_lay_bit(flags, 29u)) {
            // Remap (F1813-1871).
            precise float3 remap = (qcm_native_approx_sqrt(c.rgb) - reference) * slope + tint;
            result_value.valid = result_value.valid && qcm_f323_finite3(reference) && qcm_f323_finite3(slope) && qcm_f323_finite3(remap);
            precise float3 x = saturate(remap);
            result_value.rgb = lerp(c.rgb, x * x, m);
            precise float alpha = (float(r88.x >> 24u) - float(r88.y >> 24u)) * 0.003921568859368563;
            result_value.s = s0 + (saturate(s0 + alpha) - s0) * m;
        } else if (qcm_lay_bit(flags, 31u)) {
            // Nonlinear (F1873-1906).
            result_value.valid = result_value.valid && all(tint >= ((float3)(0.0))) && all(c.rgb >= ((float3)(0.0)));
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
        cod_Nog nog = cod_decode_nog(n, r86.y);
        precise float g0 = nog.gloss;
        precise float g = g0;
        if (qcm_lay_bit(flags, 30u)) {
            precise float g_remap = (g0 - qcm_f323_half_hi(r89.x)) * qcm_f323_half_lo(r89.x) + qcm_f323_half_lo(r89.y);
            result_value.valid = result_value.valid && qcm_f323_finite(g0) && qcm_f323_finite(g_remap);
            g = g0 + (saturate(g_remap) - g0) * m;
        }
        result_value.g = g;
        result_value.valid = result_value.valid && qcm_f323_finite(nog.normal_length_squared)
            && nog.normal_length_squared > 0.0;
        result_value.xy = nog.normal_xy;
        result_value.o = nog.ambient_occlusion;
    } else {
        result_value.g = 0.3499999940395355;                                          // F2014
        result_value.xy = ((float2)(0.0));
        result_value.o = 1.0;
    }
    if (qcm_lay_bit(flags, 9u)) {
        // Emissive (F1933-1960): sample × r87 w1 colour × cb30.x (runtime).
        precise float3 sample_value = em.rgb;
        if (qcm_lay_bit(flags, 20u)) { sample_value *= params.emissive_bit20_scale; }
        result_value.e = sample_value * qcm_f323_packed3(r87.y) * params.emissive_scale;
    } else {
        result_value.e = ((float3)(0.0));
    }
    return result_value;
}

// Rational G blend of aux mode 1 (F2299-2317).

qcm_F323Fit qcm_F323Fit_make(float value, bool valid) { qcm_F323Fit result_struct = {value, valid}; return result_struct; }
qcm_F323Fit qcm_f323_g_fit(float g, float p) {
    precise float a = g + p;
    precise float q = g * g + p * p;
    precise float num = -0.5378680229187012 - 0.2197120040655136 * g * p + 1.2011669874191284 * a - 0.6588339805603027 * q;
    precise float den = 1.0 - 0.9708290100097656 * g * p - 0.10325700044631958 * a + 0.2540990114212036 * q;
    precise float quotient = num / den;
    return qcm_F323Fit_make(saturate(quotient), qcm_f323_finite(a) && qcm_f323_finite(q)
        && qcm_f323_finite(num) && qcm_f323_finite(den) && den != 0.0 && qcm_f323_finite(quotient));
}

// Composite of layer k > 0 over `prev` with weight w (F2123-2377).
qcm_F323Layer qcm_f323_layer_blend_all(qcm_F323Layer prev, qcm_F323Layer cur, uint flags, float w) {
    qcm_F323Layer result_value = prev;
    result_value.valid = prev.valid && cur.valid;
    precise float w7 = select(qcm_lay_bit(flags, 7u), w, 0.0);
    precise float w9 = select(qcm_lay_bit(flags, 9u), w, 0.0);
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
    bool normal_on = qcm_lay_bit(flags, 8u);
    precise float w25 = select(normal_on && qcm_lay_bit(flags, 25u), w, 0.0);
    precise float w26 = select(normal_on && qcm_lay_bit(flags, 26u), w, 0.0);
    precise float w27 = select(normal_on && qcm_lay_bit(flags, 27u), w, 0.0);
    uint aux = (flags >> 2u) & 3u;
    if (aux == 0u) {
        result_value.xy = prev.xy + w25 * (cur.xy - prev.xy);
        result_value.o = prev.o + w26 * (cur.o - prev.o);
        result_value.g = prev.g + w27 * (cur.g - prev.g);
    } else if (aux == 1u) {
        result_value.xy = prev.xy + w25 * cur.xy;
        result_value.o = prev.o + (min(prev.o, cur.o) - prev.o) * w26;
        qcm_F323Fit fit = qcm_f323_g_fit(cur.g, prev.g);
        result_value.valid = result_value.valid && fit.valid;
        result_value.g = prev.g + (fit.value - prev.g) * w27;
    } else if (aux == 2u) {
        result_value.xy = prev.xy + w25 * cur.xy;
        result_value.o = prev.o + (min(prev.o, cur.o) - prev.o) * w26;
        result_value.g = prev.g + w27 * (cur.g - prev.g);
    }
    return result_value;
}

/** @brief 自身 PS45a0 辅助模式一的光泽拟合，先形成两层光泽的乘积再应用系数。
 * @param[in] g 当前层已核验的归一化光泽，范围为 [0,1]。
 * @param[in] p 前层已核验的归一化光泽，范围为 [0,1]。
 * @note 二进制32乘法次序由原程序决定；提供方仅在已证输入域中选择此数值核。
 */
qcm_F323Fit qcm_f323_g_fit_product_order(float g, float p) {
    precise float a = g + p;
    precise float q = g * g + p * p;
    precise float product = g * p;
    precise float num = -0.5378680229187012 - product * 0.2197120040655136 + a * 1.2011669874191284 - q * 0.6588339805603027;
    precise float den = 1.0 - product * 0.9708290100097656 - a * 0.10325700044631958 + q * 0.2540990114212036;
    precise float quotient = num / den;
    return qcm_F323Fit_make(saturate(quotient), qcm_f323_finite(a) && qcm_f323_finite(q)
        && qcm_f323_finite(product) && qcm_f323_finite(num) && qcm_f323_finite(den)
        && den != 0.0 && qcm_f323_finite(quotient));
}

/** @brief 为已资格的源分支选择有序光泽拟合，并复用其余颜色、法线、AO 和发光折叠。
 * @note 辅助模式一同时使用自身拟合的有效性；调用方已核验原图、权重与两层输入。
 */
qcm_F323Layer qcm_f323_layer_blend_product_gloss(qcm_F323Layer prev, qcm_F323Layer cur, uint flags, float w) {
    qcm_F323Layer result = qcm_f323_layer_blend_all(prev,cur,flags,w);
    if (((flags >> 2u) & 3u) == 1u) {
        precise float w27 = select(qcm_lay_bit(flags,8u) && qcm_lay_bit(flags,27u),w,0.0);
        qcm_F323Fit fit = qcm_f323_g_fit_product_order(cur.g,prev.g);
        result.g = prev.g + (fit.value - prev.g) * w27;
        // Replace the previous leaf's validity too; it is not a new source consumer.
        result.valid = prev.valid && cur.valid && fit.valid;
    }
    return result;
}

// Layer k > 0 weight (F1072-1093, F1095-1133, F1970-2020): COLOR channel
// sel = (flags >> 4) & 7 (4 = the layer index), times the gate's R at UV0,
// times the mask's R at the layer UV when flags bit10 (bit23 thresholds it).




qcm_F323Uv qcm_F323Uv_make(float2 value, bool valid) { qcm_F323Uv result_struct = {value, valid}; return result_struct; }
bool qcm_f323_finite(float v) { return (asuint(v) & 0x7f800000u) != 0x7f800000u; }
bool qcm_f323_finite2(float2 v) { return qcm_f323_finite(v.x) && qcm_f323_finite(v.y); }
bool qcm_f323_finite3(float3 v) { return qcm_f323_finite(v.x) && qcm_f323_finite(v.y) && qcm_f323_finite(v.z); }
bool qcm_f323_finite4(float4 v) { return qcm_f323_finite3(v.xyz) && qcm_f323_finite(v.w); }

/** @brief 对解码后的分层 UV 应用原生中心伸缩、缩放、旋转和偏移。 */
qcm_F323Uv qcm_f323_uv_values(float2 uv, float2 offset, float2 scale, float angle0,
    float2 centring, float2 scroll, float spin) {
    precise float time = params.uv_time;
    // Preserve time*0/frac/trig even in this selected static domain.
    precise float sx = time * scroll.x; precise float sy = time * scroll.y; precise float sa = time * spin;
    precise float ox = frac(sx) + offset.x; precise float oy = frac(sy) + offset.y;
    precise float ar = frac(sa) * 6.2831854820251465; precise float angle = ar + angle0;
    precise float sine = sin(angle); precise float cosine = cos(angle); precise float minus_sine = -0.0 - sine;
    precise float cx = uv.x + -0.5; precise float cy = uv.y + -0.5;
    precise float px = cx * centring.x; precise float py = cy * centring.y;
    precise float bx = px + 0.5; precise float by = py + 0.5;
    precise float x = bx * scale.x; precise float y = by * scale.y;
    precise float rx = x * cosine; precise float ry = x * sine;
    precise float vx = mad(minus_sine, y, rx); precise float vy = mad(cosine, y, ry);
    precise float2 result = float2(ox + vx, oy + vy);
    bool valid = qcm_f323_finite2(uv) && qcm_f323_finite2(offset) && qcm_f323_finite2(scale)
        && all(scale > ((float2)(0.0))) && qcm_f323_finite(angle0) && qcm_f323_finite2(centring)
        && qcm_f323_finite2(scroll) && qcm_f323_finite(spin) && qcm_f323_finite(time)
        && qcm_f323_finite(sx) && qcm_f323_finite(sy) && qcm_f323_finite(sa)
        && qcm_f323_finite(ox) && qcm_f323_finite(oy) && qcm_f323_finite(ar) && qcm_f323_finite(angle)
        && qcm_f323_finite(sine) && qcm_f323_finite(cosine) && qcm_f323_finite(px) && qcm_f323_finite(py)
        && qcm_f323_finite(bx) && qcm_f323_finite(by) && qcm_f323_finite(x) && qcm_f323_finite(y)
        && qcm_f323_finite(rx) && qcm_f323_finite(ry) && qcm_f323_finite(vx) && qcm_f323_finite(vy) && qcm_f323_finite2(result);
    // Address safety only. A failed plan never becomes a valid source input.
    return qcm_F323Uv_make(select(valid, result, ((float2)(0.0))), valid);
}

// Own PS SSA856/858 -> 963/964; t8.space1 flags@192+4*k and
// UV offset half-word@12+24*k are explicitly authored, never inferred from key.
qcm_F323Uv qcm_f323_uv(uint4 words, uint4 r89, float2 uv, uint scope, uint instance_offset) {
    precise float2 offset = float2(f16tof32((words.w) & 65535u), f16tof32((words.w) >> 16u));
    if (qcm_lay_bit(words.y, 26u) && (scope & 4u) != 0u) { offset = float2(f16tof32((instance_offset) & 65535u), f16tof32((instance_offset) >> 16u)); }
    precise float2 scale = float2(qcm_f323_half_lo((words.z << 4u) & 32752u), qcm_f323_half_lo((words.z >> 7u) & 32752u));
    precise float angle0 = qcm_f323_half_lo((words.z >> 22u) << 5u);
    precise float2 centring = float2(f16tof32((r89.w) & 65535u), f16tof32((r89.w) >> 16u));
    precise float2 scroll = float2(f16tof32((r89.z) & 65535u), f16tof32((r89.z) >> 16u));
    precise float spin = qcm_f323_half_hi(r89.y);
    return qcm_f323_uv_values(uv, offset, scale, angle0, centring, scroll, spin);
}

// Own SSA945..947: EXEC bit25 chooses instance packed tint only for scope bit3.
float3 qcm_f323_tint(uint4 words, uint4 r88, uint scope, uint instance_word) {
    precise float3 value = float3(qcm_f323_byte(r88.x,0u), qcm_f323_byte(r88.x,1u), qcm_f323_byte(r88.x,2u));
    if (qcm_lay_bit(words.y,25u) && (scope & 8u) != 0u) { value = qcm_f323_packed3(instance_word); }
    return value;
}

bool qcm_f323_layer_valid(qcm_F323Layer l) {
    return l.valid && qcm_f323_finite3(l.rgb) && all(l.rgb >= ((float3)(0.0))) && qcm_f323_finite(l.s)
        && qcm_f323_finite(l.g) && qcm_f323_finite2(l.xy) && qcm_f323_finite(l.o) && qcm_f323_finite3(l.e);
}

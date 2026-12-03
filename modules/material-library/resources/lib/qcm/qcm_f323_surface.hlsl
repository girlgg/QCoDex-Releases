// requires: qcm_layered
// Own f3233b08 local/loop material reference. All SSA numbers are this PS.
// Sampling and descriptor selection are caller obligations, not recovered here.
// Finite reference domain; fast/native execution identity remains unverified.
struct qcm_F323SurfaceFields {
    float2 xy; float3 colour; float3 emission;
    float3 mfp; float3 side_colour; float s; float coverage;
    float g; float ao; float film; float amount; float side_weight;
    float exec17; float threshold; float m; float carry701; float carry702;
    float tracking;
};
struct qcm_F323SurfaceResult { qcm_F323SurfaceFields value; uint issues; uint computed; };
struct qcm_F323SurfaceInput {
    uint4 words; uint4 r86; uint4 r87; uint4 r88; uint4 r89;
    uint raw232; uint raw272;
    float3 selected_tint; float4 basis;
    float4 colour_sample; float tint_sample; float4 normal_sample; float3 side_sample;
    float3 emission_sample; float3 emission_prefix; float scene4_x; uint special601;
    uint3 raw_gate; uint3 sample_gate; uint3 emission_gate;
};
qcm_F323SurfaceInput qcm_F323SurfaceInput_make(uint4 words, uint4 r86, uint4 r87, uint4 r88, uint4 r89, uint raw232, uint raw272, float3 selected_tint, float4 basis, float4 colour_sample, float tint_sample, float4 normal_sample, float3 side_sample, float3 emission_sample, float3 emission_prefix, float scene4_x, uint special601, uint3 raw_gate, uint3 sample_gate, uint3 emission_gate) { qcm_F323SurfaceInput result_struct = {words, r86, r87, r88, r89, raw232, raw272, selected_tint, basis, colour_sample, tint_sample, normal_sample, side_sample, emission_sample, emission_prefix, scene4_x, special601, raw_gate, sample_gate, emission_gate}; return result_struct; }
struct qcm_F323SurfaceResponse {
    float3 cd; float3 f0; float g; uint issues; uint computed;
};
static const uint QCM_F323_S_MISSING = 1u;
static const uint QCM_F323_S_QUALIFICATION = 2u;
static const uint QCM_F323_S_NONFINITE = 4u;
static const uint QCM_F323_S_DOMAIN = 8u;
uint qcm_f323_s_gate(uint3 x) {
    if (x.x != 1u) { return QCM_F323_S_MISSING; }
    if (x.y != 1u || (x.z != 1u && x.z != 2u)) { return QCM_F323_S_QUALIFICATION; }
    return 0u;
}
bool qcm_f323_s_bit(uint x, uint bit) { return (x & (1u << bit)) != 0u; }
bool qcm_f323_s_finite(float x) { return (asuint(x) & 0x7f800000u) != 0x7f800000u; }
bool qcm_f323_s_finite2(float2 x) { return qcm_f323_s_finite(x.x) && qcm_f323_s_finite(x.y); }
bool qcm_f323_s_finite3(float3 x) { return qcm_f323_s_finite2(x.xy) && qcm_f323_s_finite(x.z); }
bool qcm_f323_s_finite4(float4 x) { return qcm_f323_s_finite3(x.xyz) && qcm_f323_s_finite(x.w); }
bool qcm_f323_s_fields_finite(qcm_F323SurfaceFields x) {
    return qcm_f323_s_finite2(x.xy) && qcm_f323_s_finite3(x.colour) && qcm_f323_s_finite3(x.emission)
        && qcm_f323_s_finite3(x.mfp) && qcm_f323_s_finite3(x.side_colour)
        && qcm_f323_s_finite(x.s) && qcm_f323_s_finite(x.coverage) && qcm_f323_s_finite(x.g)
        && qcm_f323_s_finite(x.ao) && qcm_f323_s_finite(x.film) && qcm_f323_s_finite(x.amount)
        && qcm_f323_s_finite(x.side_weight) && qcm_f323_s_finite(x.exec17)
        && qcm_f323_s_finite(x.threshold) && qcm_f323_s_finite(x.m)
        && qcm_f323_s_finite(x.carry701) && qcm_f323_s_finite(x.carry702) && qcm_f323_s_finite(x.tracking);
}
qcm_F323SurfaceResult qcm_f323_s_fail(uint issues) {
    // Missing result storage; the caller must not consume it as a successful endpoint.
    qcm_F323SurfaceResult r = (qcm_F323SurfaceResult)0; r.issues = issues; return r;
}
qcm_F323SurfaceResult qcm_f323_s_empty() {
    // Original %677..703 initial phi, not a sampled/processed source fallback.
    qcm_F323SurfaceResult r = (qcm_F323SurfaceResult)0; r.computed = 1u; return r;
}
float qcm_f323_s_byte(uint word, uint lane) {
    return float((word >> (8u * lane)) & 255u) * 0.003921568859368563;
}
float3 qcm_f323_s_packed(uint word) {
    return float3(float2(f16tof32(((word << 4u) & 32752u) & 65535u), f16tof32(((word << 4u) & 32752u) >> 16u)).x, float2(f16tof32(((word >> 7u) & 32752u) & 65535u), f16tof32(((word >> 7u) & 32752u) >> 16u)).x, float2(f16tof32(((word >> 22u) << 5u) & 65535u), f16tof32(((word >> 22u) << 5u) >> 16u)).x);
}
qcm_F323SurfaceResult qcm_f323_s_local(qcm_F323SurfaceInput x) {
    uint raw_issues = qcm_f323_s_gate(x.raw_gate);
    if (raw_issues != 0u) { return qcm_f323_s_fail(raw_issues); }
    uint flags = x.words.x;
    // %1539/43/47 and %1554/58/62: raw tint is independent of selected instance tint.
    precise float3 reference = float3(qcm_f323_s_byte(x.r88.y,0u), qcm_f323_s_byte(x.r88.y,1u), qcm_f323_s_byte(x.r88.y,2u));
    precise float3 raw_tint = float3(qcm_f323_s_byte(x.r88.x,0u), qcm_f323_s_byte(x.r88.x,1u), qcm_f323_s_byte(x.r88.x,2u));
    // All original executed raw half producers %1569..1667, even if a later flag is clear.
    precise float2 slopes_xy = float2(f16tof32((x.r88.z) & 65535u), f16tof32((x.r88.z) >> 16u));
    precise float slope_z = float2(f16tof32((x.r88.w) & 65535u), f16tof32((x.r88.w) >> 16u)).x;
    precise float emission_red = float2(f16tof32(((x.r87.z >> 22u) << 5u) & 65535u), f16tof32(((x.r87.z >> 22u) << 5u) >> 16u)).x;
    precise float2 g_pair = float2(f16tof32((x.r89.x) & 65535u), f16tof32((x.r89.x) >> 16u));
    precise float g_add = float2(f16tof32((x.r89.y) & 65535u), f16tof32((x.r89.y) >> 16u)).x;
    precise float threshold = float2(f16tof32(((x.r86.w >> 22u) << 5u) & 65535u), f16tof32(((x.r86.w >> 22u) << 5u) >> 16u)).x;
    precise float2 film_pair = float2(f16tof32((x.r87.w) & 65535u), f16tof32((x.r87.w) >> 16u));
    precise float amount_half = float2(f16tof32((x.raw232) & 65535u), f16tof32((x.raw232) >> 16u)).x;
    precise float3 side_reference = qcm_f323_s_packed(x.raw272);
    if (!qcm_f323_s_finite2(slopes_xy) || !qcm_f323_s_finite(slope_z)
        || !qcm_f323_s_finite(emission_red) || !qcm_f323_s_finite2(g_pair) || !qcm_f323_s_finite(g_add)
        || !qcm_f323_s_finite(threshold) || !qcm_f323_s_finite2(film_pair)
        || !qcm_f323_s_finite(amount_half) || !qcm_f323_s_finite3(side_reference)) {
        return qcm_f323_s_fail(QCM_F323_S_NONFINITE);
    }
    bool sampling_needed = (flags & (128u|256u|512u|4096u|507904u)) != 0u;
    if (sampling_needed) {
        uint si = qcm_f323_s_gate(x.sample_gate);
        if (si != 0u) { return qcm_f323_s_fail(si); }
    }
    precise float mask = 1.0;
    if (qcm_f323_s_bit(flags,12u)) {
        if (!qcm_f323_s_finite(x.tint_sample)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
        mask = x.tint_sample;
    }
    qcm_F323SurfaceResult r = (qcm_F323SurfaceResult)0;
    // %1802..1927. Original true/false branches retained in the branch map.
    if (qcm_f323_s_bit(flags,7u)) {
        if (!qcm_f323_s_finite4(x.colour_sample)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
        precise float s_product = x.colour_sample.a * float(x.r86.x & 255u);
        precise float s_sum = s_product + float((x.r86.x >> 8u) & 255u);
        precise float s0 = s_sum * 0.003921568393707275;
        if (!qcm_f323_s_finite(s_product) || !qcm_f323_s_finite(s_sum) || !qcm_f323_s_finite(s0)) {
            return qcm_f323_s_fail(QCM_F323_S_NONFINITE);
        }
        if (qcm_f323_s_bit(flags,29u)) {
            int3 half_word = asint(x.colour_sample.rgb) >> ((uint3)(1u));
            if (any(half_word < ((int3)(-550020473)))) { return qcm_f323_s_fail(QCM_F323_S_DOMAIN); }
            precise float3 approx = qcm_native_approx_sqrt(x.colour_sample.rgb);
            precise float3 difference = approx - reference;
            precise float3 product = difference * float3(slopes_xy, slope_z);
            precise float3 added = product + raw_tint; // %1847..1849, never selected_tint.
            precise float3 remapped = saturate(added);
            precise float3 squared = remapped * remapped;
            precise float3 delta = squared - x.colour_sample.rgb;
            precise float3 weighted = delta * mask;
            r.value.colour = weighted + x.colour_sample.rgb;
            precise float alpha_difference = float(x.r88.x >> 24u) - float(x.r88.y >> 24u);
            precise float alpha = alpha_difference * 0.003921568859368563;
            precise float alpha_sum = s0 + alpha;
            precise float alpha_sat = saturate(alpha_sum);
            precise float alpha_delta = alpha_sat - s0;
            precise float alpha_weighted = alpha_delta * mask;
            r.value.s = alpha_weighted + s0;
            if (!qcm_f323_s_finite3(approx) || !qcm_f323_s_finite3(difference) || !qcm_f323_s_finite3(product)
                || !qcm_f323_s_finite3(added) || !qcm_f323_s_finite3(squared) || !qcm_f323_s_finite3(delta)
                || !qcm_f323_s_finite3(weighted) || !qcm_f323_s_finite(alpha_sum)
                || !qcm_f323_s_finite(alpha_delta) || !qcm_f323_s_finite(alpha_weighted)) {
                return qcm_f323_s_fail(QCM_F323_S_NONFINITE);
            }
        } else if (qcm_f323_s_bit(flags,31u)) {
            if (!qcm_f323_s_finite3(x.selected_tint)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
            if (any(x.selected_tint < ((float3)(0.0))) || any(x.colour_sample.rgb < ((float3)(0.0)))) {
                return qcm_f323_s_fail(QCM_F323_S_DOMAIN);
            }
            precise float3 tint_sqrt = sqrt(x.selected_tint);
            precise float3 q_delta = tint_sqrt + ((float3)(-0.5));
            precise float3 q_product = q_delta * mask;
            precise float3 q = q_product + ((float3)(0.5));
            precise float3 c_sqrt = sqrt(x.colour_sample.rgb);
            precise float3 twice_q = q * 2.0;
            precise float3 inverse_q = ((float3)(1.0)) - twice_q;
            precise float3 a = inverse_q * c_sqrt;
            precise float3 b = a + twice_q;
            precise float3 c = b * c_sqrt;
            r.value.colour = c * c; r.value.s = s0;
            if (!qcm_f323_s_finite3(q_product) || !qcm_f323_s_finite3(q) || !qcm_f323_s_finite3(twice_q)
                || !qcm_f323_s_finite3(inverse_q) || !qcm_f323_s_finite3(a)
                || !qcm_f323_s_finite3(b) || !qcm_f323_s_finite3(c)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
        } else {
            if (!qcm_f323_s_finite3(x.selected_tint)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
            precise float3 squared = x.selected_tint * x.selected_tint;
            precise float3 delta = squared + ((float3)(-1.0));
            precise float3 weighted = delta * mask;
            precise float3 factor = weighted + ((float3)(1.0));
            r.value.colour = factor * x.colour_sample.rgb; r.value.s = s0;
            if (!qcm_f323_s_finite3(squared) || !qcm_f323_s_finite3(delta)
                || !qcm_f323_s_finite3(weighted) || !qcm_f323_s_finite3(factor)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
        }
    } else {
        r.value.colour = ((float3)(1.0)); r.value.s = 0.035614367574453354;
    }
    if (!qcm_f323_s_finite3(r.value.colour) || !qcm_f323_s_finite(r.value.s)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
    // %1928..1932: M is distinct from S, AO, and later global scalars.
    precise float luma = dot(r.value.colour,float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
    precise float m_product = luma * float((x.r86.z >> 8u) & 255u);
    precise float m_sum = m_product + float(x.r86.z & 255u);
    precise float m_scale = m_sum * 0.003921568859368563;
    r.value.m = saturate(m_scale);
    if (!qcm_f323_s_finite(luma) || !qcm_f323_s_finite(m_product) || !qcm_f323_s_finite(m_sum)
        || !qcm_f323_s_finite(m_scale)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
    // %1933..1960. Inactive emission zero is the original phi, not an authored input.
    if (qcm_f323_s_bit(flags,9u)) {
        if (x.special601 > 1u) { return qcm_f323_s_fail(QCM_F323_S_QUALIFICATION); }
        uint ei = qcm_f323_s_gate(x.emission_gate);
        if (ei != 0u) { return qcm_f323_s_fail(ei); }
        if (!qcm_f323_s_finite3(x.emission_sample) || !qcm_f323_s_finite3(x.emission_prefix)) {
            return qcm_f323_s_fail(QCM_F323_S_NONFINITE);
        }
        precise float3 emission = x.emission_sample * x.emission_prefix;
        if (!qcm_f323_s_finite3(emission)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
        if (qcm_f323_s_bit(flags,20u)) {
            if (!qcm_f323_s_finite(x.scene4_x)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
            emission = x.scene4_x * emission;
        }
        if (!qcm_f323_s_finite3(emission)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
        precise float red_product = emission.r * emission_red; // %1951 executes before the select.
        if (!qcm_f323_s_finite(red_product)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
        precise float selected_red = select(x.special601 != 0u, red_product, emission.r);
        precise float selected_luma = dot(float3(selected_red, emission.gb),float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
        if (!qcm_f323_s_finite(selected_red) || !qcm_f323_s_finite(selected_luma)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
        r.value.emission = select(x.special601 != 0u, float3(0.0, selected_luma, 0.0), emission);
    }
    // %1961..2017. The raw source basis is not a claimed normalized world basis.
    if (qcm_f323_s_bit(flags,8u)) {
        if (!qcm_f323_s_finite4(x.normal_sample) || !qcm_f323_s_finite4(x.basis)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
        precise float strength = float((x.r86.y >> 16u) & 255u) * 0.003921568393707275;
        precise float gp = x.normal_sample.r * float(x.r86.y & 255u);
        precise float gs = gp + float((x.r86.y >> 8u) & 255u);
        precise float g0 = gs * 0.003921568393707275;
        precise float nx_delta = x.normal_sample.g + -0.5; precise float ny_delta = x.normal_sample.a + -0.5;
        precise float nx_product = nx_delta * strength; precise float ny_product = ny_delta * strength;
        precise float nx_sum = nx_product + 0.5; precise float ny_sum = ny_product + 0.5;
        precise float nx_twice = nx_sum * 2.0; precise float ny_twice = ny_sum * 2.0;
        precise float nx = nx_twice + -1.0; precise float ny = ny_twice + -1.0;
        precise float nsum = nx + ny; precise float ndiff = nx - ny;
        precise float ax = nsum * 0.5; precise float ay = ndiff * 0.5;
        precise float z1 = 1.0 - abs(ax); precise float az = z1 - abs(ay);
        precise float length2 = dot(float3(ax, ay, az),float3(ax, ay, az));
        if (!qcm_f323_s_finite(gp) || !qcm_f323_s_finite(gs) || !qcm_f323_s_finite(g0)
            || !qcm_f323_s_finite(nx_product) || !qcm_f323_s_finite(ny_product)
            || !qcm_f323_s_finite(nx_sum) || !qcm_f323_s_finite(ny_sum)
            || !qcm_f323_s_finite(nx_twice) || !qcm_f323_s_finite(ny_twice)
            || !qcm_f323_s_finite(nx) || !qcm_f323_s_finite(ny) || !qcm_f323_s_finite(nsum)
            || !qcm_f323_s_finite(ndiff) || !qcm_f323_s_finite(ax) || !qcm_f323_s_finite(ay)
            || !qcm_f323_s_finite(z1) || !qcm_f323_s_finite(az) || !qcm_f323_s_finite(length2)) {
            return qcm_f323_s_fail(QCM_F323_S_NONFINITE);
        }
        if (length2 <= 0.0) { return qcm_f323_s_fail(QCM_F323_S_DOMAIN); }
        precise float inverse_length = rsqrt(length2); precise float2 local = float2(ax, ay) * inverse_length;
        r.value.g = g0;
        if (qcm_f323_s_bit(flags,30u)) {
            precise float d = g0 - g_pair.y; precise float p = d * g_pair.x; precise float a = p + g_add;
            precise float sat = saturate(a); precise float delta = sat - g0; precise float weighted = delta * mask;
            r.value.g = weighted + g0;
            if (!qcm_f323_s_finite(d) || !qcm_f323_s_finite(p) || !qcm_f323_s_finite(a)
                || !qcm_f323_s_finite(delta) || !qcm_f323_s_finite(weighted)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
        }
        r.value.xy = float2(dot(local,x.basis.xy), dot(local,x.basis.zw)); r.value.ao = x.normal_sample.b;
        if (!qcm_f323_s_finite(inverse_length) || !qcm_f323_s_finite2(local)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
    } else { r.value.g = 0.3499999940395355; r.value.xy = ((float2)(0.0)); r.value.ao = 1.0; }
    // %2018..2086. RGB sample is still executed for flags14 even without a per-bit scalar output.
    if ((flags & 507904u) != 0u) {
        if (!qcm_f323_s_finite3(x.side_sample)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
        bool independent = qcm_f323_s_bit(flags,24u);
        precise float r2025 = select(independent, 1.0, x.side_sample.r);
        precise float r2026 = select(independent, 1.0, x.side_sample.b);
        if (qcm_f323_s_bit(flags,16u)) {
            precise float r2028 = select(independent, x.side_sample.b, x.side_sample.g);
            precise float r2029 = select(independent, x.side_sample.r, x.side_sample.g);
            precise float scale = float((x.r86.z >> 16u) & 255u) * 0.007843137718737125;
            r.value.mfp = float3(r2029, x.side_sample.g, r2028) * scale;
        }
        if (qcm_f323_s_bit(flags,17u)) {
            precise float byte = float(x.r86.z >> 24u) * 0.003921568859368563;
            r.value.side_weight = byte * r2025;
            precise float scaled_half = r2026 * amount_half;
            r.value.amount = select(qcm_f323_s_bit(x.words.y,21u), scaled_half, amount_half);
            if (!qcm_f323_s_finite(scaled_half)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
        }
        // Original %2045 is executed before the bit18 select, even when its output is zero.
        precise float scaled_threshold = r2026 * threshold;
        r.value.threshold = select(qcm_f323_s_bit(flags,18u), scaled_threshold, 0.0);
        if (!qcm_f323_s_finite(scaled_threshold)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
        if (qcm_f323_s_bit(flags,15u)) {
            precise float product = r2026 * film_pair.x; precise float sum = product + film_pair.y;
            r.value.film = select(r2026 > 0.0, sum, 0.0);
            if (!qcm_f323_s_finite(product) || !qcm_f323_s_finite(sum)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
        }
        precise float3 normalized = ((float3)(1.0));
        if (luma > 1.1899999918796311e-07) {
            precise float inverse_luma = 1.0 / luma; precise float3 product = inverse_luma * r.value.colour;
            if (!qcm_f323_s_finite(inverse_luma) || !qcm_f323_s_finite3(product)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
            normalized = saturate(product);
        }
        precise float3 delta = normalized - side_reference;
        precise float weight = float(x.r87.x >> 24u) * 0.003921568859368563;
        precise float3 weighted = delta * weight;
        r.value.side_colour = weighted + side_reference;
        if (!qcm_f323_s_finite3(delta) || !qcm_f323_s_finite3(weighted)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
    }
    r.value.coverage = 1.0;
    r.value.exec17 = select(qcm_f323_s_bit(x.words.y,17u), 1.0, 0.0);
    // First-layer phi: carry701/702 are original0. tracking is the separate pre-local caller producer.
    if (!qcm_f323_s_fields_finite(r.value)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
    r.computed = 1u; return r;
}

// Complete colour and auxiliary modes %2123..2377. First-layer %712 bypasses all later modes.
qcm_F323SurfaceResult qcm_f323_s_fold(qcm_F323SurfaceResult prev, qcm_F323SurfaceResult local, uint flags, float weight, bool first, float tracking1158, float scene30_y, uint3 scene_gate) {
    if (prev.computed != 1u || local.computed != 1u || (prev.issues|local.issues) != 0u) {
        return qcm_f323_s_fail(prev.issues|local.issues|QCM_F323_S_QUALIFICATION);
    }
    if (!qcm_f323_s_finite(weight) || !qcm_f323_s_finite(tracking1158)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
    if (first) {
        qcm_F323SurfaceResult r = local; r.value.tracking = tracking1158; return r;
    }
    qcm_F323SurfaceResult r = prev; qcm_F323SurfaceFields p = prev.value; qcm_F323SurfaceFields c = local.value;
    uint colour_mode = flags & 3u; uint aux_mode = (flags >> 2u) & 3u;
    if (colour_mode != 3u) {
        precise float w7 = select(qcm_f323_s_bit(flags,7u), weight, 0.0);
        precise float w9 = select(qcm_f323_s_bit(flags,9u), weight, 0.0);
        if (colour_mode == 0u) {
            precise float3 cd = c.colour - p.colour; precise float3 cp = w7 * cd; r.value.colour = cp + p.colour;
            precise float sd = c.s - p.s; precise float sp = w7 * sd; r.value.s = sp + p.s;
            precise float3 ed = c.emission - p.emission; precise float3 ep = w9 * ed; r.value.emission = ep + p.emission;
            precise float md = c.m - p.m; precise float mp = w7 * md; r.value.m = mp + p.m;
            precise float p701 = weight * p.carry701; r.value.carry701 = p.carry701 - p701;
            precise float p702 = weight * p.carry702; r.value.carry702 = p.carry702 - p702;
            precise float xd = c.exec17 - p.exec17; precise float xp = w7 * xd; r.value.exec17 = xp + p.exec17;
            if (!qcm_f323_s_finite3(cd) || !qcm_f323_s_finite3(cp) || !qcm_f323_s_finite(sd)
                || !qcm_f323_s_finite(sp) || !qcm_f323_s_finite3(ed) || !qcm_f323_s_finite3(ep)
                || !qcm_f323_s_finite(md) || !qcm_f323_s_finite(mp) || !qcm_f323_s_finite(p701)
                || !qcm_f323_s_finite(p702) || !qcm_f323_s_finite(xd) || !qcm_f323_s_finite(xp)) {
                return qcm_f323_s_fail(QCM_F323_S_NONFINITE);
            }
        } else if (colour_mode == 1u) {
            // Scene30.y load/math is mandatory even when w9 and local E are zero.
            uint si = qcm_f323_s_gate(scene_gate); if (si != 0u) { return qcm_f323_s_fail(si); }
            if (!qcm_f323_s_finite(scene30_y)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
            precise float3 cd = c.colour + ((float3)(-1.0)); precise float3 cp = w7 * cd; precise float3 cf = cp + ((float3)(1.0));
            r.value.colour = cf * p.colour;
            precise float3 scaled = scene30_y * c.emission; precise float3 ed = scaled + ((float3)(-1.0));
            precise float3 ep = ed * w9; precise float3 ef = ep + ((float3)(1.0)); r.value.emission = ef * p.emission;
            if (!qcm_f323_s_finite3(cd) || !qcm_f323_s_finite3(cp) || !qcm_f323_s_finite3(cf)
                || !qcm_f323_s_finite3(scaled) || !qcm_f323_s_finite3(ed)
                || !qcm_f323_s_finite3(ep) || !qcm_f323_s_finite3(ef)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
        } else {
            if (any(c.colour < ((float3)(0.0)))) { return qcm_f323_s_fail(QCM_F323_S_DOMAIN); }
            precise float3 root = sqrt(c.colour); precise float3 delta = root + ((float3)(-0.5));
            precise float3 product = delta * w7; precise float3 q = product + ((float3)(0.5));
            precise float3 twice = q * 2.0; precise float3 inv = ((float3)(1.0)) - twice;
            precise float3 a = inv * p.colour; precise float3 b = a + twice; r.value.colour = b * p.colour;
            if (!qcm_f323_s_finite3(delta) || !qcm_f323_s_finite3(product) || !qcm_f323_s_finite3(q)
                || !qcm_f323_s_finite3(twice) || !qcm_f323_s_finite3(inv)
                || !qcm_f323_s_finite3(a) || !qcm_f323_s_finite3(b)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
        }
    }
    if (aux_mode != 3u) {
        bool normal_on = qcm_f323_s_bit(flags,8u);
        precise float wn = select(normal_on && qcm_f323_s_bit(flags,25u), weight, 0.0);
        precise float wo = select(normal_on && qcm_f323_s_bit(flags,26u), weight, 0.0);
        precise float wg = select(normal_on && qcm_f323_s_bit(flags,27u), weight, 0.0);
        precise float wf = select(qcm_f323_s_bit(flags,15u), weight, 0.0);
        precise float wm = select(qcm_f323_s_bit(flags,16u), weight, 0.0);
        precise float wa = select(qcm_f323_s_bit(flags,17u), weight, 0.0);
        precise float wt = select(qcm_f323_s_bit(flags,18u), weight, 0.0);
        if (aux_mode == 0u) {
            r.value.xy = wn * (c.xy - p.xy) + p.xy;
            r.value.ao = wo * (c.ao - p.ao) + p.ao;
            r.value.g = wg * (c.g - p.g) + p.g;
            r.value.film = wf * (c.film - p.film) + p.film;
            r.value.mfp = wm * (c.mfp - p.mfp) + p.mfp;
            r.value.amount = wa * (c.amount - p.amount) + p.amount;
            r.value.side_colour = wa * (c.side_colour - p.side_colour) + p.side_colour;
            r.value.side_weight = wa * (c.side_weight - p.side_weight) + p.side_weight;
            r.value.threshold = wt * (c.threshold - p.threshold) + p.threshold;
        } else {
            r.value.xy = wn * c.xy + p.xy;
            r.value.ao = (min(p.ao,c.ao) - p.ao) * wo + p.ao;
            if (aux_mode == 1u) {
                // %2299..2317 preserve the numerator/denominator source order.
                precise float sum = c.g + p.g; precise float sum_product = sum * 1.2011669874191284;
                precise float p_squared = p.g * p.g; precise float c_squared = c.g * c.g; precise float squared_sum = c_squared + p_squared;
                precise float squared_product = squared_sum * 0.6588339805603027;
                precise float mixed = c.g * p.g; precise float mixed_product = mixed * 0.2197120040655136;
                precise float n0 = -0.5378680229187012 - mixed_product; precise float n1 = n0 + sum_product; precise float numerator = n1 - squared_product;
                precise float sum_denominator = sum * 0.10325700044631958;
                precise float square_denominator = squared_sum * 0.2540990114212036;
                precise float mix_denominator = mixed * 0.9708290100097656;
                precise float d0 = 1.0 - mix_denominator; precise float d1 = d0 - sum_denominator; precise float denominator = d1 + square_denominator;
                if (!qcm_f323_s_finite(sum) || !qcm_f323_s_finite(sum_product) || !qcm_f323_s_finite(p_squared)
                    || !qcm_f323_s_finite(c_squared) || !qcm_f323_s_finite(squared_sum) || !qcm_f323_s_finite(squared_product)
                    || !qcm_f323_s_finite(mixed) || !qcm_f323_s_finite(mixed_product) || !qcm_f323_s_finite(n0)
                    || !qcm_f323_s_finite(n1) || !qcm_f323_s_finite(numerator) || !qcm_f323_s_finite(sum_denominator)
                    || !qcm_f323_s_finite(square_denominator) || !qcm_f323_s_finite(mix_denominator)
                    || !qcm_f323_s_finite(d0) || !qcm_f323_s_finite(d1) || !qcm_f323_s_finite(denominator)) {
                    return qcm_f323_s_fail(QCM_F323_S_NONFINITE);
                }
                if (denominator == 0.0) { return qcm_f323_s_fail(QCM_F323_S_DOMAIN); }
                precise float ratio = numerator / denominator;
                if (!qcm_f323_s_finite(ratio)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
                r.value.g = (saturate(ratio) - p.g) * wg + p.g;
                r.value.film = wf * c.film + p.film;
            } else {
                r.value.g = wg * (c.g - p.g) + p.g;
                r.value.film = wf * (c.film - p.film) + p.film;
            }
            r.value.mfp = wm * c.mfp + p.mfp;
            r.value.amount = wa * (c.amount - p.amount) + p.amount;
            r.value.side_colour = wa * c.side_colour + p.side_colour;
            r.value.side_weight = wa * c.side_weight + p.side_weight;
            r.value.threshold = wt * c.threshold + p.threshold;
        }
    }
    r.value.tracking = tracking1158;
    if (!qcm_f323_s_fields_finite(r.value)) { return qcm_f323_s_fail(QCM_F323_S_NONFINITE); }
    return r;
}
// Own %3555..3576 response formula. The input context determines which C/S/G stage it consumes.
// Calling with loop fields is an explicit pre-prefix preview cut, NOT recovered final post-wet C.
qcm_F323SurfaceResponse qcm_f323_s_response(float3 c, float s, float g, uint3 context_gate) {
    qcm_F323SurfaceResponse r = (qcm_F323SurfaceResponse)0; r.issues = qcm_f323_s_gate(context_gate);
    if (r.issues != 0u) { return r; }
    if (!qcm_f323_s_finite3(c) || !qcm_f323_s_finite(s) || !qcm_f323_s_finite(g)) {
        r.issues = QCM_F323_S_NONFINITE; return r;
    }
    precise float shifted = s + -0.10000000149011612;
    precise float selected = saturate(shifted); precise float metal = selected * 1.1111111640930176;
    precise float dielectric = min(s,0.10000000149011612); precise float inverse = 1.0 - metal;
    precise float diffuse_weight = saturate(inverse); precise float3 cd = diffuse_weight * c;
    precise float3 metallic = metal * c; precise float3 f0 = metallic + ((float3)(dielectric));
    if (!qcm_f323_s_finite(shifted) || !qcm_f323_s_finite(metal) || !qcm_f323_s_finite(inverse)
        || !qcm_f323_s_finite3(cd) || !qcm_f323_s_finite3(metallic) || !qcm_f323_s_finite3(f0)) {
        r.issues = QCM_F323_S_NONFINITE; return r;
    }
    r.cd = saturate(cd); r.f0 = saturate(f0); r.g = saturate(g); r.computed = 1u; return r;
}

// Own f323 prefix/2749 -> 3531 -> 3597 finite material reference.
// Each raw reload is an independent source endpoint in the pure API. The
// caller explicitly chooses immutable-file snapshots for authored preview.
static const uint QCM_F323_P_UNSUPPORTED = 16u;
struct qcm_F323PostRequests {
    bool sample104; bool sample108; bool sample112;
    uint issues; uint computed;
};
struct qcm_F323PostInput {
    qcm_F323SurfaceResult loop_result;
    uint4 reload2437; uint4 reload2469; uint4 reload2504;
    uint4 reload2550; uint4 reload2572; uint4 reload3577;
    uint4 raw36; uint4 raw77;
    float sample104; float sample108; float sample112;
    float scene23_first; float scene23_second; float2 t24_178_179;
    uint4 selected191_194; uint selected155; uint selected163;
    uint t24_174; uint t24_177; uint scene20_x;
    float camera5_x; uint scene248_z;
    float3 normal91; float4 tangent87; float front_sign204;
    uint3 raw_gate; uint3 reload_gate; uint3 request_gate;
    uint3 sample_gate; uint3 scene_gate; uint3 selected_gate;
    uint3 geometry_gate;
};
qcm_F323PostInput qcm_F323PostInput_make(qcm_F323SurfaceResult loop_result, uint4 reload2437, uint4 reload2469, uint4 reload2504, uint4 reload2550, uint4 reload2572, uint4 reload3577, uint4 raw36, uint4 raw77, float sample104, float sample108, float sample112, float scene23_first, float scene23_second, float2 t24_178_179, uint4 selected191_194, uint selected155, uint selected163, uint t24_174, uint t24_177, uint scene20_x, float camera5_x, uint scene248_z, float3 normal91, float4 tangent87, float front_sign204, uint3 raw_gate, uint3 reload_gate, uint3 request_gate, uint3 sample_gate, uint3 scene_gate, uint3 selected_gate, uint3 geometry_gate) { qcm_F323PostInput result_struct = {loop_result, reload2437, reload2469, reload2504, reload2550, reload2572, reload3577, raw36, raw77, sample104, sample108, sample112, scene23_first, scene23_second, t24_178_179, selected191_194, selected155, selected163, t24_174, t24_177, scene20_x, camera5_x, scene248_z, normal91, tangent87, front_sign204, raw_gate, reload_gate, request_gate, sample_gate, scene_gate, selected_gate, geometry_gate}; return result_struct; }
struct qcm_F323PostResult {
    float3 normal3532; float3 colour3535; float3 emission3538;
    float3 side3541; float s3544; float coverage3545; float g3546;
    float ao3547; float film3548; float side_weight3549; float exec17_3550;
    float threshold3551; float scalar3552; float category3553; float m3554;
    float3 cd3564; float3 f0_3573; float g3576;
    float3 side3598; float sample2468; float fade2571;
    uint issues; uint computed;
};
uint qcm_f323_p_authored(uint3 x) {
    if (x.x != 1u) { return QCM_F323_S_MISSING; }
    if (x.y != 1u || x.z != 1u) { return QCM_F323_S_QUALIFICATION; }
    return 0u;
}
qcm_F323PostResult qcm_f323_p_fail(uint issues) {
    qcm_F323PostResult r = (qcm_F323PostResult)0; r.issues=issues; return r;
}
// Original three independent scene510 remap copies. This finite leaf supports
// only the original direct-index branch (index < limit), without a loop cap.
// A fallback-to-zero or XOR remap request needs its own real bound image and
// remains unsupported by the static-file preview SamplerState binding.
uint qcm_f323_p_direct(uint index, uint2 scene510, uint3 gate) {
    uint issue = qcm_f323_p_authored(gate); if (issue!=0u) { return issue; }
    if (index < scene510.x) { return 0u; }
    return QCM_F323_P_UNSUPPORTED;
}
qcm_F323PostRequests qcm_f323_p_requests(uint4 a, uint4 b, uint4 c, uint3 indices, uint2 scene_a, uint2 scene_b, uint2 scene_c, uint3 ga, uint3 gb, uint3 gc) {
    qcm_F323PostRequests r = (qcm_F323PostRequests)0;
    r.sample104=(a.x & 0x80000000u)!=0u;
    r.sample108=(b.y & 1u)!=0u;
    r.sample112=(c.y & 4u)!=0u && (c.y & 2u)!=0u;
    if (r.sample104) { r.issues|=qcm_f323_p_direct(indices.x,scene_a,ga); }
    if (r.sample108) { r.issues|=qcm_f323_p_direct(indices.y,scene_b,gb); }
    if (r.sample112) { r.issues|=qcm_f323_p_direct(indices.z,scene_c,gc); }
    r.computed=select(r.issues==0u, 1u, 0u); return r;
}
uint qcm_f323_p_half_issues(uint word) {
    uint exponent = word&0x7c00u; uint fraction = word&0x03ffu;
    if (exponent==0x7c00u) { return QCM_F323_S_NONFINITE; }
    // Normal outputs and signed zero: Legacy half/native subnormal behavior
    // is not silently replaced by a successful IEEE unpack policy here.
    if (exponent==0u && fraction!=0u) { return QCM_F323_S_DOMAIN; }
    return 0u;
}
qcm_F323PostResult qcm_f323_p_material(qcm_F323PostInput x) {
    uint issue = qcm_f323_s_gate(x.raw_gate)|qcm_f323_p_authored(x.reload_gate);
    issue|=qcm_f323_p_authored(x.scene_gate)|qcm_f323_p_authored(x.selected_gate);
    issue|=qcm_f323_p_authored(x.geometry_gate);
    if (x.loop_result.computed!=1u || x.loop_result.issues!=0u) { issue|=x.loop_result.issues|QCM_F323_S_QUALIFICATION; }
    if (issue!=0u) { return qcm_f323_p_fail(issue); }
    if (!qcm_f323_s_fields_finite(x.loop_result.value)) { return qcm_f323_p_fail(QCM_F323_S_NONFINITE); }
    precise float sample2468 = 0.0;
    if ((x.reload2437.x&0x80000000u)!=0u) {
        issue|=qcm_f323_p_authored(x.request_gate)|qcm_f323_p_authored(x.sample_gate);
        if (!qcm_f323_s_finite(x.sample104)) { issue|=QCM_F323_S_NONFINITE; }
        if (issue!=0u) { return qcm_f323_p_fail(issue); } sample2468=x.sample104;
    }
    precise float m2501 = x.loop_result.value.m;
    if ((x.reload2469.y&1u)!=0u) {
        issue|=qcm_f323_p_authored(x.request_gate)|qcm_f323_p_authored(x.sample_gate);
        if (!qcm_f323_s_finite(x.sample108)) { issue|=QCM_F323_S_NONFINITE; }
        if (issue!=0u) { return qcm_f323_p_fail(issue); } m2501=x.sample108;
    }
    if (!qcm_f323_s_finite(x.scene23_first)) { return qcm_f323_p_fail(QCM_F323_S_NONFINITE); }
    precise float sample2539 = 0.0; precise float scalar2570 = x.scene23_first; precise float fade2571 = 1.0;
    if ((x.reload2504.y&4u)!=0u) {
        if ((x.reload2504.y&2u)!=0u) {
            issue|=qcm_f323_p_authored(x.request_gate)|qcm_f323_p_authored(x.sample_gate);
            if (!qcm_f323_s_finite(x.sample112)) { issue|=QCM_F323_S_NONFINITE; }
            if (issue!=0u) { return qcm_f323_p_fail(issue); } sample2539=x.sample112;
        }
        precise float raw2546 = asfloat(x.raw36.x); precise float raw2547 = asfloat(x.raw36.y);
        if (!qcm_f323_s_finite2(float2(raw2546, raw2547)) || !qcm_f323_s_finite(x.scene23_second)) {
            return qcm_f323_p_fail(QCM_F323_S_NONFINITE);
        }
        precise float selected2549 = select(raw2546>=0.0, raw2546, x.scene23_second);
        precise float selected2561 = selected2549; precise float scale2562 = raw2547; precise float gain2563 = 1.0;
        if ((x.reload2550.z&268435456u)!=0u) {
            if (!qcm_f323_s_finite2(x.t24_178_179)) { return qcm_f323_p_fail(QCM_F323_S_NONFINITE); }
            precise float d2555 = x.t24_178_179.x-x.scene23_second;
            precise float a2556 = d2555+selected2549;
            precise float p2557 = a2556*x.t24_178_179.y;
            selected2561=p2557+x.scene23_second;
            scale2562=raw2547*x.t24_178_179.y; gain2563=x.t24_178_179.y;
            if (!qcm_f323_s_finite(d2555)||!qcm_f323_s_finite(a2556)||!qcm_f323_s_finite(p2557)
                ||!qcm_f323_s_finite(selected2561)||!qcm_f323_s_finite(scale2562)) {
                return qcm_f323_p_fail(QCM_F323_S_NONFINITE);
            }
        }
        precise float d2564 = 1.0-gain2563; fade2571=clamp(d2564,0.0,1.0);
        precise float p2566 = scale2562*sample2539; scalar2570=p2566+selected2561;
        if (!qcm_f323_s_finite(d2564)||!qcm_f323_s_finite(p2566)||!qcm_f323_s_finite(scalar2570)) {
            return qcm_f323_p_fail(QCM_F323_S_NONFINITE);
        }
    }
    precise float category2580 = 1.0; uint category = (x.reload2572.x>>7u)&7u;
    if (category==2u) { category2580=0.0; }
    else if (category==3u) { category2580=x.loop_result.value.coverage; }
    else if (category==4u) { category2580=sample2539; }
    // No free overlay RGB endpoint: the original active target/weight producer
    // must be restored before this caller may consume either blend branch.
    uint type199 = x.t24_177&255u; precise float type200 = float(type199); uint type201 = uint(type200);
    bool overlay2584 = (type201&6u)==6u && (x.reload2572.y&32u)!=0u;
    if (overlay2584 && (x.scene20_x&48u)!=0u) { return qcm_f323_p_fail(QCM_F323_P_UNSUPPORTED); }
    uint h0 = x.selected191_194.x&65535u; uint h1 = x.selected191_194.x>>16u;
    uint h2 = x.selected191_194.y&65535u;
    uint h3 = (x.selected191_194.z<<4u)&32752u;
    uint h4 = (x.selected191_194.z>>7u)&32752u;
    uint h5 = (x.selected191_194.z>>22u)<<5u; uint h6 = x.selected191_194.w&65535u;
    issue=qcm_f323_p_half_issues(h0)|qcm_f323_p_half_issues(h1)|qcm_f323_p_half_issues(h2)
        |qcm_f323_p_half_issues(h3)|qcm_f323_p_half_issues(h4)|qcm_f323_p_half_issues(h5)|qcm_f323_p_half_issues(h6);
    if (issue!=0u) { return qcm_f323_p_fail(issue); }
    precise float scale2626 = float2(f16tof32((h0) & 65535u), f16tof32((h0) >> 16u)).x; precise float scale2628 = float2(f16tof32((h1) & 65535u), f16tof32((h1) >> 16u)).x;
    precise float scale2630 = float2(f16tof32((h2) & 65535u), f16tof32((h2) >> 16u)).x; precise float e2634 = float2(f16tof32((h3) & 65535u), f16tof32((h3) >> 16u)).x;
    precise float e2637 = float2(f16tof32((h4) & 65535u), f16tof32((h4) >> 16u)).x; precise float e2640 = float2(f16tof32((h5) & 65535u), f16tof32((h5) >> 16u)).x;
    precise float strength2643 = float2(f16tof32((h6) & 65535u), f16tof32((h6) >> 16u)).x;
    precise float3 colour2644 = float3(scale2626*x.loop_result.value.colour.x, scale2628*x.loop_result.value.colour.y, scale2630*x.loop_result.value.colour.z);
    precise float3 emission2661 = x.loop_result.value.emission;
    bool emission198 = (x.t24_174&(1u<<(x.selected163&31u)))!=0u;
    if (emission198) {
        precise float raw2651 = asfloat(x.raw77.w);
        if (!qcm_f323_s_finite(raw2651)) { return qcm_f323_p_fail(QCM_F323_S_NONFINITE); }
        if (raw2651==0.0) {
            precise float e2654 = e2634*emission2661.x; precise float e2656 = e2637*emission2661.y;
            precise float e2658 = e2640*emission2661.z;
            emission2661=float3(e2654*strength2643, e2656*strength2643, e2658*strength2643);
            if (!qcm_f323_s_finite3(float3(e2654, e2656, e2658))) { return qcm_f323_p_fail(QCM_F323_S_NONFINITE); }
        }
    }
    precise float q2664 = dot(x.loop_result.value.xy,x.loop_result.value.xy); precise float p2665 = q2664*0.6000000238418579;
    precise float z2666 = 1.0-p2665; precise float len2667 = dot(float3(x.loop_result.value.xy, z2666),float3(x.loop_result.value.xy, z2666));
    if (!qcm_f323_s_finite(q2664)||!qcm_f323_s_finite(p2665)||!qcm_f323_s_finite(z2666)
        ||!qcm_f323_s_finite(len2667)) { return qcm_f323_p_fail(QCM_F323_S_NONFINITE); }
    if (len2667<=0.0) { return qcm_f323_p_fail(QCM_F323_S_DOMAIN); }
    precise float rs2668 = rsqrt(len2667); precise float3 local2669 = float3(x.loop_result.value.xy, z2666)*rs2668;
    if (!qcm_f323_s_finite3(x.normal91)||!qcm_f323_s_finite4(x.tangent87)
        ||!qcm_f323_s_finite(x.front_sign204)) { return qcm_f323_p_fail(QCM_F323_S_NONFINITE); }
    if (x.front_sign204!=1.0 && x.front_sign204!=-1.0) { return qcm_f323_p_fail(QCM_F323_S_DOMAIN); }
    // Raw NORMAL x TANGENT times Tw. No normalization or front sign on B.
    precise float3 b217 = cross(x.normal91,x.tangent87.xyz)*x.tangent87.w;
    precise float3 normal205 = x.normal91*x.front_sign204;
    precise float flip2676 = select((x.reload2572.y&4096u)!=0u && x.front_sign204<0.0, -1.0, 1.0);
    precise float3 tangent2677 = x.tangent87.xyz*flip2676; precise float3 bitangent2680 = b217*flip2676;
    precise float3 n2683 = local2669.z*normal205; precise float3 t2686 = local2669.x*tangent2677;
    precise float3 a2689 = t2686+n2683; precise float3 b2692 = local2669.y*bitangent2680; precise float3 n2695 = a2689+b2692;
    precise float len2698 = dot(n2695,n2695);
    if (!qcm_f323_s_finite(rs2668)||!qcm_f323_s_finite3(local2669)||!qcm_f323_s_finite3(b217)
        ||!qcm_f323_s_finite3(normal205)||!qcm_f323_s_finite3(tangent2677)||!qcm_f323_s_finite3(bitangent2680)
        ||!qcm_f323_s_finite3(n2683)||!qcm_f323_s_finite3(t2686)||!qcm_f323_s_finite3(a2689)
        ||!qcm_f323_s_finite3(b2692)||!qcm_f323_s_finite3(n2695)||!qcm_f323_s_finite(len2698)) {
        return qcm_f323_p_fail(QCM_F323_S_NONFINITE);
    }
    if (len2698<=0.0) { return qcm_f323_p_fail(QCM_F323_S_DOMAIN); }
    precise float rs2699 = rsqrt(len2698); precise float3 normal2700 = n2695*rs2699;
    bool enter2751 = false;
    if ((x.reload2572.x&536870912u)==0u) {
        if (!qcm_f323_s_finite(x.camera5_x)) { return qcm_f323_p_fail(QCM_F323_S_NONFINITE); }
        bool condition2712 = x.camera5_x!=0.0 && x.scene248_z!=0u;
        bool condition2713 = (x.selected155&65535u)!=65535u;
        // Actual selected file keys have bit30 clear. Preserve its source
        // request boundary; do not choose a fabricated zero R18 sample.
        if ((x.reload2572.x&1073741824u)!=0u) { return qcm_f323_p_fail(QCM_F323_P_UNSUPPORTED); }
        bool condition2745 = true; bool condition2747 = condition2712||condition2745;
        enter2751=condition2713&&condition2747;
    }
    if (enter2751) { return qcm_f323_p_fail(QCM_F323_P_UNSUPPORTED); }
    // Exact 2749 predecessor of the 23-field original phi3531.
    qcm_F323SurfaceResponse response = qcm_f323_s_response(colour2644,x.loop_result.value.s,x.loop_result.value.g,x.scene_gate);
    if (response.computed!=1u||response.issues!=0u) { return qcm_f323_p_fail(response.issues|QCM_F323_S_QUALIFICATION); }
    precise float3 side3598 = x.loop_result.value.side_colour;
    if ((x.reload3577.x&131072u)!=0u) {
        precise float max3582 = max(response.cd.y,response.cd.z); precise float max3583 = max(response.cd.x,max3582);
        precise float inverse3590 = 0.0;
        if (max3583>0.0) {
            uint bits3586 = asuint(max3583);
            // Positive saturated Cd guarantees signed input in [0,0x3f800000].
            uint bits3587 = 2129859010u-bits3586;
            inverse3590=asfloat(bits3587);
        }
        precise float3 product3591 = response.cd*x.loop_result.value.side_colour;
        side3598=product3591*inverse3590;
        if (!qcm_f323_s_finite(inverse3590)||!qcm_f323_s_finite3(product3591)) { return qcm_f323_p_fail(QCM_F323_S_NONFINITE); }
    }
    if (!qcm_f323_s_finite3(colour2644)||!qcm_f323_s_finite3(emission2661)
        ||!qcm_f323_s_finite(rs2699)||!qcm_f323_s_finite3(normal2700)||!qcm_f323_s_finite3(side3598)) {
        return qcm_f323_p_fail(QCM_F323_S_NONFINITE);
    }
    qcm_F323PostResult r = (qcm_F323PostResult)0;
    r.normal3532=normal2700;r.colour3535=colour2644;r.emission3538=emission2661;
    r.side3541=x.loop_result.value.side_colour;r.s3544=x.loop_result.value.s;r.coverage3545=x.loop_result.value.coverage;
    r.g3546=x.loop_result.value.g;r.ao3547=x.loop_result.value.ao;r.film3548=x.loop_result.value.film;
    r.side_weight3549=x.loop_result.value.side_weight;r.exec17_3550=x.loop_result.value.exec17;r.threshold3551=x.loop_result.value.threshold;
    r.scalar3552=scalar2570;r.category3553=category2580;r.m3554=m2501;
    r.cd3564=response.cd;r.f0_3573=response.f0;r.g3576=response.g;r.side3598=side3598;
    r.sample2468=sample2468;r.fade2571=fade2571;r.computed=1u;return r;
}

// Own f323 E prefix %798..923 and primitive %584..601, normal-half finite domain.
// File R77 rereads in the caller are authored immutable-file reload policy; no runtime alias proof.
struct qcm_F323EmissionPrefixInput {
    uint packed176; uint exec761; float scene30_x;
    uint selected194; uint selected163; uint mask174; uint4 raw77_first; uint4 raw77_second;
    uint scope192; uint instance0; float instance4;
    uint scene24_x; uint descriptor1718; uint2 scene510;
    uint3 raw_gate; uint3 authored_gate;
};
qcm_F323EmissionPrefixInput qcm_F323EmissionPrefixInput_make(uint packed176, uint exec761, float scene30_x, uint selected194, uint selected163, uint mask174, uint4 raw77_first, uint4 raw77_second, uint scope192, uint instance0, float instance4, uint scene24_x, uint descriptor1718, uint2 scene510, uint3 raw_gate, uint3 authored_gate) { qcm_F323EmissionPrefixInput result_struct = {packed176, exec761, scene30_x, selected194, selected163, mask174, raw77_first, raw77_second, scope192, instance0, instance4, scene24_x, descriptor1718, scene510, raw_gate, authored_gate}; return result_struct; }
struct qcm_F323EmissionPrefixResult { float3 rgb921; uint special601; uint issues; uint computed; };
uint qcm_f323_e_authored(uint3 x) {
    if (x.x!=1u) { return QCM_F323_S_MISSING; }
    if (x.y!=1u||x.z!=1u) { return QCM_F323_S_QUALIFICATION; }
    return 0u;
}
uint qcm_f323_e_half_issue(uint word) {
    uint e = (word>>10u)&31u;uint m = word&1023u;
    if (e==31u) { return QCM_F323_S_NONFINITE; }
    if (e==0u&&m!=0u) { return QCM_F323_S_DOMAIN; }
    return 0u;
}
qcm_F323EmissionPrefixResult qcm_f323_e_prefix(qcm_F323EmissionPrefixInput x) {
    qcm_F323EmissionPrefixResult r = (qcm_F323EmissionPrefixResult)0;
    uint ri = qcm_f323_s_gate(x.raw_gate);uint ai = qcm_f323_e_authored(x.authored_gate);
    if (ri!=0u||ai!=0u) { r.issues=ri|ai;return r; }
    // %1721 true direct descriptor domain; unimplemented XOR remap is never mapped to zero.
    if (x.descriptor1718>=x.scene510.x) { r.issues=16u;return r; }
    uint h799 = (x.packed176<<4u)&32752u;
    uint h802 = (x.packed176>>7u)&32752u;
    uint h806 = (x.packed176>>22u)<<5u;
    uint hi = qcm_f323_e_half_issue(h799)|qcm_f323_e_half_issue(h802)|qcm_f323_e_half_issue(h806);
    if (hi!=0u) { r.issues=hi;return r; }
    precise float p801 = float2(f16tof32((h799) & 65535u), f16tof32((h799) >> 16u)).x;precise float p804 = float2(f16tof32((h802) & 65535u), f16tof32((h802) >> 16u)).x;precise float p807 = float2(f16tof32((h806) & 65535u), f16tof32((h806) >> 16u)).x;
    if (!qcm_f323_s_finite(x.scene30_x)) { r.issues=QCM_F323_S_NONFINITE;return r; }
    precise float3 p835 = x.scene30_x*float3(p801, p804, p807); // %810..812
    uint selected195 = x.selected163&31u;uint selected196 = 1u<<selected195;
    bool overlay198 = (x.mask174&selected196)!=0u;
    if (overlay198) {
        uint h815 = x.selected194&65535u;uint hi815 = qcm_f323_e_half_issue(h815);
        if (hi815!=0u) { r.issues=hi815;return r; }
        precise float p816 = float2(f16tof32((h815) & 65535u), f16tof32((h815) >> 16u)).x;
        precise float p820 = asfloat(x.raw77_first.w);
        precise float3 p825 = asfloat(x.raw77_first.xyz);
        if (!qcm_f323_s_finite(p820)||!qcm_f323_s_finite3(p825)) { r.issues=QCM_F323_S_NONFINITE;return r; }
        precise float p821 = p820*p816;precise float3 p828 = p821*p825;precise float3 p831 = p828+p835;
        if (!qcm_f323_s_finite(p821)||!qcm_f323_s_finite3(p828)||!qcm_f323_s_finite3(p831)) { r.issues=QCM_F323_S_NONFINITE;return r; }
        p835=p831;
    }
    if (!qcm_f323_s_finite3(p835)) { r.issues=QCM_F323_S_NONFINITE;return r; }
    // %862 t8 +192+4*layer is a mandatory independent read; its two bits are used only under EXEC24.
    precise float3 p896 = p835;
    if ((x.exec761&16777216u)!=0u) {
        uint h869 = (x.instance0<<4u)&32752u;uint h872 = (x.instance0>>7u)&32752u;uint h876 = (x.instance0>>22u)<<5u;
        uint ih = qcm_f323_e_half_issue(h869)|qcm_f323_e_half_issue(h872)|qcm_f323_e_half_issue(h876);
        if (ih!=0u) { r.issues=ih;return r; }
        precise float p878 = float2(f16tof32((h869) & 65535u), f16tof32((h869) >> 16u)).x*x.scene30_x;
        precise float p879 = float2(f16tof32((h872) & 65535u), f16tof32((h872) >> 16u)).x*x.scene30_x;
        precise float p880 = float2(f16tof32((h876) & 65535u), f16tof32((h876) >> 16u)).x*x.scene30_x;
        precise float3 p883 = select((x.scope192&1u)!=0u, float3(p878, p879, p880), p835);
        if (!qcm_f323_s_finite(x.instance4)) { r.issues=QCM_F323_S_NONFINITE;return r; }
        precise float p891 = select((x.scope192&2u)!=0u, x.instance4, 1.0);
        p896=p891*p883;
        if (!qcm_f323_s_finite3(float3(p878, p879, p880))||!qcm_f323_s_finite3(p883)||!qcm_f323_s_finite3(p896)) { r.issues=QCM_F323_S_NONFINITE;return r; }
    }
    precise float3 p921 = p896;
    if (overlay198) {
        uint h901 = x.selected194&65535u;uint hi901 = qcm_f323_e_half_issue(h901);
        if (hi901!=0u) { r.issues=hi901;return r; }
        precise float p902 = float2(f16tof32((h901) & 65535u), f16tof32((h901) >> 16u)).x;
        precise float p906 = asfloat(x.raw77_second.w);precise float3 p911 = asfloat(x.raw77_second.xyz);
        if (!qcm_f323_s_finite(p906)||!qcm_f323_s_finite3(p911)) { r.issues=QCM_F323_S_NONFINITE;return r; }
        precise float p907 = p906*p902;precise float3 p914 = p907*p911;precise float3 p917 = p914+p896;
        if (!qcm_f323_s_finite(p907)||!qcm_f323_s_finite3(p914)||!qcm_f323_s_finite3(p917)) { r.issues=QCM_F323_S_NONFINITE;return r; }
        p921=p917;
    }
    // %589 requests original SELFVIS SampleLevel only when bits2:3==1 and low2 nonzero.
    // No unbound/neutral sample value can create a completed primitive.
    uint p585 = x.scene24_x&12u;bool p588 = (x.scene24_x&3u)!=0u;
    if (p585==4u&&p588) { r.issues=16u;return r; }
    r.special601=select(p585!=4u&&p588, 1u, 0u);
    if (!qcm_f323_s_finite3(p921)) { r.issues=QCM_F323_S_NONFINITE;return r; }
    r.rgb921=p921;r.computed=1u;return r;
}
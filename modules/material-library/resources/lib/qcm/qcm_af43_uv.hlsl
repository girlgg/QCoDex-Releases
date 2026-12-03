// Complete value records and forward-used function declarations.
struct qcm_af43_Runtime {
    uint scope_flags;
    uint tint_word;
    uint uv_word;
    uint frame_word;
    float time504_w;
};
struct qcm_af43_UvTint {
    float2 uv;
    float3 tint;
    uint computed;
    uint issues;
};
qcm_af43_Runtime qcm_af43_Runtime_make(uint scope_flags, uint tint_word, uint uv_word, uint frame_word, float time504_w);
qcm_af43_UvTint qcm_af43_UvTint_make(float2 uv, float3 tint, uint computed, uint issues);
bool qcm_af43_finite(float x);
bool qcm_af43_finite2(float2 x);
bool qcm_af43_finite3(float3 x);
float qcm_af43_half(uint word);
bool qcm_af43_half_domain(uint word);
uint qcm_af43_gate(uint3 tags, uint origin);
qcm_af43_UvTint qcm_af43_uv_tint(uint4 words, uint4 r86, uint4 r88, uint4 r89, uint4 r91, uint4 r95, float2 primary_uv, qcm_af43_Runtime runtime);
// Own af43 PS, bounded simple UV / instance tint producer.
// Source SHA25dbef75...: A1317-1375, A1591-1652, A1653-1738,
// A1784-1804, A1843-1850. This is not a layer fold / Side / lighting leaf.
// Normal/zero finite binary16 is a preview conversion domain, not native capture.

qcm_af43_Runtime qcm_af43_Runtime_make(uint scope_flags, uint tint_word, uint uv_word, uint frame_word, float time504_w) { qcm_af43_Runtime result_struct = {scope_flags, tint_word, uv_word, frame_word, time504_w}; return result_struct; }

qcm_af43_UvTint qcm_af43_UvTint_make(float2 uv, float3 tint, uint computed, uint issues) { qcm_af43_UvTint result_struct = {uv, tint, computed, issues}; return result_struct; }
bool qcm_af43_finite(float x) {
    return (asuint(x) & 0x7f800000u) != 0x7f800000u;
}
bool qcm_af43_finite2(float2 x) {
    return qcm_af43_finite(x.x) && qcm_af43_finite(x.y);
}
bool qcm_af43_finite3(float3 x) {
    return qcm_af43_finite(x.x) && qcm_af43_finite(x.y) && qcm_af43_finite(x.z);
}
float qcm_af43_half(uint word) {
    return float2(f16tof32((word & 65535u) & 65535u), f16tof32((word & 65535u) >> 16u)).x;
}
bool qcm_af43_half_domain(uint word) {
    uint h = word & 65535u;
    // Native LegacyF16ToF32 handling of subnormal carriers remains uncaptured.
    return (h & 0x7c00u) != 0x7c00u && ((h & 0x7c00u) != 0u || (h & 1023u) == 0u);
}
uint qcm_af43_gate(uint3 tags, uint origin) {
    if (tags.x != 1u) { return 1u; }
    if (tags.y != 1u || tags.z != origin) { return 2u; }
    return 0u;
}
qcm_af43_UvTint qcm_af43_uv_tint(uint4 words, uint4 r86, uint4 r88, uint4 r89, uint4 r91, uint4 r95, float2 primary_uv, qcm_af43_Runtime runtime) {
    qcm_af43_UvTint result = qcm_af43_UvTint_make(((float2)(0.0)), ((float3)(0.0)), 0u, 0u);
    uint flags = words.x;
    uint execution = words.y;
    // Exact current source subdomain. Never clear original branch words.
    if ((flags & 0x200000u) != 0u || (execution & 0x40400140u) != 0u
        || ((r86.x >> 16u) & 255u) != 1u || (r86.x >> 24u) != 1u) {
        result.issues = 16u; return result;
    }
    if (!qcm_af43_finite2(primary_uv) || !qcm_af43_finite(runtime.time504_w)) {
        result.issues = 4u; return result;
    }
    precise float byte_scale = asfloat(0x3b808081u);
    precise float3 base_tint = float3(float(r88.x & 255u), float((r88.x >> 8u) & 255u), float((r88.x >> 16u) & 255u)) * byte_scale;
    precise float3 tint = base_tint;
    if ((execution & 33554432u) != 0u) {
        uint h0 = (runtime.tint_word << 4u) & 32752u;
        uint h1 = (runtime.tint_word >> 7u) & 32752u;
        uint h2 = (runtime.tint_word >> 22u) << 5u;
        if (!qcm_af43_half_domain(h0) || !qcm_af43_half_domain(h1) || !qcm_af43_half_domain(h2)) {
            result.issues = 8u; return result;
        }
        precise float3 instance_tint = float3(qcm_af43_half(h0), qcm_af43_half(h1), qcm_af43_half(h2));
        tint = select((runtime.scope_flags & 8u) != 0u, instance_tint, base_tint);
    }
    if (!qcm_af43_half_domain(words.w) || !qcm_af43_half_domain(words.w >> 16u)) {
        result.issues = 8u; return result;
    }
    precise float2 offset = float2(qcm_af43_half(words.w), qcm_af43_half(words.w >> 16u));
    if ((execution & 67108864u) != 0u) {
        if (!qcm_af43_half_domain(runtime.uv_word) || !qcm_af43_half_domain(runtime.uv_word >> 16u)) {
            result.issues = 8u; return result;
        }
        precise float2 instance_uv = float2(qcm_af43_half(runtime.uv_word), qcm_af43_half(runtime.uv_word >> 16u));
        offset = select((runtime.scope_flags & 4u) != 0u, instance_uv, offset);
    }
    // Original t8 frame reload/SIToFP exists even for the 1x1 atlas projection.
    precise float frame_scalar = float(asint(runtime.frame_word));
    precise float selected_frame = select((runtime.scope_flags & 32u) != 0u, frame_scalar, -1.0);
    uint hx = (words.z << 4u) & 32752u;
    uint hy = (words.z >> 7u) & 32752u;
    uint ha = (words.z >> 22u) << 5u;
    uint half_words[11] = {hx, hy, ha, r89.w, r89.w >> 16u, r89.z, r89.z >> 16u, r88.w >> 16u, r95.x, r89.y >> 16u, r91.x};
    for (uint k = 0u; k < 11u; k += 1u) {
        if (!qcm_af43_half_domain(half_words[k])) { result.issues = 8u; return result; }
    }
    precise float scale_x = qcm_af43_half(hx);
    precise float scale_y = qcm_af43_half(hy);
    precise float angle = qcm_af43_half(ha);
    precise float center_x = qcm_af43_half(r89.w);
    precise float center_y = qcm_af43_half(r89.w >> 16u);
    precise float scroll_x = qcm_af43_half(r89.z);
    precise float scroll_y = qcm_af43_half(r89.z >> 16u);
    precise float atlas_rate = qcm_af43_half(r88.w >> 16u);
    precise float atlas_phase = qcm_af43_half(r95.x);
    precise float spin = qcm_af43_half(r89.y >> 16u);
    precise float parallax_strength = qcm_af43_half(r91.x);
    // A1725-1737: retain time*0, Frc, both trig calls and negative-zero subtraction.
    precise float time_scroll_x = runtime.time504_w * scroll_x;
    precise float scroll_offset_x = frac(time_scroll_x) + offset.x;
    precise float time_scroll_y = runtime.time504_w * scroll_y;
    precise float scroll_offset_y = frac(time_scroll_y) + offset.y;
    precise float time_spin = runtime.time504_w * spin;
    precise float turn = frac(time_spin) * asfloat(0x40c90fdbu);
    precise float theta = turn + angle;
    precise float sn = sin(theta);
    precise float cs = cos(theta);
    precise float negative_sn = -0.0 - sn;
    // A1784-1800: EXEC8 clear, primary UV phi; original center→scale→FMad→offset.
    precise float centered_x = (primary_uv.x + -0.5) * center_x;
    precise float centered_y = (primary_uv.y + -0.5) * center_y;
    precise float px = (centered_x + 0.5) * scale_x;
    precise float py = (centered_y + 0.5) * scale_y;
    precise float rotated_x = mad(negative_sn, py, px * cs);
    precise float rotated_y = mad(cs, py, px * sn);
    precise float2 uv = float2(scroll_offset_x + rotated_x, scroll_offset_y + rotated_y);
    // A1801-1804 atlas1x1 goes to 1379; EXEC30 clear gives the unsaturated phi.
    if (!qcm_af43_finite2(uv) || !qcm_af43_finite3(tint)
        || !qcm_af43_finite(selected_frame) || !qcm_af43_finite(atlas_rate)
        || !qcm_af43_finite(atlas_phase) || !qcm_af43_finite(parallax_strength)) {
        result.issues = 4u; return result;
    }
    result.uv = uv; result.tint = tint; result.computed = 1u;
    return result;
}
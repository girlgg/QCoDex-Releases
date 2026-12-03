// requires: qcm_character_values
// Own e0c71d07 and 2e05cc1d finite local source leaves. This is not native
// instance/coverage/overlay/lighting recovery. A failed packet is not consumable.

bool qcm_character_finite(float x) {
    return (asuint(x) & 0x7f800000u) != 0x7f800000u;
}
bool qcm_character_finite2(float2 x) {
    return qcm_character_finite(x.x) && qcm_character_finite(x.y);
}
bool qcm_character_finite3(float3 x) {
    return qcm_character_finite(x.x) && qcm_character_finite(x.y) && qcm_character_finite(x.z);
}
bool qcm_character_finite4(float4 x) {
    return qcm_character_finite3(x.xyz) && qcm_character_finite(x.w);
}
float3 qcm_character_local_packed3(uint word) {
    return float3(f16tof32((word<<4u)&32752u),f16tof32((word>>7u)&32752u),f16tof32((word>>22u)<<5u));
}
struct qcm_CharacterLocal {
    float3 layer_rgb;
    float alpha_scalar2149;
    float luminance_scalar;
    float2 normal_xy;
    float smoothness_g;
    float visibility_b;
    uint computed;
    uint issues;
};
qcm_CharacterLocal qcm_CharacterLocal_make(float3 layer_rgb, float alpha_scalar2149, float luminance_scalar, float2 normal_xy, float smoothness_g, float visibility_b, uint computed, uint issues) { qcm_CharacterLocal result_struct = {layer_rgb, alpha_scalar2149, luminance_scalar, normal_xy, smoothness_g, visibility_b, computed, issues}; return result_struct; }
qcm_CharacterLocal qcm_character_local_failure(uint i) {
    return qcm_CharacterLocal_make(((float3)(0.0)),0.0,0.0,((float2)(0.0)),0.0,0.0,0u,i);
}

// e0 F2653..2660,2764..2790,2835..2884. Caller qualifies the actual basic
// tint / no G remap branch; the two rotation rows remain a semantic input cut.
qcm_CharacterLocal qcm_character_basic_local(float4 color, float4 normal, uint tint_word,
    uint s_word, uint g_word, uint luminance_word, float4 rotation, float tint_mask) {
    if (!qcm_character_finite4(color) || !qcm_character_finite4(normal)
        || !qcm_character_finite4(rotation) || !qcm_character_finite(tint_mask)) { return qcm_character_local_failure(qcm_character_NONFINITE); }
    precise float inv255 = asfloat(0x3b808080u);
    precise float tint_unit = asfloat(0x3b808081u);
    precise float3 tint = float3(float(tint_word&255u), float((tint_word>>8u)&255u), float((tint_word>>16u)&255u))*tint_unit;
    precise float3 tint_square = tint*tint;
    precise float3 tint_minus_one = tint_square-((float3)(1.0));
    precise float3 tint_masked = tint_minus_one*tint_mask;
    precise float3 tint_factor = tint_masked+((float3)(1.0));
    precise float3 rgb = tint_factor*color.rgb;
    precise float s_gain = float(s_word&255u);
    precise float s_bias = float((s_word>>8u)&255u);
    precise float s_scaled = color.a*s_gain;
    precise float s_biased = s_scaled+s_bias;
    precise float alpha_scalar = s_biased*inv255;
    precise float luma = dot(rgb,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    precise float luma_scaled = luma*float((luminance_word>>8u)&255u);
    precise float luma_biased = luma_scaled+float(luminance_word&255u);
    precise float luma_unit = luma_biased*tint_unit;
    if (!qcm_character_finite3(tint) || !qcm_character_finite3(tint_square)
        || !qcm_character_finite3(tint_minus_one) || !qcm_character_finite3(tint_masked)
        || !qcm_character_finite3(tint_factor) || !qcm_character_finite3(rgb)
        || !qcm_character_finite(s_scaled) || !qcm_character_finite(s_biased)
        || !qcm_character_finite(alpha_scalar) || !qcm_character_finite(luma)
        || !qcm_character_finite(luma_scaled) || !qcm_character_finite(luma_biased)
        || !qcm_character_finite(luma_unit)) { return qcm_character_local_failure(qcm_character_NONFINITE); }
    precise float luminance_scalar = clamp(luma_unit,0.0,1.0); // original Saturate
    precise float normal_strength = float((g_word>>16u)&255u)*inv255;
    precise float g_scaled = normal.r*float(g_word&255u);
    precise float g_biased = g_scaled+float((g_word>>8u)&255u);
    precise float g = g_biased*inv255;
    precise float2 ga_shifted = normal.ga-((float2)(0.5));
    precise float2 ga_scaled = ga_shifted*normal_strength;
    precise float2 ga_centered = ga_scaled+((float2)(0.5));
    precise float2 ga_twice = ga_centered*2.0;
    precise float2 uv = ga_twice-((float2)(1.0));
    precise float diagonal_sum = uv.x+uv.y;
    precise float diagonal_diff = uv.x-uv.y;
    precise float2 diagonal = float2(diagonal_sum*0.5, diagonal_diff*0.5);
    precise float z_first = 1.0-abs(diagonal.x);
    precise float z = z_first-abs(diagonal.y);
    precise float length2 = dot(float3(diagonal, z),float3(diagonal, z));
    if (!qcm_character_finite(normal_strength) || !qcm_character_finite(g_scaled)
        || !qcm_character_finite(g_biased) || !qcm_character_finite(g)
        || !qcm_character_finite2(ga_shifted) || !qcm_character_finite2(ga_scaled)
        || !qcm_character_finite2(ga_centered) || !qcm_character_finite2(ga_twice)
        || !qcm_character_finite2(uv) || !qcm_character_finite(diagonal_sum)
        || !qcm_character_finite(diagonal_diff) || !qcm_character_finite2(diagonal)
        || !qcm_character_finite(z_first) || !qcm_character_finite(z)
        || !qcm_character_finite(length2)) { return qcm_character_local_failure(qcm_character_NONFINITE); }
    if (length2<=0.0) { return qcm_character_local_failure(qcm_character_DOMAIN); }
    precise float inv_length = rsqrt(length2);
    precise float2 xy = diagonal*inv_length;
    precise float2 rotated = float2(dot(xy,rotation.xy), dot(xy,rotation.zw));
    if (!qcm_character_finite(inv_length) || !qcm_character_finite2(xy)
        || !qcm_character_finite2(rotated)) { return qcm_character_local_failure(qcm_character_NONFINITE); }
    return qcm_CharacterLocal_make(rgb,alpha_scalar,luminance_scalar,rotated,g,normal.b,1u,0u);
}

qcm_CharacterLocal qcm_character_e0_local(float4 color, float4 normal, uint tint_word,
    uint s_word, uint g_word, uint luminance_word, float4 rotation) {
    return qcm_character_basic_local(color,normal,tint_word,s_word,g_word,luminance_word,rotation,1.0);
}

struct qcm_Character2e05Local {
    float3 layer_rgb;
    float luminance_scalar;
    float2 normal_xy;
    float smoothness_g;
    float visibility_b;
    uint computed;
    uint issues;
};
qcm_Character2e05Local qcm_Character2e05Local_make(float3 layer_rgb, float luminance_scalar, float2 normal_xy, float smoothness_g, float visibility_b, uint computed, uint issues) { qcm_Character2e05Local result_struct = {layer_rgb, luminance_scalar, normal_xy, smoothness_g, visibility_b, computed, issues}; return result_struct; }
// 2e05 actual bit7/bit8 clear: F2012..2019 and2081..2084. White RGB and
// zero local XY are actual inactive-branch literals, not missing-texture fallback.
// The independent own luminance scalar is retained; no alpha-S is invented.
qcm_Character2e05Local qcm_character_2e05_local(uint flags, uint luminance_word) {
    if ((flags&384u)!=0u) {
        return qcm_Character2e05Local_make(((float3)(0.0)),0.0,((float2)(0.0)),0.0,0.0,0u,qcm_character_UNSUPPORTED);
    }
    precise float3 rgb = ((float3)(1.0));
    precise float luma = dot(rgb,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    precise float scaled = luma*float((luminance_word>>8u)&255u);
    precise float biased = scaled+float(luminance_word&255u);
    precise float unit = biased*asfloat(0x3b808081u);
    if (!qcm_character_finite(luma) || !qcm_character_finite(scaled)
        || !qcm_character_finite(biased) || !qcm_character_finite(unit)) {
        return qcm_Character2e05Local_make(((float3)(0.0)),0.0,((float2)(0.0)),0.0,0.0,0u,qcm_character_NONFINITE);
    }
    return qcm_Character2e05Local_make(rgb,clamp(unit,0.0,1.0),((float2)(0.0)),asfloat(0x3eb33333u),1.0,1u,0u);
}

struct qcm_CharacterNormal {
    float3 value;
    uint computed;
    uint issues;
};
qcm_CharacterNormal qcm_CharacterNormal_make(float3 value, uint computed, uint issues) { qcm_CharacterNormal result_struct = {value, computed, issues}; return result_struct; }
// Own e0 F3954..3992 and own2e05 F2742..2782 have this same structural leaf.
// raw N/T/Tw here are genuine engine preview endpoints, not recovered original VS.
qcm_CharacterNormal qcm_character_normal_frame(float3 raw_n, float3 raw_t, float tw,
    bool front, uint prefix_y, float2 xy) {
    if (!qcm_character_finite3(raw_n) || !qcm_character_finite3(raw_t)
        || !qcm_character_finite(tw) || !qcm_character_finite2(xy)) {
        return qcm_CharacterNormal_make(((float3)(0.0)),0u,qcm_character_NONFINITE);
    }
    precise float face_sign = select(front, 1.0, -1.0);
    precise float3 signed_n = raw_n*face_sign;
    precise float3 raw_b = cross(raw_n,raw_t)*tw;
    precise float xy2 = dot(xy,xy);
    precise float z_term = xy2*asfloat(0x3f19999au);
    precise float z = 1.0-z_term;
    precise float3 local = float3(xy, z);
    precise float local_length2 = dot(local,local);
    if (!qcm_character_finite3(signed_n) || !qcm_character_finite3(raw_b)
        || !qcm_character_finite(xy2) || !qcm_character_finite(z_term)
        || !qcm_character_finite(z) || !qcm_character_finite(local_length2)) {
        return qcm_CharacterNormal_make(((float3)(0.0)),0u,qcm_character_NONFINITE);
    }
    if (local_length2<=0.0) { return qcm_CharacterNormal_make(((float3)(0.0)),0u,qcm_character_DOMAIN); }
    precise float local_inverse = rsqrt(local_length2);
    precise float3 local_n = local*local_inverse;
    precise float tb_sign = select(!front && ((prefix_y&4096u)!=0u), -1.0, 1.0);
    precise float3 t = raw_t*tb_sign;
    precise float3 b = raw_b*tb_sign;
    precise float3 n_term = local_n.z*signed_n;
    precise float3 t_term = local_n.x*t;
    precise float3 nt = t_term+n_term;
    precise float3 b_term = local_n.y*b;
    precise float3 composed = nt+b_term;
    precise float composed_length2 = dot(composed,composed);
    if (!qcm_character_finite(local_inverse) || !qcm_character_finite3(local_n)
        || !qcm_character_finite3(t) || !qcm_character_finite3(b)
        || !qcm_character_finite3(n_term) || !qcm_character_finite3(t_term)
        || !qcm_character_finite3(nt) || !qcm_character_finite3(b_term)
        || !qcm_character_finite3(composed) || !qcm_character_finite(composed_length2)) {
        return qcm_CharacterNormal_make(((float3)(0.0)),0u,qcm_character_NONFINITE);
    }
    if (composed_length2<=0.0) { return qcm_CharacterNormal_make(((float3)(0.0)),0u,qcm_character_DOMAIN); }
    precise float composed_inverse = rsqrt(composed_length2);
    precise float3 result = composed*composed_inverse;
    if (!qcm_character_finite(composed_inverse) || !qcm_character_finite3(result)) {
        return qcm_CharacterNormal_make(((float3)(0.0)),0u,qcm_character_NONFINITE);
    }
    return qcm_CharacterNormal_make(result,1u,0u);
}

struct qcm_CharacterContribution {
    float3 value;
    uint computed;
    uint issues;
};
qcm_CharacterContribution qcm_CharacterContribution_make(float3 value, uint computed, uint issues) { qcm_CharacterContribution result_struct = {value, computed, issues}; return result_struct; }
// Exact own2e05 F2675..2694 finite output formula. `sample_rgb` must be the
// already executed original-style implicit UV95/96 sample or a labelled API cut.
qcm_CharacterContribution qcm_character_2e05_contribution(float3 sample_rgb, float3 prefix_rgb,
    float scene30_x, float scene4_x, uint flags) {
    if (!qcm_character_finite3(sample_rgb) || !qcm_character_finite3(prefix_rgb)
        || !qcm_character_finite(scene30_x)) {
        return qcm_CharacterContribution_make(((float3)(0.0)),0u,qcm_character_NONFINITE);
    }
    precise float3 scene_scaled = scene30_x*sample_rgb;
    precise float3 material_scaled = scene_scaled*prefix_rgb;
    if (!qcm_character_finite3(scene_scaled) || !qcm_character_finite3(material_scaled)) {
        return qcm_CharacterContribution_make(((float3)(0.0)),0u,qcm_character_NONFINITE);
    }
    precise float3 value = material_scaled;
    if ((flags&1048576u)!=0u) {
        if (!qcm_character_finite(scene4_x)) {
            return qcm_CharacterContribution_make(((float3)(0.0)),0u,qcm_character_NONFINITE);
        }
        value = scene4_x*material_scaled;
        if (!qcm_character_finite3(value)) { return qcm_CharacterContribution_make(((float3)(0.0)),0u,qcm_character_NONFINITE); }
    }
    return qcm_CharacterContribution_make(value,1u,0u);
}

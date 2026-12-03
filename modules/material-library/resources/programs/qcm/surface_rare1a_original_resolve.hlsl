// Own1a profile4 original f1fc resolve, direct per-sample route only.
// Original f1fc: scene453.y=0 (no pixel shift) and scene460.x=0 (direct
// SampleIndex loads, no t3/t4/t5 reconstruction). scene451.x bit2 selects the
// chroma H branch; this isolated preview group has no H contributor, so bit2
// must be clear and the H attachment (target2) is never loaded.
// accumulation_target_0 = S (Own Target0.rgb), _1 = R (Own Target1.rgb).
// Outputs: blend_src(0)=(source,1), blend_src(1)=(1-tau,1); fixed function
// ONE / ONE_MINUS_SRC1 / ADD gives source + tau * destination per sample.

struct qcm_Rare1aResolveOutput {
    [[vk::location(0)]] [[vk::index(0)]] float4 source : SV_Target0;
    [[vk::location(0)]] [[vk::index(1)]] float4 attenuation : SV_Target1;
};

// SSA1036 (user-approved 2026-10-09): the original R.z/luma601(S) fdiv is
// produced before select. A zero divisor yields an internal integer tag at the
// producer; the original select discards that tag when its condition is false.
static const uint qcm_rare1a_DIV_FINITE = 0u;
static const uint qcm_rare1a_DIV_ZERO_OVER_ZERO = 1u;
static const uint qcm_rare1a_DIV_NONZERO_OVER_ZERO = 2u;

bool qcm_rare1a_resolve_finite(float x) { return (asuint(x) & 0x7fffffffu) < 0x7f800000u; }
float qcm_rare1a_resolve_luma601(float3 v) {
    return dot(v, float3(0.29899999499320984, 0.5870000123977661, 0.11400000005960464));
}

float4 vs_rare1a_original_resolve(uint index : SV_VertexID) : SV_Position {
    float2 positions[3] = {float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0)};
    return float4(positions[index], 0.0, 1.0);
}

qcm_Rare1aResolveOutput fs_rare1a_original_resolve(float4 position : SV_Position, uint sample_value : SV_SampleIndex) {
    // Unsupported original routes fail at their source boundary; no fallback blend.
    if (resolve_params.rare1a_resolve_policy != 1u || resolve_params.rare1a_resolve_scene453_y != 0u
        || resolve_params.rare1a_resolve_scene460_x != 0u || (resolve_params.rare1a_resolve_scene451_x & 4u) != 0u) {
        discard;
    }
    int2 pixel = ((int2)(((uint2)(position.xy)))); // %18/%19 fptoui; %453.y==0 keeps them.
    // F%251: R at actual SampleIndex (direct route, %40 true).
    precise float3 r = accumulation_target_1.Load(pixel, int(sample_value)).rgb;
    // %495..%499: scalar transmittance tau from R.y.
    precise float v496 = exp2(r.y * -1.4426950216293335);
    precise float v499 = clamp((v496 + -0.003921568859368563) * 1.003937005996704, 0.0, 1.0);
    // %503 bit2 clear -> %739 phi arms: chroma t=1, n=1.
    precise float v746 = v499; precise float v747 = v499; precise float v748 = v499;
    // %749..%754 smoothstep weight from R.x.
    precise float v750 = clamp(r.x * 254.99998474121094, 0.0, 1.0);
    precise float v754 = v750 * v750 * (3.0 - v750 * 2.0);
    // %755: real R.x != 0 branch; the reciprocal is skipped when R.x == 0.
    precise float v762 = 1.0;
    if (r.x != 0.0) {
        precise float v757 = 1.0 / r.x;
        if (!qcm_rare1a_resolve_finite(v757)) { discard; }
        v762 = (v757 + -1.0) * v754 + 1.0;
    }
    precise float v763 = v762 * v754;
    precise float v764 = qcm_rare1a_resolve_luma601(float3(v746, v747, v748));
    precise float v766 = v763 * (1.0 - v764);
    precise float v768 = (v766 + -1.0) * v754;
    precise float v769 = v768 + 1.0;
    // F%790: S at actual SampleIndex, after the R/p math (original later site).
    precise float3 s = accumulation_target_0.Load(pixel, int(sample_value)).rgb;
    precise float v1034 = qcm_rare1a_resolve_luma601(s);
    bool v1035 = v1034 > 0.00006103515625;
    // %1036 producer: tagged when the divisor is zero; otherwise original F32 division.
    uint div_tag = qcm_rare1a_DIV_FINITE;
    precise float v1036 = 0.0;
    if (v1034 == 0.0) {
        div_tag = select(r.z == 0.0, qcm_rare1a_DIV_ZERO_OVER_ZERO, qcm_rare1a_DIV_NONZERO_OVER_ZERO);
    } else {
        v1036 = r.z / v1034;
    }
    // %1037 select: false consumes the original 0 and drops the tag; true needs a finite quotient.
    precise float v1037 = 0.0;
    if (v1035) {
        if (div_tag != qcm_rare1a_DIV_FINITE || !qcm_rare1a_resolve_finite(v1036)) { discard; }
        v1037 = v1036;
    }
    precise float v1038 = clamp(v1037, 0.0, 1.0);
    precise float v1040 = v769 - v1038 * v768;
    qcm_Rare1aResolveOutput result_value = (qcm_Rare1aResolveOutput)0;
    // %1044..%1049 with the bit2-clear n=1 arm.
    result_value.source = float4(s * v1040, 1.0);
    result_value.attenuation = float4(1.0 - v746, 1.0 - v747, 1.0 - v748, 1.0);
    return result_value;
}
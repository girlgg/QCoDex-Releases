// Shared F323 activity, selector and material-layer weight operations.

bool qcm_lay_bit(uint word, uint bit) {
    return ((word >> bit) & 1u) != 0u;
}

bool qcm_lay_layer_active(uint4 words) {
    // exec bit13 (F1061-1066); flags and exec both 0 skip as well.
    return qcm_lay_bit(words.y, 13u) && (words.x | words.y) != 0u;
}

float qcm_lay_layer_weight(Surface s, uint flags, uint k, float gate, float mask) {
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
    if (qcm_lay_bit(flags, 10u)) {
        w *= select(qcm_lay_bit(flags, 23u), select(mask > 0.501960813999176, 1.0, 0.0), mask);
    }
    return w;
}

// EXEC12 colour programmes fold side and MFP fields independently of G/N/AO.
// Clear flags16/17 carry the corresponding accumulator; an additive mode with
// a zero candidate also carries it. Presence instead follows colour mode0.
float3 qcm_lay_mfp_fold(float3 previous, float3 current, uint flags, float weight) {
    uint mode = (flags >> 2u) & 3u;
    if (mode == 3u || !qcm_lay_bit(flags, 16u)) { return previous; }
    return previous + weight * (current - (mode == 0u ? previous : 0.0));
}

// Own 6c7 PS2120..2123: EXEC29 suppresses A independently of B.
// RGB24 selects a literal one instead of the native side image's blue channel.
float2 qcm_lay_retro_pair(uint4 words, uint coefficient_word, float blue) {
    precise float gain = select(qcm_lay_bit(words.x,24u),1.0,blue)
        * f16tof32((coefficient_word >> 22u) << 5u);
    return float2(select(qcm_lay_bit(words.x,18u),select(qcm_lay_bit(words.y,29u),0.0,gain),0.0),
        select(qcm_lay_bit(words.x,18u),gain,0.0));
}

// PS2414/2417,2471/2473,2509/2511 retain both lanes through the same weight.
float2 qcm_lay_retro_fold(float2 previous, float2 current, uint flags, float weight) {
    uint mode = (flags >> 2u) & 3u;
    if (mode == 3u || !qcm_lay_bit(flags,18u)) { return previous; }
    return previous + weight * (current - (mode == 0u ? previous : 0.0));
}

struct qcm_LayerSide {
    float3 rgb;
    float shape;
    float amount;
    float presence;
    bool angular_diffuse_enabled;
};
qcm_LayerSide qcm_lay_side_fold(qcm_LayerSide previous, qcm_LayerSide current,
    uint flags, float weight) {
    qcm_LayerSide result = previous;
    uint mode = (flags >> 2u) & 3u;
    if (mode != 3u && qcm_lay_bit(flags, 17u)) {
        result.rgb = previous.rgb + weight * (current.rgb - (mode == 0u ? previous.rgb : 0.0));
        result.shape = previous.shape + weight * (current.shape - previous.shape);
        result.amount = previous.amount + weight * (current.amount - (mode == 0u ? previous.amount : 0.0));
    }
    if ((flags & 3u) == 0u && qcm_lay_bit(flags, 7u)) {
        result.presence = previous.presence + weight * (current.presence - previous.presence);
    }
    result.angular_diffuse_enabled = previous.angular_diffuse_enabled || current.angular_diffuse_enabled;
    return result;
}

// Own PS582 material-normal reference. Caller supplies declared source or preview inputs.
// PS SHA58220f56cb986849d7ffba03e345a5db5648056ca2cc01b269e54f20568b0f1e.
// Arithmetic follows the extracted DXIL graph; no native Rsqrt/FTZ/FMA claim.
// No textures, globals, derivatives, output writes or downstream lighting.
static const uint QCM_PS582_NORMAL_MISSING = 1u;
static const uint QCM_PS582_NORMAL_QUALIFICATION = 2u;
static const uint QCM_PS582_NORMAL_NONFINITE = 4u;
static const uint QCM_PS582_NORMAL_DOMAIN = 8u;

// origin 0=missing; 1=explicit original-semantic endpoint (raw source or authored);
// 2=current-preview producer endpoint. Neither 1 nor 2 means original GPU capture.
struct qcm_Ps582NormalGate {
    uint provided;
    uint qualified;
    uint origin;
};
qcm_Ps582NormalGate qcm_Ps582NormalGate_make(uint provided, uint qualified, uint origin) { qcm_Ps582NormalGate result_struct = {provided, qualified, origin}; return result_struct; }
struct qcm_Ps582LayerNormalInputs {
    uint execution_word; // materialRecord +144+204k, bit13 executes layer
    uint flags_word;     // materialRecord +140+204k, bit8 samples normal/G
    uint control_word;   // materialRecord +160+204k, byte2 strength
    float4 sampled_rgba; // same own normal sample %1961 at %1385/%1386
    float2 secondary_rows_x; // original %70/%71, only flags bit21 active
    float2 secondary_rows_y; // original %72/%73, only flags bit21 active
    qcm_Ps582NormalGate raw_gate;
    qcm_Ps582NormalGate sample_gate;
    qcm_Ps582NormalGate secondary_rows_gate;
};
struct qcm_Ps582LayerNormalResult {
    uint issues;
    uint computed;
    float2 xy; // first active layer %2014/%2015 only, not whole layer tuple
};
struct qcm_Ps582NormalFrameInputs {
    float2 accumulated_xy; // original final %2409/%2410, never aux %2418/%2419
    float3 raw_normal;      // original NORMAL sig4 (%90/%91/%92)
    float4 raw_tangent;     // original TANGENT sig5 (%86/%87/%88/%89)
    uint front_facing_word;     // original SV_IsFrontFace sig17; nonzero => +1
    uint prefix_y_word;         // materialRecord +40 lane1 (%2580), bit12
    qcm_Ps582NormalGate xy_gate;
    qcm_Ps582NormalGate normal_gate;
    qcm_Ps582NormalGate tangent_gate;
    qcm_Ps582NormalGate face_gate;
    qcm_Ps582NormalGate prefix_gate;
};
qcm_Ps582NormalFrameInputs qcm_Ps582NormalFrameInputs_make(float2 accumulated_xy, float3 raw_normal, float4 raw_tangent, uint front_facing_word, uint prefix_y_word, qcm_Ps582NormalGate xy_gate, qcm_Ps582NormalGate normal_gate, qcm_Ps582NormalGate tangent_gate, qcm_Ps582NormalGate face_gate, qcm_Ps582NormalGate prefix_gate) { qcm_Ps582NormalFrameInputs result_struct = {accumulated_xy, raw_normal, raw_tangent, front_facing_word, prefix_y_word, xy_gate, normal_gate, tangent_gate, face_gate, prefix_gate}; return result_struct; }
struct qcm_Ps582NormalFrameResult {
    uint issues;
    uint computed;
    float3 local_normal;
    float3 world_normal;
};
uint qcm_ps582_normal_gate(qcm_Ps582NormalGate g) {
    uint issue_bits = 0u;
    if (g.provided != 1u || g.origin == 0u) {
        issue_bits = issue_bits | QCM_PS582_NORMAL_MISSING;
    }
    if (g.qualified != 1u || g.origin > 2u) {
        issue_bits = issue_bits | QCM_PS582_NORMAL_QUALIFICATION;
    }
    return issue_bits;
}
bool qcm_ps582_normal_finite(float v) {
    return (asuint(v) & 0x7f800000u) != 0x7f800000u;
}
bool qcm_ps582_normal_finite2(float2 v) {
    return qcm_ps582_normal_finite(v.x) && qcm_ps582_normal_finite(v.y);
}
bool qcm_ps582_normal_finite3(float3 v) {
    return qcm_ps582_normal_finite(v.x) && qcm_ps582_normal_finite(v.y) && qcm_ps582_normal_finite(v.z);
}

// Original local normal/G branch: L2568..2596 + L2611..2618.
// k=0/count1 caller may take this xy directly as %2409/%2410 after its loop.
// This leaf deliberately does not produce smoothness or occlusion.
qcm_Ps582LayerNormalResult qcm_ps582_layer_normal_xy(qcm_Ps582LayerNormalInputs p) {
    qcm_Ps582LayerNormalResult r = (qcm_Ps582LayerNormalResult)0;
    uint raw_issues = qcm_ps582_normal_gate(p.raw_gate);
    if (raw_issues != 0u) {
        r.issues = raw_issues;
        return r;
    }
    if ((p.execution_word & 8192u) == 0u || (p.flags_word & 256u) == 0u) {
        // The first layer's original inactive phi is literal xy=0, not missing input.
        r.computed = 1u;
        return r;
    }
    uint sample_issues = qcm_ps582_normal_gate(p.sample_gate);
    if (sample_issues != 0u) {
        r.issues = sample_issues;
        return r;
    }
    if (!qcm_ps582_normal_finite(p.sampled_rgba.g) || !qcm_ps582_normal_finite(p.sampled_rgba.a)) {
        r.issues = QCM_PS582_NORMAL_NONFINITE;
        return r;
    }
    precise float2 row_x = float2(1.0, 0.0);
    precise float2 row_y = float2(0.0, 1.0);
    if ((p.flags_word & 2097152u) != 0u) {
        uint rows_issues = qcm_ps582_normal_gate(p.secondary_rows_gate);
        if (rows_issues != 0u) {
            r.issues = rows_issues;
            return r;
        }
        if (!qcm_ps582_normal_finite2(p.secondary_rows_x) || !qcm_ps582_normal_finite2(p.secondary_rows_y)) {
            r.issues = QCM_PS582_NORMAL_NONFINITE;
            return r;
        }
        row_x = p.secondary_rows_x;
        row_y = p.secondary_rows_y;
    }
    uint strength_byte = (p.control_word >> 16u) & 255u; // %1971/%1972
    precise float strength_float = float(strength_byte);            // %1973
    precise float strength = strength_float * asfloat(0x3b808080u); // %1974
    precise float g_offset = p.sampled_rgba.g + (-0.5);            // %1978
    precise float a_offset = p.sampled_rgba.a + (-0.5);            // %1979
    precise float g_product = g_offset * strength;                // %1980
    precise float a_product = a_offset * strength;                // %1981
    precise float g_shifted = g_product + 0.5;                     // %1982
    precise float a_shifted = a_product + 0.5;                     // %1983
    precise float g_twice = g_shifted * 2.0;                      // %1984
    precise float u = g_twice + (-1.0);                           // %1985
    precise float a_twice = a_shifted * 2.0;                      // %1986
    precise float v = a_twice + (-1.0);                           // %1987
    precise float uv_sum = u + v;                                // %1988
    precise float oct_x = uv_sum * 0.5;                          // %1989
    precise float uv_difference = u - v;                         // %1990
    precise float oct_y = uv_difference * 0.5;                   // %1991
    precise float oct_z_after_x = 1.0 - abs(oct_x);               // %1992/%1993
    precise float oct_z = oct_z_after_x - abs(oct_y);             // %1994/%1995
    precise float3 oct_vector = float3(oct_x, oct_y, oct_z);
    precise float oct_length_squared = dot(oct_vector, oct_vector); // %1996
    if (!qcm_ps582_normal_finite3(oct_vector) || !qcm_ps582_normal_finite(oct_length_squared)) {
        r.issues = QCM_PS582_NORMAL_NONFINITE;
        return r;
    }
    if (!(oct_length_squared > 0.0)) {
        r.issues = QCM_PS582_NORMAL_DOMAIN;
        return r;
    }
    precise float oct_rsqrt = rsqrt(oct_length_squared);    // %1997 source Rsqrt
    precise float decoded_x = oct_x * oct_rsqrt;                 // %1998
    precise float decoded_y = oct_y * oct_rsqrt;                 // %1999
    precise float2 decoded_xy = float2(decoded_x, decoded_y);
    precise float transformed_x = dot(decoded_xy, row_x);        // %2010
    precise float transformed_y = dot(decoded_xy, row_y);        // %2011
    precise float2 transformed_xy = float2(transformed_x, transformed_y);
    if (!qcm_ps582_normal_finite(oct_rsqrt) || !qcm_ps582_normal_finite2(transformed_xy)) {
        r.issues = QCM_PS582_NORMAL_NONFINITE;
        return r;
    }
    r.xy = transformed_xy;
    r.computed = 1u;
    return r;
}

// Own normal/frame: L511..526 and L3404..3442. No Gram-Schmidt or sign-only Tw.
qcm_Ps582NormalFrameResult qcm_ps582_normal_frame(qcm_Ps582NormalFrameInputs p) {
    qcm_Ps582NormalFrameResult r = (qcm_Ps582NormalFrameResult)0;
    uint input_issues = qcm_ps582_normal_gate(p.xy_gate)
        | qcm_ps582_normal_gate(p.normal_gate)
        | qcm_ps582_normal_gate(p.tangent_gate)
        | qcm_ps582_normal_gate(p.face_gate)
        | qcm_ps582_normal_gate(p.prefix_gate);
    if (input_issues != 0u) {
        r.issues = input_issues;
        return r;
    }
    if (!qcm_ps582_normal_finite2(p.accumulated_xy)
        || !qcm_ps582_normal_finite3(p.raw_normal)
        || !qcm_ps582_normal_finite3(p.raw_tangent.xyz)
        || !qcm_ps582_normal_finite(p.raw_tangent.w)) {
        r.issues = QCM_PS582_NORMAL_NONFINITE;
        return r;
    }
    precise float face_sign = select(p.front_facing_word != 0u, 1.0, -1.0); // %59/%203
    precise float normal_x = p.raw_normal.x * face_sign; // %204
    precise float normal_y = p.raw_normal.y * face_sign; // %205
    precise float normal_z = p.raw_normal.z * face_sign; // %206
    precise float bx_first = p.raw_normal.y * p.raw_tangent.z; // %207
    precise float bx_second = p.raw_normal.z * p.raw_tangent.y; // %208
    precise float bx_difference = bx_first - bx_second; // %209
    precise float by_first = p.raw_normal.z * p.raw_tangent.x; // %210
    precise float by_second = p.raw_normal.x * p.raw_tangent.z; // %211
    precise float by_difference = by_first - by_second; // %212
    precise float bz_first = p.raw_normal.x * p.raw_tangent.y; // %213
    precise float bz_second = p.raw_normal.y * p.raw_tangent.x; // %214
    precise float bz_difference = bz_first - bz_second; // %215
    precise float bitangent_x = bx_difference * p.raw_tangent.w; // %216
    precise float bitangent_y = by_difference * p.raw_tangent.w; // %217
    precise float bitangent_z = bz_difference * p.raw_tangent.w; // %218
    precise float xy_length_squared = dot(p.accumulated_xy, p.accumulated_xy); // %2663
    precise float z_product = xy_length_squared * asfloat(0x3f19999au); // %2664
    precise float local_z_before_normalize = 1.0 - z_product; // %2665
    precise float3 local_before_normalize = float3(p.accumulated_xy, local_z_before_normalize);
    precise float local_length_squared = dot(local_before_normalize, local_before_normalize); // %2666
    if (!qcm_ps582_normal_finite(xy_length_squared)
        || !qcm_ps582_normal_finite3(local_before_normalize)
        || !qcm_ps582_normal_finite(local_length_squared)
        || !qcm_ps582_normal_finite3(float3(bitangent_x, bitangent_y, bitangent_z))) {
        r.issues = QCM_PS582_NORMAL_NONFINITE;
        return r;
    }
    if (!(local_length_squared > 0.0)) {
        r.issues = QCM_PS582_NORMAL_DOMAIN;
        return r;
    }
    precise float local_rsqrt = rsqrt(local_length_squared); // %2667 source Rsqrt
    precise float local_x = local_rsqrt * p.accumulated_xy.x; // %2668
    precise float local_y = local_rsqrt * p.accumulated_xy.y; // %2669
    precise float local_z = local_z_before_normalize * local_rsqrt; // %2670
    bool back_flip = face_sign < 0.0 && (p.prefix_y_word & 4096u) != 0u; // %2671..2674
    precise float tangent_sign = select(back_flip, -1.0, 1.0); // %2675
    precise float tangent_x = tangent_sign * p.raw_tangent.x; // %2676
    precise float tangent_y = tangent_sign * p.raw_tangent.y; // %2677
    precise float tangent_z = tangent_sign * p.raw_tangent.z; // %2678
    precise float flipped_bx = tangent_sign * bitangent_x; // %2679
    precise float flipped_by = tangent_sign * bitangent_y; // %2680
    precise float flipped_bz = tangent_sign * bitangent_z; // %2681
    precise float normal_product_x = local_z * normal_x; // %2682
    precise float normal_product_y = local_z * normal_y; // %2683
    precise float normal_product_z = local_z * normal_z; // %2684
    precise float tangent_product_x = local_x * tangent_x; // %2685
    precise float tangent_product_y = local_x * tangent_y; // %2686
    precise float tangent_product_z = local_x * tangent_z; // %2687
    precise float first_sum_x = tangent_product_x + normal_product_x; // %2688
    precise float first_sum_y = tangent_product_y + normal_product_y; // %2689
    precise float first_sum_z = tangent_product_z + normal_product_z; // %2690
    precise float bitangent_product_x = local_y * flipped_bx; // %2691
    precise float bitangent_product_y = local_y * flipped_by; // %2692
    precise float bitangent_product_z = local_y * flipped_bz; // %2693
    precise float world_sum_x = first_sum_x + bitangent_product_x; // %2694
    precise float world_sum_y = first_sum_y + bitangent_product_y; // %2695
    precise float world_sum_z = first_sum_z + bitangent_product_z; // %2696
    precise float3 world_sum = float3(world_sum_x, world_sum_y, world_sum_z);
    precise float world_length_squared = dot(world_sum, world_sum); // %2697
    if (!qcm_ps582_normal_finite(local_rsqrt)
        || !qcm_ps582_normal_finite3(float3(local_x, local_y, local_z))
        || !qcm_ps582_normal_finite3(world_sum)
        || !qcm_ps582_normal_finite(world_length_squared)) {
        r.issues = QCM_PS582_NORMAL_NONFINITE;
        return r;
    }
    if (!(world_length_squared > 0.0)) {
        r.issues = QCM_PS582_NORMAL_DOMAIN;
        return r;
    }
    precise float world_rsqrt = rsqrt(world_length_squared); // %2698 source Rsqrt
    precise float world_x = world_sum_x * world_rsqrt; // %2699
    precise float world_y = world_sum_y * world_rsqrt; // %2700
    precise float world_z = world_sum_z * world_rsqrt; // %2701
    precise float3 final_world = float3(world_x, world_y, world_z);
    if (!qcm_ps582_normal_finite(world_rsqrt) || !qcm_ps582_normal_finite3(final_world)) {
        r.issues = QCM_PS582_NORMAL_NONFINITE;
        return r;
    }
    r.local_normal = float3(local_x, local_y, local_z);
    r.world_normal = final_world;
    r.computed = 1u;
    return r;
}

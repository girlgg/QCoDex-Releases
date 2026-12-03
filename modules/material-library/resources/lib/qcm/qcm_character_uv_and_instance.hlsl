// requires: qcm_character_local
bool qcm_character_2e05_skip_modulation(uint source164, uint source175);
// Own e0 selected UV and own2e05 immediate post-sample consumers.
// Depends only on the sealed qcm_character_local finite/error helpers.
// Strict normal/+-zero half reference; subnormal/NaN/Inf native behavior open.
struct qcm_CharacterHalfReference {
    float value;
    uint computed;
    uint issues;
};
qcm_CharacterHalfReference qcm_CharacterHalfReference_make(float value, uint computed, uint issues) { qcm_CharacterHalfReference result_struct = {value, computed, issues}; return result_struct; }
qcm_CharacterHalfReference qcm_character_half_reference(uint word) {
    if (word>65535u) { return qcm_CharacterHalfReference_make(0.0,0u,qcm_character_DOMAIN); }
    uint exponent = (word>>10u)&31u;
    uint mantissa = word&1023u;
    uint sign_word = (word&32768u)<<16u;
    if (exponent==31u) { return qcm_CharacterHalfReference_make(0.0,0u,qcm_character_NONFINITE); }
    if (exponent==0u) {
        if (mantissa!=0u) { return qcm_CharacterHalfReference_make(0.0,0u,qcm_character_UNSUPPORTED); }
        return qcm_CharacterHalfReference_make(asfloat(sign_word),1u,0u);
    }
    // Exact finite binary16 normal embedding into binary32; no arithmetic
    // rounding, numeric cast of the packed word or unknown subnormal extension.
    return qcm_CharacterHalfReference_make(asfloat(sign_word|((exponent+112u)<<23u)|(mantissa<<13u)),1u,0u);
}

struct qcm_CharacterE0UvWords {
    uint flags252;
    uint flags256;
    uint scale_angle260;
    uint static_offset264;
    uint atlas_counts268;
    uint atlas_speed312;
    uint angular_speed320;
    uint scroll324;
    uint centered_scale328;
    uint parallax_scale348;
    uint atlas_phase396;
};
qcm_CharacterE0UvWords qcm_CharacterE0UvWords_make(uint flags252, uint flags256, uint scale_angle260, uint static_offset264, uint atlas_counts268, uint atlas_speed312, uint angular_speed320, uint scroll324, uint centered_scale328, uint parallax_scale348, uint atlas_phase396) { qcm_CharacterE0UvWords result_struct = {flags252, flags256, scale_angle260, static_offset264, atlas_counts268, atlas_speed312, angular_speed320, scroll324, centered_scale328, parallax_scale348, atlas_phase396}; return result_struct; }
struct qcm_CharacterE0UvPlan {
    float2 static_offset;
    float2 scale;
    float angle;
    float2 centered_scale;
    float2 atlas_counts;
    float2 scroll;
    float atlas_speed;
    float atlas_phase;
    float angular_speed;
    float parallax_scale;
    uint clamp_uv;
    uint computed;
    uint issues;
};
qcm_CharacterE0UvPlan qcm_CharacterE0UvPlan_make(float2 static_offset, float2 scale, float angle, float2 centered_scale, float2 atlas_counts, float2 scroll, float atlas_speed, float atlas_phase, float angular_speed, float parallax_scale, uint clamp_uv, uint computed, uint issues) { qcm_CharacterE0UvPlan result_struct = {static_offset, scale, angle, centered_scale, atlas_counts, scroll, atlas_speed, atlas_phase, angular_speed, parallax_scale, clamp_uv, computed, issues}; return result_struct; }
qcm_CharacterE0UvPlan qcm_character_e0_uv_plan_failure(uint i) {
    return qcm_CharacterE0UvPlan_make(((float2)(0.0)),((float2)(0.0)),0.0,((float2)(0.0)),
        ((float2)(0.0)),((float2)(0.0)),0.0,0.0,0.0,0.0,0u,0u,i);
}
// This is the selected record's actual branch, not general parallax/atlas or
// alternate TEXCOORD12/13/instance override recovery. Caller supplies exact raw
// words and their independent provided/qualified/origin; no hidden raw defaults.
qcm_CharacterE0UvPlan qcm_character_e0_uv_plan(qcm_CharacterE0UvWords w, uint3 raw_gate) {
    if (raw_gate.x!=1u) { return qcm_character_e0_uv_plan_failure(qcm_character_MISSING); }
    if (raw_gate.y!=1u || (raw_gate.z!=1u && raw_gate.z!=2u)) {
        return qcm_character_e0_uv_plan_failure(qcm_character_UNSUPPORTED);
    }
    if ((w.flags252&2097152u)!=0u || (w.flags256&(64u|256u|67108864u))!=0u) {
        return qcm_character_e0_uv_plan_failure(qcm_character_UNSUPPORTED);
    }
    if (((w.atlas_counts268>>16u)&255u)>1u || ((w.atlas_counts268>>24u)&255u)>1u) {
        return qcm_character_e0_uv_plan_failure(qcm_character_UNSUPPORTED);
    }
    // F1514..1517 occurs before the UV block. Actual bit26 override is clear.
    qcm_CharacterHalfReference off_x = qcm_character_half_reference(w.static_offset264&65535u);
    qcm_CharacterHalfReference off_y = qcm_character_half_reference(w.static_offset264>>16u);
    precise float2 scale = ((float2)(1.0));
    uint scale_issues = 0u;
    // F1932..1945: original bit22 selects literal1 or the two decodes.
    if ((w.flags256&4194304u)==0u) {
        qcm_CharacterHalfReference sx = qcm_character_half_reference((w.scale_angle260<<4u)&32752u);
        qcm_CharacterHalfReference sy = qcm_character_half_reference((w.scale_angle260>>7u)&32752u);
        scale_issues = sx.issues|sy.issues;
        if (scale_issues==0u) { scale=float2(sx.value, sy.value); }
    }
    // All remaining decodes execute even when atlas/parallax/animation terms
    // are zero or their later branches inactive: F1946..1992 exact order.
    qcm_CharacterHalfReference angle = qcm_character_half_reference((w.scale_angle260>>22u)<<5u);
    qcm_CharacterHalfReference center_x = qcm_character_half_reference(w.centered_scale328&65535u);
    qcm_CharacterHalfReference center_y = qcm_character_half_reference(w.centered_scale328>>16u);
    // F1961..1965 executes before scroll decodes even for the selected 1x1.
    precise float2 atlas_counts = float2(float((w.atlas_counts268>>16u)&255u), float(w.atlas_counts268>>24u));
    qcm_CharacterHalfReference scroll_x = qcm_character_half_reference(w.scroll324&65535u);
    qcm_CharacterHalfReference scroll_y = qcm_character_half_reference(w.scroll324>>16u);
    qcm_CharacterHalfReference atlas_speed = qcm_character_half_reference(w.atlas_speed312>>16u);
    qcm_CharacterHalfReference atlas_phase = qcm_character_half_reference(w.atlas_phase396&65535u);
    qcm_CharacterHalfReference angular_speed = qcm_character_half_reference(w.angular_speed320>>16u);
    qcm_CharacterHalfReference parallax_scale = qcm_character_half_reference(w.parallax_scale348&65535u);
    uint issues = off_x.issues|off_y.issues|scale_issues|angle.issues|center_x.issues|center_y.issues
        |scroll_x.issues|scroll_y.issues|atlas_speed.issues|atlas_phase.issues|angular_speed.issues|parallax_scale.issues;
    if (issues!=0u) { return qcm_character_e0_uv_plan_failure(issues); }
    return qcm_CharacterE0UvPlan_make(float2(off_x.value, off_y.value),scale,angle.value,
        float2(center_x.value, center_y.value),atlas_counts,float2(scroll_x.value, scroll_y.value),
        atlas_speed.value,atlas_phase.value,angular_speed.value,parallax_scale.value,
        select((w.flags256&1073741824u)!=0u, 1u, 0u),1u,0u);
}
struct qcm_CharacterE0Uv {
    float2 value;
    float4 normal_rotation;
    uint computed;
    uint issues;
};
qcm_CharacterE0Uv qcm_CharacterE0Uv_make(float2 value, float4 normal_rotation, uint computed, uint issues) { qcm_CharacterE0Uv result_struct = {value, normal_rotation, computed, issues}; return result_struct; }
// Exact selected F1997..2011 and2058..2124 source formula, retaining neutral
// time products/Frc/Sin/Cos. No generic local_uv or free completed UV endpoint.
qcm_CharacterE0Uv qcm_character_e0_uv(qcm_CharacterE0UvPlan plan, float2 texcoord0,
    float scene504_w, uint3 runtime_gate) {
    if (plan.computed!=1u || plan.issues!=0u) {
        return qcm_CharacterE0Uv_make(((float2)(0.0)),((float4)(0.0)),0u,plan.issues|qcm_character_MISSING);
    }
    if (runtime_gate.x!=1u) { return qcm_CharacterE0Uv_make(((float2)(0.0)),((float4)(0.0)),0u,qcm_character_MISSING); }
    if (runtime_gate.y!=1u || (runtime_gate.z!=1u && runtime_gate.z!=2u)) {
        return qcm_CharacterE0Uv_make(((float2)(0.0)),((float4)(0.0)),0u,qcm_character_UNSUPPORTED);
    }
    if (!qcm_character_finite2(texcoord0) || !qcm_character_finite(scene504_w)) {
        return qcm_CharacterE0Uv_make(((float2)(0.0)),((float4)(0.0)),0u,qcm_character_NONFINITE);
    }
    precise float time_x = scene504_w*plan.scroll.x;
    precise float scroll_x = frac(time_x);
    precise float offset_x = scroll_x+plan.static_offset.x;
    precise float time_y = scene504_w*plan.scroll.y;
    precise float scroll_y = frac(time_y);
    precise float offset_y = scroll_y+plan.static_offset.y;
    precise float angular_time = scene504_w*plan.angular_speed;
    precise float angular_fraction = frac(angular_time);
    precise float angular_turn = angular_fraction*asfloat(0x40c90fdbu);
    precise float angle = angular_turn+plan.angle;
    precise float sine = sin(angle);
    precise float cosine = cos(angle);
    precise float negative_sine = asfloat(0x80000000u)-sine;
    // Actual bit8 clear phi is TEXCOORD0; actual atlas1x1 phi keeps this UV.
    precise float2 centered = texcoord0-((float2)(0.5));
    precise float2 stretched = centered*plan.centered_scale;
    precise float2 recentered = stretched+((float2)(0.5));
    precise float2 scaled = recentered*plan.scale;
    precise float rotated_x_product = scaled.x*cosine;
    precise float rotated_x = mad(negative_sine,scaled.y,rotated_x_product);
    precise float rotated_y_product = scaled.x*sine;
    precise float rotated_y = mad(cosine,scaled.y,rotated_y_product);
    precise float2 uv = float2(offset_x+rotated_x, offset_y+rotated_y);
    bool atlas_x_active = plan.atlas_counts.x>1.0;
    bool atlas_y_active = plan.atlas_counts.y>1.0;
    bool atlas_active = atlas_y_active || atlas_x_active; // F2075..2077.
    if (!qcm_character_finite(time_x) || !qcm_character_finite(scroll_x) || !qcm_character_finite(offset_x)
        || !qcm_character_finite(time_y) || !qcm_character_finite(scroll_y) || !qcm_character_finite(offset_y)
        || !qcm_character_finite(angular_time) || !qcm_character_finite(angular_fraction)
        || !qcm_character_finite(angular_turn) || !qcm_character_finite(angle)
        || !qcm_character_finite(sine) || !qcm_character_finite(cosine) || !qcm_character_finite(negative_sine)
        || !qcm_character_finite2(centered) || !qcm_character_finite2(stretched)
        || !qcm_character_finite2(recentered) || !qcm_character_finite2(scaled)
        || !qcm_character_finite(rotated_x_product) || !qcm_character_finite(rotated_x)
        || !qcm_character_finite(rotated_y_product) || !qcm_character_finite(rotated_y)
        || !qcm_character_finite2(uv)) {
        return qcm_CharacterE0Uv_make(((float2)(0.0)),((float4)(0.0)),0u,qcm_character_NONFINITE);
    }
    if (atlas_active) { return qcm_CharacterE0Uv_make(((float2)(0.0)),((float4)(0.0)),0u,qcm_character_UNSUPPORTED); }
    precise float2 selected = uv;
    if (plan.clamp_uv==1u) { selected=clamp(uv,((float2)(0.0)),((float2)(1.0))); } // Original SAT only.
    return qcm_CharacterE0Uv_make(selected,float4(1.0, 0.0, 0.0, 1.0),1u,0u);
}

struct qcm_Character2e05PostSample {
    float3 instance_sample2048;
    float3 contribution2065;
    uint computed;
    uint issues;
};
qcm_Character2e05PostSample qcm_Character2e05PostSample_make(float3 instance_sample2048, float3 contribution2065, uint computed, uint issues) { qcm_Character2e05PostSample result_struct = {instance_sample2048, contribution2065, computed, issues}; return result_struct; }
struct qcm_CharacterE0Weight {
    float sampled_product982;
    float before_instance_weight1018;
    uint computed;
    uint issues;
};
qcm_CharacterE0Weight qcm_CharacterE0Weight_make(float sampled_product982, float before_instance_weight1018, uint computed, uint issues) { qcm_CharacterE0Weight result_struct = {sampled_product982, before_instance_weight1018, computed, issues}; return result_struct; }
qcm_CharacterE0Weight qcm_character_e0_weight_failure(uint i) {
    return qcm_CharacterE0Weight_make(0.0,0.0,0u,i);
}
// F1349..1450 selected continuation: original bit8192 set / bit512 clear /
// bit28 clear. Other source branches remain unsupported, not neutral values.
// sample_r is the R channel of the already executed original R81/s0 request
// at TEXCOORDS0 (not the animated color/normal UV); its remap/sampler qualified
// endpoint is independent of the selected raw and mesh COLOR qualification.
qcm_CharacterE0Weight qcm_character_e0_weight(uint flags252, uint flags256, uint slot_index,
    float4 vertex_color, float sample_r, float previous_coverage929,
    uint3 raw_gate, uint3 sample_gate, uint3 color_gate,
    uint3 coverage_gate) {
    if (raw_gate.x!=1u || sample_gate.x!=1u || coverage_gate.x!=1u) {
        return qcm_character_e0_weight_failure(qcm_character_MISSING);
    }
    if (raw_gate.y!=1u || sample_gate.y!=1u || coverage_gate.y!=1u
        || (raw_gate.z!=1u && raw_gate.z!=2u) || (sample_gate.z!=1u && sample_gate.z!=2u)
        || (coverage_gate.z!=1u && coverage_gate.z!=2u)) {
        return qcm_character_e0_weight_failure(qcm_character_UNSUPPORTED);
    }
    if ((flags256&8192u)==0u || (flags256&512u)!=0u || (flags252&268435456u)!=0u) {
        return qcm_character_e0_weight_failure(qcm_character_UNSUPPORTED);
    }
    uint source_selector943 = (flags252>>4u)&7u;
    uint selector945 = select(source_selector943==4u, slot_index, source_selector943);
    precise float selected_color955 = 1.0;
    if (selector945<=3u) {
        if (color_gate.x!=1u) { return qcm_character_e0_weight_failure(qcm_character_MISSING); }
        if (color_gate.y!=1u || (color_gate.z!=1u && color_gate.z!=2u)) {
            return qcm_character_e0_weight_failure(qcm_character_UNSUPPORTED);
        }
        if (selector945==0u) { selected_color955=vertex_color.x; }
        else if (selector945==1u) { selected_color955=vertex_color.y; }
        else if (selector945==2u) { selected_color955=vertex_color.z; }
        else { selected_color955=vertex_color.w; }
    }
    if (!qcm_character_finite(selected_color955) || !qcm_character_finite(sample_r)
        || !qcm_character_finite(previous_coverage929)) {
        return qcm_character_e0_weight_failure(qcm_character_NONFINITE);
    }
    // Product always executes, including coverage>=1 selecting original 0.
    precise float product982 = sample_r*selected_color955;
    if (!qcm_character_finite(product982)) { return qcm_character_e0_weight_failure(qcm_character_NONFINITE); }
    precise float weight1013 = select(previous_coverage929>=1.0, 0.0, product982);
    return qcm_CharacterE0Weight_make(product982,weight1013,1u,0u);
}
struct qcm_Character2e05Selected {
    uint4 words189;
    bool skip196;
    uint computed;
    uint issues;
};
qcm_Character2e05Selected qcm_Character2e05Selected_make(uint4 words189, bool skip196, uint computed, uint issues) { qcm_Character2e05Selected result_struct = {words189, skip196, computed, issues}; return result_struct; }
// F438..505: t24 snapshot/row producer is distinct from the selected t0
// instance words. The original two t24 row loads remain a caller obligation
// even when source165 selects t0. U32 carriers preserve every packed bit.
qcm_Character2e05Selected qcm_character_2e05_select_instance(uint source165, uint4 instance_words158,
    uint4 t24_words184, uint source164, uint source175,
    uint3 t24_gate, uint3 instance_gate) {
    if (t24_gate.x!=1u) { return qcm_Character2e05Selected_make(((uint4)(0u)),false,0u,qcm_character_MISSING); }
    if (t24_gate.y!=1u || (t24_gate.z!=1u && t24_gate.z!=2u)) {
        return qcm_Character2e05Selected_make(((uint4)(0u)),false,0u,qcm_character_UNSUPPORTED);
    }
    uint4 selected = t24_words184;
    if (source165!=0u) {
        if (instance_gate.x!=1u) { return qcm_Character2e05Selected_make(((uint4)(0u)),false,0u,qcm_character_MISSING); }
        if (instance_gate.y!=1u || (instance_gate.z!=1u && instance_gate.z!=2u)) {
            return qcm_Character2e05Selected_make(((uint4)(0u)),false,0u,qcm_character_UNSUPPORTED);
        }
        selected=instance_words158;
    }
    bool skip = qcm_character_2e05_skip_modulation(source164,source175);
    return qcm_Character2e05Selected_make(selected,skip,1u,0u);
}
qcm_Character2e05PostSample qcm_character_2e05_post_failure(uint i) {
    return qcm_Character2e05PostSample_make(((float3)(0.0)),((float3)(0.0)),0u,i);
}
// Original F502..505 occurs upstream of the sample. The caller evaluates this
// pure U32 producer there using qualified same-context source164/source175.
bool qcm_character_2e05_skip_modulation(uint source164, uint source175) {
    uint mask194 = 1u<<(source164&31u);
    return (source175&mask194)==0u;
}
// F2695..2741. selected189..192 is its own t0/t24 producer, not fileR77 or
// another family's instance record. Runtime inputs each have semantic gates.
qcm_Character2e05PostSample qcm_character_2e05_post_sample(float3 sample_rgb, float3 contribution2024,
    uint4 selected_words189, bool skip196,
    uint3 selected_gate, uint material88_word3, uint3 material88_gate) {
    if (selected_gate.x!=1u) { return qcm_character_2e05_post_failure(qcm_character_MISSING); }
    if (selected_gate.y!=1u || (selected_gate.z!=1u && selected_gate.z!=2u)) {
        return qcm_character_2e05_post_failure(qcm_character_UNSUPPORTED);
    }
    if (!qcm_character_finite3(sample_rgb) || !qcm_character_finite3(contribution2024)) {
        return qcm_character_2e05_post_failure(qcm_character_NONFINITE);
    }
    qcm_CharacterHalfReference a = qcm_character_half_reference(selected_words189.x&65535u);
    qcm_CharacterHalfReference b = qcm_character_half_reference(selected_words189.x>>16u);
    qcm_CharacterHalfReference c = qcm_character_half_reference(selected_words189.y&65535u);
    qcm_CharacterHalfReference tint_r = qcm_character_half_reference((selected_words189.z<<4u)&32752u);
    qcm_CharacterHalfReference tint_g = qcm_character_half_reference((selected_words189.z>>7u)&32752u);
    qcm_CharacterHalfReference tint_b = qcm_character_half_reference((selected_words189.z>>22u)<<5u);
    qcm_CharacterHalfReference strength = qcm_character_half_reference(selected_words189.w&65535u);
    uint half_issues = a.issues|b.issues|c.issues|tint_r.issues|tint_g.issues|tint_b.issues|strength.issues;
    if (half_issues!=0u) { return qcm_character_2e05_post_failure(half_issues); }
    // These products are unconditional in source, including skip196==true.
    precise float3 instance_sample = float3(a.value*sample_rgb.x, b.value*sample_rgb.y, c.value*sample_rgb.z);
    if (!qcm_character_finite3(instance_sample)) { return qcm_character_2e05_post_failure(qcm_character_NONFINITE); }
    precise float3 value = contribution2024;
    if (!skip196) {
        if (material88_gate.x!=1u) { return qcm_character_2e05_post_failure(qcm_character_MISSING); }
        if (material88_gate.y!=1u || (material88_gate.z!=1u && material88_gate.z!=2u)) {
            return qcm_character_2e05_post_failure(qcm_character_UNSUPPORTED);
        }
        precise float material88_w = asfloat(material88_word3);
        if (!qcm_character_finite(material88_w)) { return qcm_character_2e05_post_failure(qcm_character_NONFINITE); }
        if (material88_w==0.0) {
            precise float tint_r_times_rgb = tint_r.value*contribution2024.x;
            precise float strengthened_r = tint_r_times_rgb*strength.value;
            precise float tint_g_times_rgb = tint_g.value*contribution2024.y;
            precise float strengthened_g = tint_g_times_rgb*strength.value;
            precise float tint_b_times_rgb = tint_b.value*contribution2024.z;
            precise float strengthened_b = tint_b_times_rgb*strength.value;
            precise float3 tint_times_rgb = float3(tint_r_times_rgb, tint_g_times_rgb, tint_b_times_rgb);
            precise float3 strengthened = float3(strengthened_r, strengthened_g, strengthened_b);
            if (!qcm_character_finite3(tint_times_rgb) || !qcm_character_finite3(strengthened)) {
                return qcm_character_2e05_post_failure(qcm_character_NONFINITE);
            }
            value=strengthened;
        }
    }
    return qcm_Character2e05PostSample_make(instance_sample,value,1u,0u);
}

// requires: qcm_character_local, qcm_character_uv_and_instance
// Own e0c71d07 selected layer-0 UV, instance prelude and C/N reference.
// Caller executes implicit requests before varying validity is consumed.
// This is a finite source reference, not original fast/native GPU identity.
struct qcm_CharacterE0UvRequest {
    float2 request_uv;
    float4 normal_rotation;
    uint issues;
};
qcm_CharacterE0UvRequest qcm_CharacterE0UvRequest_make(float2 request_uv, float4 normal_rotation, uint issues) { qcm_CharacterE0UvRequest result_struct = {request_uv, normal_rotation, issues}; return result_struct; }
// Requires the uniform raw plan to have succeeded. Do not substitute failed
// plan values. Nonfinite varying coordinates are retained as original request
// coordinates; issues are consumed only after the implicit requests.
qcm_CharacterE0UvRequest qcm_character_e0_uv_request(qcm_CharacterE0UvPlan plan, float2 texcoord0,
    float scene504_w) {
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
    bool atlas_active = atlas_y_active || atlas_x_active;
    uint issues = 0u;
    if (!qcm_character_finite2(texcoord0) || !qcm_character_finite(scene504_w)
        || !qcm_character_finite(time_x) || !qcm_character_finite(scroll_x) || !qcm_character_finite(offset_x)
        || !qcm_character_finite(time_y) || !qcm_character_finite(scroll_y) || !qcm_character_finite(offset_y)
        || !qcm_character_finite(angular_time) || !qcm_character_finite(angular_fraction)
        || !qcm_character_finite(angular_turn) || !qcm_character_finite(angle)
        || !qcm_character_finite(sine) || !qcm_character_finite(cosine) || !qcm_character_finite(negative_sine)
        || !qcm_character_finite2(centered) || !qcm_character_finite2(stretched)
        || !qcm_character_finite2(recentered) || !qcm_character_finite2(scaled)
        || !qcm_character_finite(rotated_x_product) || !qcm_character_finite(rotated_x)
        || !qcm_character_finite(rotated_y_product) || !qcm_character_finite(rotated_y)
        || !qcm_character_finite2(uv)) { issues=issues|qcm_character_NONFINITE; }
    if (atlas_active) { issues=issues|qcm_character_UNSUPPORTED; }
    precise float2 selected = uv;
    if (plan.clamp_uv==1u) { selected=clamp(uv,((float2)(0.0)),((float2)(1.0))); }
    return qcm_CharacterE0UvRequest_make(selected,float4(1.0, 0.0, 0.0, 1.0),issues);
}

struct qcm_CharacterE0Prelude {
    float3 emission1144;
    float3 static_tint1168;
    float2 static_offset1186;
    float instance_index1380;
    float coverage1381;
    uint issues;
};
qcm_CharacterE0Prelude qcm_CharacterE0Prelude_make(float3 emission1144, float3 static_tint1168, float2 static_offset1186, float instance_index1380, float coverage1381, uint issues) { qcm_CharacterE0Prelude result_struct = {emission1144, static_tint1168, static_offset1186, instance_index1380, coverage1381, issues}; return result_struct; }
// F1451..1646: selected material bits24/25/26 are clear. Independent t8
// flag1086 and signed index1190 are explicit runtime source-semantic inputs.
// Overlay191/202/222 are their own upstream t0/t24 control packet, not R77.
qcm_CharacterE0Prelude qcm_character_e0_prelude(uint packed288, uint tint300, uint static264, uint4 raw77, float scene30_x,
    uint instance_flags1086, uint instance_index1190_word,
    uint3 overlay191_202_222) {
    qcm_CharacterHalfReference r = qcm_character_half_reference((packed288<<4u)&32752u);
    qcm_CharacterHalfReference g = qcm_character_half_reference((packed288>>7u)&32752u);
    qcm_CharacterHalfReference b = qcm_character_half_reference((packed288>>22u)<<5u);
    precise float scene_r1033 = scene30_x*r.value;
    precise float scene_g1034 = scene30_x*g.value;
    precise float scene_b1035 = scene30_x*b.value;
    uint issues = r.issues|g.issues|b.issues;
    if (!qcm_character_finite(scene30_x) || !qcm_character_finite(scene_r1033)
        || !qcm_character_finite(scene_g1034) || !qcm_character_finite(scene_b1035)) {
        issues=issues|qcm_character_NONFINITE;
    }
    bool overlay226 = (overlay191_202_222.y&(1u<<(overlay191_202_222.x&31u)))!=0u;
    precise float3 emission1058 = float3(scene_r1033, scene_g1034, scene_b1035);
    if (overlay226) {
        qcm_CharacterHalfReference half1039 = qcm_character_half_reference(overlay191_202_222.z&65535u);
        precise float4 original77 = asfloat(raw77);
        precise float factor1044 = original77.w*half1039.value;
        precise float r1051 = factor1044*original77.x;
        precise float g1052 = factor1044*original77.y;
        precise float b1053 = factor1044*original77.z;
        precise float r1054 = r1051+scene_r1033;
        precise float g1055 = g1052+scene_g1034;
        precise float b1056 = b1053+scene_b1035;
        emission1058=float3(r1054, g1055, b1056);
        issues=issues|half1039.issues;
        if (!qcm_character_finite4(original77) || !qcm_character_finite(factor1044)
            || !qcm_character_finite3(float3(r1051, g1052, b1053))
            || !qcm_character_finite3(emission1058)) { issues=issues|qcm_character_NONFINITE; }
    }
    // F1497..1510: actual bit25 clear selects these values at1168..1170.
    precise float tint1066 = float(tint300&255u)*asfloat(0x3b808081u);
    precise float tint1070 = float((tint300>>8u)&255u)*asfloat(0x3b808081u);
    precise float tint1074 = float((tint300>>16u)&255u)*asfloat(0x3b808081u);
    precise float3 tint1168 = float3(tint1066, tint1070, tint1074);
    if (!qcm_character_finite3(tint1168)) { issues=issues|qcm_character_NONFINITE; }
    // F1514..1517 is retained between the first and second overlay; the
    // actual bit26 clear selects these static decodes at1186/1187.
    // See source-order receipt: the caller passes the saved half outputs.
    qcm_CharacterHalfReference off_x1079 = qcm_character_half_reference(static264&65535u);
    qcm_CharacterHalfReference off_y1081 = qcm_character_half_reference(static264>>16u);
    issues=issues|off_x1079.issues|off_y1081.issues;
    // Actual bit24 clear selects1058 at1119..21. The second overlay is a
    // distinct original execution, retaining its own decode and arithmetic.
    precise float3 emission1144 = emission1058;
    if (overlay226) {
        qcm_CharacterHalfReference half1125 = qcm_character_half_reference(overlay191_202_222.z&65535u);
        precise float4 original77 = asfloat(raw77);
        precise float factor1130 = original77.w*half1125.value;
        precise float r1137 = factor1130*original77.x;
        precise float g1138 = factor1130*original77.y;
        precise float b1139 = factor1130*original77.z;
        precise float r1140 = r1137+emission1058.x;
        precise float g1141 = g1138+emission1058.y;
        precise float b1142 = b1139+emission1058.z;
        emission1144=float3(r1140, g1141, b1142);
        issues=issues|half1125.issues;
        if (!qcm_character_finite4(original77) || !qcm_character_finite(factor1130)
            || !qcm_character_finite3(float3(r1137, g1138, b1139))
            || !qcm_character_finite3(emission1144)) { issues=issues|qcm_character_NONFINITE; }
    }
    // This conversion executes before the select even when flag32 is clear.
    precise float index1193 = float(asint(instance_index1190_word));
    precise float index1194 = select((instance_flags1086&32u)!=0u, index1193, -1.0);
    if (!qcm_character_finite(index1193) || !qcm_character_finite(index1194)) {
        issues=issues|qcm_character_NONFINITE;
    }
    // Actual material bit22 clear selects previous coverage929, whose initial
    // loop phi is literal +0. It does not select weight1018 as coverage.
    return qcm_CharacterE0Prelude_make(emission1144,tint1168,float2(off_x1079.value, off_y1081.value),index1194,0.0,issues);
}

// Original uniform C/N coefficients execute even on the selected basic branches.
// Source order F2313..2353 then F2383..2389; side/Tx coefficients are outside this cut.
struct qcm_CharacterE0Coefficients {
    float3 lower_rgb;
    float lower_alpha1771;
    float3 upper_rgb;
    float upper_alpha1786;
    float3 gains1791_1793_1797;
    float3 normal1827_1831_1833;
    uint issues;
};
qcm_CharacterE0Coefficients qcm_CharacterE0Coefficients_make(float3 lower_rgb, float lower_alpha1771, float3 upper_rgb, float upper_alpha1786, float3 gains1791_1793_1797, float3 normal1827_1831_1833, uint issues) { qcm_CharacterE0Coefficients result_struct = {lower_rgb, lower_alpha1771, upper_rgb, upper_alpha1786, gains1791_1793_1797, normal1827_1831_1833, issues}; return result_struct; }
qcm_CharacterE0Coefficients qcm_character_e0_coefficients(uint lower304, uint upper300, uint slopes308,
    uint blue312, uint threshold_slope316, uint base320) {
    precise float3 lower = float3(float(lower304&255u), float((lower304>>8u)&255u), float((lower304>>16u)&255u))
        *asfloat(0x3b808081u);
    precise float lower_alpha1771 = float(lower304>>24u);
    precise float3 upper = float3(float(upper300&255u), float((upper300>>8u)&255u), float((upper300>>16u)&255u))
        *asfloat(0x3b808081u);
    precise float upper_alpha1786 = float(upper300>>24u);
    qcm_CharacterHalfReference gain_r = qcm_character_half_reference(slopes308&65535u);
    qcm_CharacterHalfReference gain_g = qcm_character_half_reference(slopes308>>16u);
    qcm_CharacterHalfReference gain_b = qcm_character_half_reference(blue312&65535u);
    qcm_CharacterHalfReference threshold1827 = qcm_character_half_reference(threshold_slope316>>16u);
    qcm_CharacterHalfReference base1831 = qcm_character_half_reference(base320&65535u);
    qcm_CharacterHalfReference slope1833 = qcm_character_half_reference(threshold_slope316&65535u);
    uint issues = gain_r.issues|gain_g.issues|gain_b.issues|threshold1827.issues|base1831.issues|slope1833.issues;
    if (!qcm_character_finite3(lower) || !qcm_character_finite(lower_alpha1771)
        || !qcm_character_finite3(upper) || !qcm_character_finite(upper_alpha1786)) {
        issues=issues|qcm_character_NONFINITE;
    }
    return qcm_CharacterE0Coefficients_make(lower,lower_alpha1771,upper,upper_alpha1786,
        float3(gain_r.value, gain_g.value, gain_b.value),float3(threshold1827.value, base1831.value, slope1833.value),issues);
}

struct qcm_CharacterE0Colour {
    float3 rgb2146;
    float alpha2149;
    float luminance2154;
    uint computed;
    uint issues;
};
qcm_CharacterE0Colour qcm_CharacterE0Colour_make(float3 rgb2146, float alpha2149, float luminance2154, uint computed, uint issues) { qcm_CharacterE0Colour result_struct = {rgb2146, alpha2149, luminance2154, computed, issues}; return result_struct; }
qcm_CharacterE0Colour qcm_character_e0_colour_failure(uint issues) {
    return qcm_CharacterE0Colour_make(((float3)(0.0)),0.0,0.0,0u,issues);
}
// F2313..2353 static coefficients all execute. F2661 true(bit29 clear)
// enters2094, then sign-clear enters2129: the actual basic tint branch.
qcm_CharacterE0Colour qcm_character_e0_colour(float4 color, float3 tint1168, uint s268,
    qcm_CharacterE0Coefficients coefficients, uint luma276) {
    if (!qcm_character_finite4(color) || !qcm_character_finite3(tint1168)) {
        return qcm_character_e0_colour_failure(qcm_character_NONFINITE);
    }
    if (coefficients.issues!=0u) { return qcm_character_e0_colour_failure(coefficients.issues); }
    precise float alpha_scaled2032 = color.a*float(s268&255u);
    precise float alpha_biased2033 = alpha_scaled2032+float((s268>>8u)&255u);
    precise float alpha2034 = alpha_biased2033*asfloat(0x3b808080u);
    precise float3 tint_square2130 = tint1168*tint1168;
    precise float3 minus2133 = tint_square2130-((float3)(1.0));
    precise float3 product2136 = minus2133*1.0; // original2025 phi, bit12 clear
    precise float3 factor2139 = product2136+((float3)(1.0));
    precise float3 rgb2142 = factor2139*color.rgb;
    precise float luma2150 = dot(rgb2142,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    precise float scaled2151 = luma2150*float((luma276>>8u)&255u);
    precise float biased2152 = scaled2151+float(luma276&255u);
    precise float unit2153 = biased2152*asfloat(0x3b808081u);
    if (!qcm_character_finite(alpha_scaled2032) || !qcm_character_finite(alpha_biased2033)
        || !qcm_character_finite(alpha2034) || !qcm_character_finite3(tint_square2130)
        || !qcm_character_finite3(minus2133) || !qcm_character_finite3(product2136)
        || !qcm_character_finite3(factor2139) || !qcm_character_finite3(rgb2142)
        || !qcm_character_finite(luma2150) || !qcm_character_finite(scaled2151)
        || !qcm_character_finite(biased2152) || !qcm_character_finite(unit2153)) {
        return qcm_character_e0_colour_failure(qcm_character_NONFINITE);
    }
    return qcm_CharacterE0Colour_make(rgb2142,alpha2034,clamp(unit2153,0.0,1.0),1u,0u);
}

struct qcm_CharacterE0Normal {
    float2 normal_xy2237;
    float smoothness2236;
    float visibility2239;
    uint computed;
    uint issues;
};
qcm_CharacterE0Normal qcm_CharacterE0Normal_make(float2 normal_xy2237, float smoothness2236, float visibility2239, uint computed, uint issues) { qcm_CharacterE0Normal result_struct = {normal_xy2237, smoothness2236, visibility2239, computed, issues}; return result_struct; }
qcm_CharacterE0Normal qcm_character_e0_normal_failure(uint issues) {
    return qcm_CharacterE0Normal_make(((float2)(0.0)),0.0,0.0,0u,issues);
}
// F2869 true(bit30 clear) enters2231 after mandatory GA normalization;
//2223 remap is not executed by this record. Original static half decodes remain.
qcm_CharacterE0Normal qcm_character_e0_normal(float4 normal, uint g272, float4 rotation) {
    if (!qcm_character_finite4(normal) || !qcm_character_finite4(rotation)) {
        return qcm_character_e0_normal_failure(qcm_character_NONFINITE);
    }
    precise float strength2197 = float((g272>>16u)&255u)*asfloat(0x3b808080u);
    precise float scaled2198 = normal.r*float(g272&255u);
    precise float biased2199 = scaled2198+float((g272>>8u)&255u);
    precise float g2200 = biased2199*asfloat(0x3b808080u);
    precise float2 shifted2201 = normal.ga-((float2)(0.5));
    precise float2 scaled2203 = shifted2201*strength2197;
    precise float2 centered2205 = scaled2203+((float2)(0.5));
    precise float2 twice2207 = centered2205*2.0;
    precise float2 xy2208 = twice2207-((float2)(1.0));
    precise float sum2211 = xy2208.x+xy2208.y;
    precise float x2212 = sum2211*0.5;
    precise float difference2213 = xy2208.x-xy2208.y;
    precise float y2214 = difference2213*0.5;
    precise float abs2215 = abs(x2212);
    precise float z2216 = 1.0-abs2215;
    precise float abs2217 = abs(y2214);
    precise float z2218 = z2216-abs2217;
    precise float length2219 = dot(float3(x2212, y2214, z2218),float3(x2212, y2214, z2218));
    if (!qcm_character_finite(strength2197) || !qcm_character_finite(scaled2198)
        || !qcm_character_finite(biased2199) || !qcm_character_finite(g2200)
        || !qcm_character_finite2(shifted2201) || !qcm_character_finite2(scaled2203)
        || !qcm_character_finite2(centered2205) || !qcm_character_finite2(twice2207)
        || !qcm_character_finite2(xy2208) || !qcm_character_finite(sum2211)
        || !qcm_character_finite(x2212) || !qcm_character_finite(difference2213)
        || !qcm_character_finite(y2214) || !qcm_character_finite(abs2215)
        || !qcm_character_finite(z2216) || !qcm_character_finite(abs2217)
        || !qcm_character_finite(z2218) || !qcm_character_finite(length2219)) {
        return qcm_character_e0_normal_failure(qcm_character_NONFINITE);
    }
    if (length2219<=0.0) { return qcm_character_e0_normal_failure(qcm_character_DOMAIN); }
    precise float inv2220 = rsqrt(length2219);
    precise float x2221 = x2212*inv2220;
    precise float y2222 = y2214*inv2220;
    precise float nx2233 = dot(float2(x2221, y2222),rotation.xy);
    precise float ny2234 = dot(float2(x2221, y2222),rotation.zw);
    if (!qcm_character_finite(inv2220) || !qcm_character_finite(x2221) || !qcm_character_finite(y2222)
        || !qcm_character_finite(nx2233) || !qcm_character_finite(ny2234)) {
        return qcm_character_e0_normal_failure(qcm_character_NONFINITE);
    }
    return qcm_CharacterE0Normal_make(float2(nx2233, ny2234),g2200,normal.b,1u,0u);
}

// Same selected plan as the sealed source leaf, using the original prelude
// static-half outputs rather than repeating1079/1081.
qcm_CharacterE0UvPlan qcm_character_e0_layer_uv_plan(qcm_CharacterE0UvWords w, float2 static_offset1186, uint3 raw_gate) {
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
    // Static offset1079/1081 was decoded once at its actual prelude position.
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
    uint issues = scale_issues|angle.issues|center_x.issues|center_y.issues
        |scroll_x.issues|scroll_y.issues|atlas_speed.issues|atlas_phase.issues|angular_speed.issues|parallax_scale.issues;
    if (issues!=0u) { return qcm_character_e0_uv_plan_failure(issues); }
    return qcm_CharacterE0UvPlan_make(static_offset1186,scale,angle.value,
        float2(center_x.value, center_y.value),atlas_counts,float2(scroll_x.value, scroll_y.value),
        atlas_speed.value,atlas_phase.value,angular_speed.value,parallax_scale.value,
        select((w.flags256&1073741824u)!=0u, 1u, 0u),1u,0u);
}
struct qcm_CharacterE0WeightValues {
    float product982;
    float weight1018;
    uint issues;
};
qcm_CharacterE0WeightValues qcm_CharacterE0WeightValues_make(float product982, float weight1018, uint issues) { qcm_CharacterE0WeightValues result_struct = {product982, weight1018, issues}; return result_struct; }
// Actual selected bit13 set / bit9 clear / bit28 clear; slot0 and the
// original initial previousCoverage929 +0. Values are retained for subsequent
// source consumers; no failed zero carrier is multiplied into a later field.
qcm_CharacterE0WeightValues qcm_character_e0_weight_values(uint flags252, float4 vertex_color, float r81) {
    uint selector943 = (flags252>>4u)&7u;
    uint selector945 = select(selector943==4u, 0u, selector943);
    precise float selected955 = 1.0;
    if (selector945==0u) { selected955=vertex_color.x; }
    else if (selector945==1u) { selected955=vertex_color.y; }
    else if (selector945==2u) { selected955=vertex_color.z; }
    else if (selector945==3u) { selected955=vertex_color.w; }
    precise float product982 = r81*selected955;
    precise float previous929 = 0.0;
    precise float weight1013 = select(previous929>=1.0, 0.0, product982);
    uint issues = 0u;
    if (!qcm_character_finite(r81) || !qcm_character_finite(selected955)
        || !qcm_character_finite(product982) || !qcm_character_finite(weight1013)) {
        issues=qcm_character_NONFINITE;
    }
    return qcm_CharacterE0WeightValues_make(product982,weight1013,issues);
}

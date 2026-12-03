// Own PS2e05cc1d source-ordered finite first-surface reference.
// Original runtime endpoints are authored source-semantic inputs. Not native.
// requires: qcm_character_local, qcm_character_uv_and_instance, qcm_character_2e05_types
struct qcm_Character2e05Prelude {
    float3 tint548;
    float2 offset566;
    float index574;
    uint issues;
};
qcm_Character2e05Prelude qcm_Character2e05Prelude_make(float3 tint548, float2 offset566, float index574, uint issues) { qcm_Character2e05Prelude result_struct = {tint548, offset566, index574, issues}; return result_struct; }
// F861..942: selected EXEC25/26 clear. The t8+192 flags/index endpoints
// remain independent of material flags. Signed index conversion executes
// even when its later select returns the original -1 literal.
qcm_Character2e05Prelude qcm_character_2e05_prelude(uint tint204, uint offset168,
    uint flags526, uint index570) {
    precise float r506 = float(tint204&255u)*asfloat(0x3b808081u);
    precise float g510 = float((tint204>>8u)&255u)*asfloat(0x3b808081u);
    precise float b514 = float((tint204>>16u)&255u)*asfloat(0x3b808081u);
    qcm_CharacterHalfReference x519 = qcm_character_half_reference(offset168&65535u);
    qcm_CharacterHalfReference y521 = qcm_character_half_reference(offset168>>16u);
    precise float index573 = float(asint(index570));
    precise float index574 = select((flags526&32u)!=0u, index573, -1.0);
    uint issues = x519.issues|y521.issues;
    if (!qcm_character_finite3(float3(r506, g510, b514))
        || !qcm_character_finite(index573) || !qcm_character_finite(index574)) {
        issues=issues|qcm_character_NONFINITE;
    }
    return qcm_Character2e05Prelude_make(float3(r506, g510, b514),
        float2(x519.value, y521.value),index574,issues);
}
struct qcm_Character2e05UvPlan {
    float2 offset566;
    float2 scale830;
    float angle836;
    float2 center841;
    float2 atlas850;
    float2 scroll856;
    float atlas863;
    float phase868;
    float angular873;
    float parallax878;
    uint clamp_uv;
    uint computed;
    uint issues;
};
qcm_Character2e05UvPlan qcm_Character2e05UvPlan_make(float2 offset566, float2 scale830, float angle836, float2 center841, float2 atlas850, float2 scroll856, float atlas863, float phase868, float angular873, float parallax878, uint clamp_uv, uint computed, uint issues) { qcm_Character2e05UvPlan result_struct = {offset566, scale830, angle836, center841, atlas850, scroll856, atlas863, phase868, angular873, parallax878, clamp_uv, computed, issues}; return result_struct; }
qcm_Character2e05UvPlan qcm_character_2e05_uv_failure(uint i) {
    return qcm_Character2e05UvPlan_make(((float2)(0.0)),((float2)(0.0)),0.0,
        ((float2)(0.0)),((float2)(0.0)),((float2)(0.0)),0.0,0.0,0.0,0.0,0u,0u,i);
}
// F1173..1292 selected branch: UV0/identity, no transform/remap/parallax.
// Still decode all mandatory atlas/phase/angular/parallax coefficients.
qcm_Character2e05UvPlan qcm_character_2e05_uv_plan(uint flags156, uint exec160,
    uint scale164, float2 offset566, uint atlas172,
    uint center232, uint scroll228, uint atlas216,
    uint phase300, uint angular224, uint parallax252) {
    if ((flags156&2097152u)!=0u || (exec160&(64u|256u|4194304u))!=0u) {
        return qcm_character_2e05_uv_failure(qcm_character_UNSUPPORTED);
    }
    precise float2 scale = ((float2)(1.0));
    uint issues = 0u;
    // F1223..1241: actual EXEC22 clear enters820 and performs both halves.
    if ((exec160&4194304u)==0u) {
        qcm_CharacterHalfReference x825 = qcm_character_half_reference((scale164<<4u)&32752u);
        qcm_CharacterHalfReference y828 = qcm_character_half_reference((scale164>>7u)&32752u);
        issues=x825.issues|y828.issues;
        scale=float2(x825.value, y828.value);
    }
    qcm_CharacterHalfReference angle836 = qcm_character_half_reference((scale164>>22u)<<5u);
    qcm_CharacterHalfReference x841 = qcm_character_half_reference(center232&65535u);
    qcm_CharacterHalfReference y843 = qcm_character_half_reference(center232>>16u);
    precise float2 atlas850 = float2(float((atlas172>>16u)&255u), float(atlas172>>24u));
    qcm_CharacterHalfReference x856 = qcm_character_half_reference(scroll228&65535u);
    qcm_CharacterHalfReference y858 = qcm_character_half_reference(scroll228>>16u);
    qcm_CharacterHalfReference atlas863 = qcm_character_half_reference(atlas216>>16u);
    qcm_CharacterHalfReference phase868 = qcm_character_half_reference(phase300&65535u);
    qcm_CharacterHalfReference angular873 = qcm_character_half_reference(angular224>>16u);
    qcm_CharacterHalfReference parallax878 = qcm_character_half_reference(parallax252&65535u);
    issues=issues|angle836.issues|x841.issues|y843.issues|x856.issues|y858.issues
        |atlas863.issues|phase868.issues|angular873.issues|parallax878.issues;
    if (!qcm_character_finite2(offset566)) { issues=issues|qcm_character_NONFINITE; }
    if (atlas850.x>1.0 || atlas850.y>1.0) { issues=issues|qcm_character_UNSUPPORTED; }
    if (issues!=0u) { return qcm_character_2e05_uv_failure(issues); }
    return qcm_Character2e05UvPlan_make(offset566,scale,angle836.value,
        float2(x841.value, y843.value),atlas850,float2(x856.value, y858.value),
        atlas863.value,phase868.value,angular873.value,parallax878.value,
        select((exec160&1073741824u)!=0u, 1u, 0u),1u,0u);
}
struct qcm_Character2e05UvRequest { float2 value; uint issues; };
qcm_Character2e05UvRequest qcm_Character2e05UvRequest_make(float2 value, uint issues) { qcm_Character2e05UvRequest result_struct = {value, issues}; return result_struct; }
// F1295..1420. Varying issues are consumed after every implicit request;
// failed varying coordinates are never replaced by a zero coordinate.
qcm_Character2e05UvRequest qcm_character_2e05_uv_request(qcm_Character2e05UvPlan plan,
    float2 uv95, float time884) {
    precise float time885 = time884*plan.scroll856.x;
    precise float frac886 = frac(time885);
    precise float offset887 = frac886+plan.offset566.x;
    precise float time888 = time884*plan.scroll856.y;
    precise float frac889 = frac(time888);
    precise float offset890 = frac889+plan.offset566.y;
    precise float time891 = time884*plan.angular873;
    precise float frac892 = frac(time891);
    precise float turn893 = frac892*asfloat(0x40c90fdbu);
    precise float angle894 = turn893+plan.angle836;
    precise float sine895 = sin(angle894);
    precise float cosine896 = cos(angle894);
    precise float negative897 = asfloat(0x80000000u)-sine895;
    precise float2 centered939 = uv95-((float2)(0.5));
    precise float2 stretch941 = centered939*plan.center841;
    precise float2 recenter943 = stretch941+((float2)(0.5));
    precise float2 scale945 = recenter943*plan.scale830;
    precise float prod947 = scale945.x*cosine896;
    precise float rot948 = mad(negative897,scale945.y,prod947);
    precise float prod949 = scale945.x*sine895;
    precise float rot950 = mad(cosine896,scale945.y,prod949);
    precise float2 value951 = float2(offset887+rot948, offset890+rot950);
    uint issues = 0u;
    if (!qcm_character_finite2(uv95) || !qcm_character_finite(time884)
        || !qcm_character_finite(time885) || !qcm_character_finite(frac886)
        || !qcm_character_finite(offset887) || !qcm_character_finite(time888)
        || !qcm_character_finite(frac889) || !qcm_character_finite(offset890)
        || !qcm_character_finite(time891) || !qcm_character_finite(frac892)
        || !qcm_character_finite(turn893) || !qcm_character_finite(angle894)
        || !qcm_character_finite(sine895) || !qcm_character_finite(cosine896)
        || !qcm_character_finite(negative897) || !qcm_character_finite2(centered939)
        || !qcm_character_finite2(stretch941) || !qcm_character_finite2(recenter943)
        || !qcm_character_finite2(scale945) || !qcm_character_finite(prod947)
        || !qcm_character_finite(rot948) || !qcm_character_finite(prod949)
        || !qcm_character_finite(rot950) || !qcm_character_finite2(value951)) {
        issues=qcm_character_NONFINITE;
    }
    precise float2 selected989 = value951;
    if (plan.clamp_uv==1u) { selected989=clamp(value951,((float2)(0.0)),((float2)(1.0))); }
    return qcm_Character2e05UvRequest_make(selected989,issues);
}
// Every raw first-layer static half that really executes in F1610..1728,
// including later inactive side channels. Do not suppress by zero weight.
struct qcm_Character2e05Coefficients {
    float3 colour1140; float3 tint1153; float3 gains1166;
    float2 luma1177; float3 normal1192;
    float side1224; float2 side1229; float side1236;
    float mix1242; float3 packed1248; uint issues;
};
qcm_Character2e05Coefficients qcm_Character2e05Coefficients_make(float3 colour1140, float3 tint1153, float3 gains1166, float2 luma1177, float3 normal1192, float side1224, float2 side1229, float side1236, float mix1242, float3 packed1248, uint issues) { qcm_Character2e05Coefficients result_struct = {colour1140, tint1153, gains1166, luma1177, normal1192, side1224, side1229, side1236, mix1242, packed1248, issues}; return result_struct; }
qcm_Character2e05Coefficients qcm_character_2e05_coefficients(uint tint208, uint tint204, uint gains212,
    uint gain216, uint luma180, uint threshold220, uint base224,
    uint side184, uint side200, uint side248, uint strength188,
    uint optical_colour288) {
    precise float3 colour1140 = float3(float(tint208&255u), float((tint208>>8u)&255u), float((tint208>>16u)&255u))
        *asfloat(0x3b808081u);
    precise float3 tint1153 = float3(float(tint204&255u), float((tint204>>8u)&255u), float((tint204>>16u)&255u))
        *asfloat(0x3b808081u);
    qcm_CharacterHalfReference gain1166 = qcm_character_half_reference(gains212&65535u);
    qcm_CharacterHalfReference gain1168 = qcm_character_half_reference(gains212>>16u);
    qcm_CharacterHalfReference gain1172 = qcm_character_half_reference(gain216&65535u);
    precise float2 luma1177 = float2(float(luma180&255u), float((luma180>>8u)&255u));
    qcm_CharacterHalfReference threshold1192 = qcm_character_half_reference(threshold220>>16u);
    qcm_CharacterHalfReference base1196 = qcm_character_half_reference(base224&65535u);
    qcm_CharacterHalfReference slope1198 = qcm_character_half_reference(threshold220&65535u);
    // F1687..1692 executed bytes even with material17 inactive.
    precise float side1215 = float((luma180>>16u)&255u);
    precise float side1218 = float(luma180>>24u)*asfloat(0x3b808081u);
    qcm_CharacterHalfReference side1224 = qcm_character_half_reference((side184>>22u)<<5u);
    qcm_CharacterHalfReference side1229 = qcm_character_half_reference(side200&65535u);
    qcm_CharacterHalfReference side1231 = qcm_character_half_reference(side200>>16u);
    qcm_CharacterHalfReference side1236 = qcm_character_half_reference(side248&65535u);
    precise float strength1242 = float(strength188>>24u)*asfloat(0x3b808081u);
    qcm_CharacterHalfReference er1248 = qcm_character_half_reference((optical_colour288<<4u)&32752u);
    qcm_CharacterHalfReference eg1251 = qcm_character_half_reference((optical_colour288>>7u)&32752u);
    qcm_CharacterHalfReference eb1254 = qcm_character_half_reference((optical_colour288>>22u)<<5u);
    uint issues = gain1166.issues|gain1168.issues|gain1172.issues|threshold1192.issues
        |base1196.issues|slope1198.issues|side1224.issues|side1229.issues|side1231.issues
        |side1236.issues|er1248.issues|eg1251.issues|eb1254.issues;
    if (!qcm_character_finite3(colour1140) || !qcm_character_finite3(tint1153)
        || !qcm_character_finite2(luma1177) || !qcm_character_finite(side1215)
        || !qcm_character_finite(side1218) || !qcm_character_finite(strength1242)) {
        issues=issues|qcm_character_NONFINITE;
    }
    return qcm_Character2e05Coefficients_make(colour1140,tint1153,
        float3(gain1166.value, gain1168.value, gain1172.value),luma1177,
        float3(threshold1192.value, base1196.value, slope1198.value),
        side1224.value,float2(side1229.value, side1231.value),side1236.value,
        strength1242,float3(er1248.value, eg1251.value, eb1254.value),issues);
}
struct qcm_Character2e05SurfaceLocal {
    float3 layer_rgb; float luma1473; float luma1477;
    uint computed; uint issues;
};
qcm_Character2e05SurfaceLocal qcm_Character2e05SurfaceLocal_make(float3 layer_rgb, float luma1473, float luma1477, uint computed, uint issues) { qcm_Character2e05SurfaceLocal result_struct = {layer_rgb, luma1473, luma1477, computed, issues}; return result_struct; }
// F2012..2019 selected C inactive literal and actual luminance calculation.
// Keep the already calculated pre-SAT luma for F2147 rather than executing
// the original dot twice or substituting the saturated scalar.
qcm_Character2e05SurfaceLocal qcm_character_2e05_surface_local(uint flags156, float2 luma1177_1180) {
    if ((flags156&384u)!=0u) {
        return qcm_Character2e05SurfaceLocal_make(((float3)(0.0)),0.0,0.0,0u,qcm_character_UNSUPPORTED);
    }
    precise float3 colour1470 = ((float3)(1.0));
    precise float luma1473 = dot(colour1470,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    precise float scaled1474 = luma1473*luma1177_1180.y;
    precise float biased1475 = scaled1474+luma1177_1180.x;
    precise float unit1476 = biased1475*asfloat(0x3b808081u);
    precise float luma1477 = clamp(unit1476,0.0,1.0);
    if (!qcm_character_finite2(luma1177_1180) || !qcm_character_finite(luma1473) || !qcm_character_finite(scaled1474)
        || !qcm_character_finite(biased1475) || !qcm_character_finite(unit1476)) {
        return qcm_Character2e05SurfaceLocal_make(((float3)(0.0)),0.0,0.0,0u,qcm_character_NONFINITE);
    }
    return qcm_Character2e05SurfaceLocal_make(colour1470,luma1473,luma1477,1u,0u);
}
// All 20 source first-layer exit fields F2423..2442, transported separately.
// mfp1829 is NOT the local white C1470; colour1832 is NOT contribution2065.
// colour1832 is a later optical-response multiplier, not additive emission.

// Selected material bit14 active, bit15..18 clear; bit24 selects literal 1. Side RGB must
// have been actually sampled once at UV989/990 before this function.
qcm_Character2e05First qcm_character_2e05_first(uint flags156, uint exec160,
    float3 colour1470, float luma1473, float luma1477,
    float3 side_rgb1539, qcm_Character2e05Coefficients c) {
    if (c.issues!=0u) { return qcm_character_2e05_first_failure(c.issues); }
    if ((flags156&16384u)==0u || (flags156&(32768u|65536u|131072u|262144u))!=0u) {
        return qcm_character_2e05_first_failure(qcm_character_UNSUPPORTED);
    }
    // F2094..2095 are executed after the same actual side Sample. The red
    // select is not consumed while bit17 is clear; it adds no red-channel gate.
    bool literal1208 = (flags156&16777216u)!=0u;
    precise float red1542 = select(literal1208, 1.0, side_rgb1539.r);
    precise float blue1543 = select(literal1208, 1.0, side_rgb1539.b);
    if (!qcm_character_finite3(colour1470) || !qcm_character_finite(luma1473)
        || !qcm_character_finite(luma1477) || !qcm_character_finite(blue1543)) {
        return qcm_character_2e05_first_failure(qcm_character_NONFINITE);
    }
    // F2122 product executes even though bit18 select below returns zero.
    precise float product1562 = blue1543*c.side1224;
    precise float coat1563 = select((flags156&262144u)!=0u, product1562, 0.0);
    precise float3 normalized1581 = ((float3)(1.0));
    if (luma1473>asfloat(0x33ff8cf1u)) {
        precise float reciprocal1573 = 1.0/luma1473;
        precise float3 normalized1574 = reciprocal1573*colour1470;
        if (!qcm_character_finite(reciprocal1573) || !qcm_character_finite3(normalized1574)) {
            return qcm_character_2e05_first_failure(qcm_character_NONFINITE);
        }
        normalized1581=clamp(normalized1574,((float3)(0.0)),((float3)(1.0)));
    }
    precise float3 difference1584 = normalized1581-c.packed1248;
    precise float3 product1587 = difference1584*c.mix1242;
    precise float3 colour1590 = product1587+c.packed1248;
    precise float extra1608 = select((exec160&131072u)!=0u, 1.0, 0.0);
    if (!qcm_character_finite(product1562) || !qcm_character_finite(coat1563)
        || !qcm_character_finite3(difference1584) || !qcm_character_finite3(product1587)
        || !qcm_character_finite3(colour1590) || !qcm_character_finite(extra1608)) {
        return qcm_character_2e05_first_failure(qcm_character_NONFINITE);
    }
    // F2208 slot0 true ->1802: direct values, never multiply by weight1122.
    return qcm_Character2e05First_make(((float2)(0.0)),((float3)(0.0)),colour1590,
        1.0,asfloat(0x3eb33333u),1.0,0.0,0.0,0.0,extra1608,coat1563,
        luma1477,0.0,0.0,0.0,1u,0u);
}
struct qcm_Character2e05PrefixScalars { float value1980; float remainder1981; float selector1990; uint issues; };
qcm_Character2e05PrefixScalars qcm_Character2e05PrefixScalars_make(float value1980, float remainder1981, float selector1990, uint issues) { qcm_Character2e05PrefixScalars result_struct = {value1980, remainder1981, selector1990, issues}; return result_struct; }
// F2540..2654 selected R8.y masks4 and2 set and R8.z mask0x10000000 set.
// Independent t24 row+16 %176/%177 inputs, not material bytes.
qcm_Character2e05PrefixScalars qcm_character_2e05_prefix_scalars(uint4 prefix40, uint4 raw56,
    float scene1913, float scene1951, float2 row176_177, float mask1947,
    float weight1835) {
    precise float raw1956 = asfloat(raw56.x);
    precise float raw1957 = asfloat(raw56.y);
    precise float selected1959 = select(raw1956>=0.0, raw1956, scene1951);
    precise float difference1965 = row176_177.x-scene1951;
    precise float offset1966 = difference1965+selected1959;
    precise float weighted1967 = offset1966*row176_177.y;
    precise float value1968 = weighted1967+scene1951;
    precise float scale1969 = raw1957*row176_177.y;
    precise float difference1974 = 1.0-row176_177.y;
    precise float remainder1975 = clamp(difference1974,0.0,1.0);
    precise float product1976 = scale1969*mask1947;
    precise float value1977 = product1976+value1968;
    precise float selector1990 = 1.0;
    uint selector1985 = (prefix40.x>>7u)&7u;
    if (selector1985==2u) { selector1990=0.0; }
    else if (selector1985==3u) { selector1990=weight1835; }
    else if (selector1985==4u) { selector1990=mask1947; }
    uint issues = 0u;
    if ((prefix40.y&6u)!=6u || (prefix40.z&268435456u)==0u) { issues=qcm_character_UNSUPPORTED; }
    if (!qcm_character_finite(raw1956) || !qcm_character_finite(raw1957)
        || !qcm_character_finite(scene1913) || !qcm_character_finite(scene1951)
        || !qcm_character_finite2(row176_177) || !qcm_character_finite(mask1947)
        || !qcm_character_finite(weight1835) || !qcm_character_finite(selected1959)
        || !qcm_character_finite(difference1965) || !qcm_character_finite(offset1966)
        || !qcm_character_finite(weighted1967) || !qcm_character_finite(value1968)
        || !qcm_character_finite(scale1969) || !qcm_character_finite(difference1974)
        || !qcm_character_finite(remainder1975) || !qcm_character_finite(product1976)
        || !qcm_character_finite(value1977) || !qcm_character_finite(selector1990)) {
        issues=issues|qcm_character_NONFINITE;
    }
    return qcm_Character2e05PrefixScalars_make(value1977,remainder1975,selector1990,issues);
}
struct qcm_Character2e05Material {
    float3 diffuse2971; float3 f02980; float g2983;
    float3 mfp3005; uint computed; uint issues;
};
qcm_Character2e05Material qcm_Character2e05Material_make(float3 diffuse2971, float3 f02980, float g2983, float3 mfp3005, uint computed, uint issues) { qcm_Character2e05Material result_struct = {diffuse2971, f02980, g2983, mfp3005, computed, issues}; return result_struct; }
qcm_Character2e05Material qcm_character_2e05_material_failure(uint i) {
    return qcm_Character2e05Material_make(((float3)(0.0)),((float3)(0.0)),0.0,((float3)(0.0)),0u,i);
}
// F3716..3783 selected prefix-sentinel phi. 2951 is original literal S;
// F3758..3777 is the actually active rawR8 bit17 MFP recolouring operation.
qcm_Character2e05Material qcm_character_2e05_material(float3 instance2942, float3 mfp2948,
    float g2953, uint raw2985) {
    if (!qcm_character_finite3(instance2942) || !qcm_character_finite3(mfp2948)
        || !qcm_character_finite(g2953)) { return qcm_character_2e05_material_failure(qcm_character_NONFINITE); }
    precise float encoded2951 = asfloat(0x3d11e05fu);
    precise float difference2962 = encoded2951+asfloat(0xbdcccccdu);
    precise float sat2963 = clamp(difference2962,0.0,1.0);
    precise float metal2964 = sat2963*asfloat(0x3f8e38e4u);
    precise float floor2965 = min(encoded2951,asfloat(0x3dcccccdu));
    precise float difference2966 = 1.0-metal2964;
    precise float remainder2967 = clamp(difference2966,0.0,1.0);
    precise float3 product2968 = remainder2967*instance2942;
    precise float3 diffuse2971 = clamp(product2968,((float3)(0.0)),((float3)(1.0)));
    precise float3 product2974 = metal2964*instance2942;
    precise float3 sum2977 = product2974+((float3)(floor2965));
    precise float3 f02980 = clamp(sum2977,((float3)(0.0)),((float3)(1.0)));
    precise float g2983 = clamp(g2953,0.0,1.0);
    precise float3 mfp3005 = mfp2948;
    uint issues = 0u;
    if ((raw2985&131072u)!=0u) {
        precise float gb2989 = max(diffuse2971.g,diffuse2971.b);
        precise float maximum2990 = max(diffuse2971.r,gb2989);
        precise float reciprocal2997 = 0.0;
        if (maximum2990>0.0) {
            int bits2993 = asint(maximum2990);
            // maximum2990 is SAT Cd in (0,1]: integer bits in [1,0x3f800000].
            // Thus original nsw C-bits fits signed32; no widened wrap profile.
            int word2994 = 2129859010-bits2993;
            reciprocal2997=asfloat(word2994);
        }
        precise float3 product2998 = diffuse2971*mfp2948;
        precise float3 result3001 = product2998*reciprocal2997;
        if (!qcm_character_finite(gb2989) || !qcm_character_finite(maximum2990)
            || !qcm_character_finite(reciprocal2997) || !qcm_character_finite3(product2998)
            || !qcm_character_finite3(result3001)) { issues=issues|qcm_character_NONFINITE; }
        mfp3005=result3001;
    }
    if (!qcm_character_finite(difference2962) || !qcm_character_finite(sat2963)
        || !qcm_character_finite(metal2964) || !qcm_character_finite(floor2965)
        || !qcm_character_finite(difference2966) || !qcm_character_finite(remainder2967)
        || !qcm_character_finite3(product2968) || !qcm_character_finite3(product2974)
        || !qcm_character_finite3(sum2977) || !qcm_character_finite3(mfp3005)) {
        issues=issues|qcm_character_NONFINITE;
    }
    if (issues!=0u) { return qcm_character_2e05_material_failure(issues); }
    return qcm_Character2e05Material_make(diffuse2971,f02980,g2983,mfp3005,1u,0u);
}

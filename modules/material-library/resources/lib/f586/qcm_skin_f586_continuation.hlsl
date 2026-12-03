// Complete value records and forward-used function declarations.
struct qcm_F586cSide {
    uint issues; float3 mean_free_path; float thickness;
    float h_amount; float h_material; float3 h_rgb;
};
struct qcm_F586cMfp { uint issues; float3 value; };
qcm_F586cSide qcm_f586c_side(bool provided, uint flags, uint execution, uint r86_z, uint r86_w, uint r87_x, uint r87_z, uint r87_w, uint r90_w, uint r93_y, float3 color, float4 side);
qcm_F586cMfp qcm_f586c_mfp(bool provided, uint raw_r8_x, float3 diffuse, float3 mfp);
qcm_SkinLightMaterial qcm_f586c_material(bool provided, uint4 raw_r8, uint runtime_flags, uint layer_flags, uint layers, float3 cd, float3 f0, float3 normal, float occlusion, float coverage, float roughness_filtered, float smoothness_second, float3 transmission, float3 emission, float aux_diffuse, float extra_diffuse, float film_amount, float h_amount, float h_material, float3 h_rgb);
// Registered bounded own f586 side17 continuation, independent of the old9 route.
// Original PS f586a61011d8aaf14f882caaf8cf9cec6dbd96d5080f800984cc209e3a4e70cc.
// Original text SHA7510f68685cb6c42aa7777bbd515712c050cf6f99fb2d54f856e419a61f60cb2.
// requires: qcm_skin_surface, qcm_skin_lighting
// Caller supplies true sampled native numerical values and the same layer's words.
// No implicit resources, authored result, normal repair or whole/native acceptance.



// F2147..2191 decode obligations and F2643..2723 selected side branch.
// H RGB at +272 is packed HALF, not bytes. Only its lerp at +172 high byte is u8.
qcm_F586cSide qcm_f586c_side(bool provided, uint flags, uint execution, uint r86_z, uint r86_w, uint r87_x, uint r87_z, uint r87_w, uint r90_w, uint r93_y, float3 color, float4 side) {
    qcm_F586cSide r = (qcm_F586cSide)0;
    if (!provided) { r.issues = qcm_skin_lighting_issue_missing_input; return r; }
    if ((flags & 16990208u) != 16990208u || (flags & (8192u|32768u|262144u)) != 0u || (execution & 8192u) == 0u) {
        r.issues = qcm_skin_lighting_issue_material_branch; return r;
    }
    if (!qcm_skin_lighting_finite3(color) || !qcm_skin_lighting_finite4(side)) {
        r.issues = qcm_skin_lighting_issue_nonfinite; return r;
    }
    uint gain_byte = (r86_z >> 16u) & 255u;
    precise float thickness_half = float2(f16tof32(((r87_z << 4u) & 32752u) & 65535u), f16tof32(((r87_z << 4u) & 32752u) >> 16u)).x;
    precise float h_amount_coefficient = float(r86_z >> 24u) * asfloat(0x3b808081u);
    // These original pre-branch half conversions are not elided because their
    // later feature branches are inactive. The portable finite domain is explicit.
    precise float extra_coefficient = float2(f16tof32(((r86_w >> 22u) << 5u) & 65535u), f16tof32(((r86_w >> 22u) << 5u) >> 16u)).x;
    precise float2 auxiliary = float2(f16tof32((r87_w) & 65535u), f16tof32((r87_w) >> 16u));
    precise float h_coefficient = float2(f16tof32((r90_w & 65535u) & 65535u), f16tof32((r90_w & 65535u) >> 16u)).x;
    precise float rgb_mix = float(r87_x >> 24u) * asfloat(0x3b808081u);
    precise float3 h_base = float3(float2(f16tof32(((r93_y << 4u) & 32752u) & 65535u), f16tof32(((r93_y << 4u) & 32752u) >> 16u)).x, float2(f16tof32(((r93_y >> 7u) & 32752u) & 65535u), f16tof32(((r93_y >> 7u) & 32752u) >> 16u)).x, float2(f16tof32(((r93_y >> 22u) << 5u) & 65535u), f16tof32(((r93_y >> 22u) << 5u) >> 16u)).x);
    if (!qcm_skin_lighting_finite(thickness_half) || !qcm_skin_lighting_finite(extra_coefficient)
        || !qcm_skin_lighting_finite(auxiliary.x) || !qcm_skin_lighting_finite(auxiliary.y)
        || !qcm_skin_lighting_finite(h_coefficient) || !qcm_skin_lighting_finite3(h_base)) {
        r.issues = qcm_skin_lighting_issue_nonfinite; return r;
    }
    // F2648 selects scalar1 for both R/B when FLAGS24 is set. MFP separately
    // keeps actual side RGB; h is not inferred from this RGB sampling path.
    precise float side_r = select((flags & 0x01000000u) != 0u, 1.0, side.r);
    precise float side_b = select((flags & 0x01000000u) != 0u, 1.0, side.b);
    precise float gain = float(gain_byte) * asfloat(0x3c008081u);
    r.mean_free_path = side.rgb * gain;
    precise float thickness_source = side.a * thickness_half;
    if (!qcm_skin_lighting_finite(thickness_source)) {
        r.issues = qcm_skin_lighting_issue_nonfinite; return r;
    }
    r.thickness = max(thickness_source, asfloat(0x3b808081u));
    r.h_amount = h_amount_coefficient * side_r;
    precise float scaled_h = side_b * h_coefficient;
    r.h_material = select((execution & 0x00200000u) != 0u, scaled_h, h_coefficient);
    precise float inactive_extra_product = side_b * extra_coefficient;
    // FLAGS18 and15 are proved clear, so their final lanes are0; the mandatory
    // product and decoded coefficients above still retain finite obligations.
    if (!qcm_skin_lighting_finite(gain) || !qcm_skin_lighting_finite3(r.mean_free_path)
        || !qcm_skin_lighting_finite(r.h_amount) || !qcm_skin_lighting_finite(scaled_h)
        || !qcm_skin_lighting_finite(inactive_extra_product)) {
        r.issues = qcm_skin_lighting_issue_nonfinite; return r;
    }
    // Original %1943/F2532 Dot3 and conditional reciprocal before SAT.
    precise float luminance = dot(color, float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    if (!qcm_skin_lighting_finite(luminance)) {
        r.issues = qcm_skin_lighting_issue_nonfinite; return r;
    }
    precise float3 normalized = ((float3)(1.0));
    if (luminance > asfloat(0x33ff8cf1u)) {
        precise float inverse = 1.0 / luminance;
        precise float3 source = inverse * color;
        if (!qcm_skin_lighting_finite(inverse) || !qcm_skin_lighting_finite3(source)) {
            r.issues = qcm_skin_lighting_issue_nonfinite; return r;
        }
        normalized = clamp(source, ((float3)(0.0)), ((float3)(1.0)));
    }
    precise float3 difference = normalized - h_base;
    precise float3 weighted = difference * rgb_mix;
    r.h_rgb = weighted + h_base;
    if (!qcm_skin_lighting_finite3(difference) || !qcm_skin_lighting_finite3(weighted)
        || !qcm_skin_lighting_finite3(r.h_rgb)) {
        r.issues = qcm_skin_lighting_issue_nonfinite;
    }
    return r;
}

// F4630..4661 exact signed-word reciprocal. This pure leaf restores the
// R8.x17 formula; the current material caller retains its explicit bit-clear domain.
qcm_F586cMfp qcm_f586c_mfp(bool provided, uint raw_r8_x, float3 diffuse, float3 mfp) {
    qcm_F586cMfp r = (qcm_F586cMfp)0;
    if (!provided) { r.issues = qcm_skin_lighting_issue_missing_input; return r; }
    if (!qcm_skin_lighting_finite3(diffuse) || !qcm_skin_lighting_finite3(mfp)) {
        r.issues = qcm_skin_lighting_issue_nonfinite; return r;
    }
    r.value = mfp;
    if ((raw_r8_x & 0x20000u) == 0u) { return r; }
    if (any(diffuse < ((float3)(0.0))) || any(diffuse > ((float3)(1.0)))) {
        r.issues = qcm_skin_lighting_issue_range; return r;
    }
    precise float largest = max(diffuse.r, max(diffuse.g, diffuse.b));
    precise float reciprocal = 0.0;
    if (largest > 0.0) {
        // For source-SAT diffuse, word0..0x3f800000. This signed subtraction
        // fits int exactly; it is neither division nor a numerical approximation.
        reciprocal = asfloat(2129859010 - asint(largest));
    }
    precise float3 first = diffuse * mfp;
    r.value = first * reciprocal;
    if (!qcm_skin_lighting_finite(reciprocal) || !qcm_skin_lighting_finite3(first)
        || !qcm_skin_lighting_finite3(r.value)) {
        r.issues = qcm_skin_lighting_issue_nonfinite;
    }
    return r;
}

// Bounded new material qualification. Old9 function is unchanged.
qcm_SkinLightMaterial qcm_f586c_material(bool provided, uint4 raw_r8, uint runtime_flags, uint layer_flags, uint layers, float3 cd, float3 f0, float3 normal, float occlusion, float coverage, float roughness_filtered, float smoothness_second, float3 transmission, float3 emission, float aux_diffuse, float extra_diffuse, float film_amount, float h_amount, float h_material, float3 h_rgb) {
    qcm_SkinLightMaterial result = (qcm_SkinLightMaterial)0;
    if (!provided) { result.issues = qcm_skin_lighting_issue_missing_input; return result; }
    // PS7887–7889: original%3891 bit0 selects classified blue-channel/F0/lighting
    // formulas. An explicit ordinary flag is required before this bounded port.
    if ((runtime_flags & 1u) != 0u) { result.issues = qcm_skin_lighting_issue_classification; return result; }
    if (layers != 1u || (raw_r8.y & 0x400000u) != 0u || (raw_r8.x & 0x20000u) != 0u ||
        (layer_flags & 16990208u) != 16990208u || (layer_flags & (8192u|32768u|262144u)) != 0u) {
        result.issues = qcm_skin_lighting_issue_material_branch; return result;
    }
    if (!qcm_skin_lighting_finite3(cd) || !qcm_skin_lighting_finite3(f0) ||
        !qcm_skin_lighting_finite3(normal) || !qcm_skin_lighting_finite(occlusion) ||
        !qcm_skin_lighting_finite(coverage) || !qcm_skin_lighting_finite(roughness_filtered) ||
        !qcm_skin_lighting_finite(smoothness_second) || !qcm_skin_lighting_finite3(transmission) ||
        !qcm_skin_lighting_finite3(emission) || !qcm_skin_lighting_finite(aux_diffuse) ||
        !qcm_skin_lighting_finite(extra_diffuse) || !qcm_skin_lighting_finite(film_amount) ||
        !qcm_skin_lighting_finite(h_amount) || !qcm_skin_lighting_finite(h_material) ||
        !qcm_skin_lighting_finite3(h_rgb)) {
        result.issues = qcm_skin_lighting_issue_nonfinite; return result;
    }
    if (aux_diffuse != 0.0 || extra_diffuse != 0.0 || film_amount != 0.0 ||
        h_amount < 0.0 || h_amount > 1.0 || h_material < 0.0 || h_material > 1.0) {
        result.issues = qcm_skin_lighting_issue_material_branch; return result;
    }
    if (any(cd < ((float3)(0.0))) || any(cd > ((float3)(1.0))) ||
        any(f0 < ((float3)(0.0))) || any(f0 > ((float3)(1.0))) ||
        occlusion < 0.0 || occlusion > 1.0 || coverage < 0.0 || coverage > 1.0 ||
        roughness_filtered <= 0.0 || smoothness_second < 0.0 || smoothness_second > 1.0) {
        result.issues = qcm_skin_lighting_issue_range; return result;
    }
    result.raw_r8 = raw_r8; result.runtime_flags = runtime_flags;
    result.diffuse = cd; result.f0 = f0; result.normal = normal;
    result.occlusion = occlusion; result.coverage = coverage;
    result.roughness_filtered = roughness_filtered; result.smoothness_second = smoothness_second;
    result.back_transmission = transmission; result.emission = emission;
    result.aux_diffuse = aux_diffuse; result.extra_diffuse = extra_diffuse; result.film_amount = film_amount;
    result.h_amount = h_amount; result.h_material = h_material; result.h_rgb = h_rgb;
    return result;
}
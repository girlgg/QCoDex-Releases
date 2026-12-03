// requires: qcm_cached_numeric, qcm_skin_cached_numeric
// Original f586 LOD0 ordinary-classification lighting producers.
// PS SHA256 f586a61011d8aaf14f882caaf8cf9cec6dbd96d5080f800984cc209e3a4e70cc.
// Line ranges refer to the complete original text SHA256
// 7510f68685cb6c42aa7777bbd515712c050cf6f99fb2d54f856e419a61f60cb2.
// No resource, SamplerState, stage, uniform, frame default or storage operation.
// Payloads are usable ONLY when issues==0; failed payloads are uncomputed
// transport fields, never substitute black/neutral material or scene inputs.
// Original inactive light/ambient gates are distinct successful branches.
// Aux albedo is valid only when write_albedo=true, even with issues==0.
//
// The caller must establish the exact GameIdentity/PS/layout first140 stride204
// and intact one-layer material contract; this library does not identify assets.
// The original material constructor retains its one-layer bit22-clear,
// side14/16/24 and inactive13/15/17/18 domain. Other same-own callers establish
// their independent material gates; ambient/main preserve extraDiffuse>0 below.
// Native local samples/UV/normal mapping are caller responsibilities. T means
// Burley back diffuse, not alpha or Beer transmission to a behind-scene image.
// Mapped N retains its original length until the specular-only normalization.
// Normal derivatives, roughness filter, raw camera/SH/entity/probe/visibility,
// descriptor/heap copies, typed UNORM/R11 storage and scheduling are caller-owned.
//
// Fixed angular5/.7489 kernels use the exact f586-matched cached word profile.
// Variable frame h uses its separately prepared qcm_skin_cached_numeric API.
// Their proof is compiler-backed SM120 inference, not original GPU measurement.
// Original preceding and following F32 expressions/intrinsics still retain
// backend fusion/FTZ/approximation boundaries; no generic GGX/pow replacement.
// Qualified domain: supplied operands and evaluated float stages are finite;
// normalized sources have positive finite squared length; original signed bit
// reciprocal subtraction cannot overflow; h is finite in[0,1]. Other branches
// and out-of-domain data are observable unsupported input, not repaired values.

static const uint qcm_skin_lighting_issue_nonfinite = 1u;
static const uint qcm_skin_lighting_issue_missing_input = 2u;
static const uint qcm_skin_lighting_issue_material_branch = 4u;
static const uint qcm_skin_lighting_issue_classification = 8u;
static const uint qcm_skin_lighting_issue_normalization = 16u;
static const uint qcm_skin_lighting_issue_integer_domain = 32u;
static const uint qcm_skin_lighting_issue_numeric_domain = 64u;
static const uint qcm_skin_lighting_issue_range = 128u;
static const uint qcm_skin_lighting_issue_control = 256u;

struct qcm_SkinLightScalar { uint issues; float value; };struct qcm_SkinLightRGB { uint issues; float3 value; };struct qcm_SkinLightUV { uint issues; float2 value; };struct qcm_SkinLightResponse { uint issues; float3 diffuse; float3 specular; };struct qcm_SkinLightEnergy { uint issues; float3 specular; float remainder; };struct qcm_SkinLightAmbient {
    uint issues; bool light_active; float3 diffuse; float3 specular; float multiscatter;
};struct qcm_SkinLightMain {
    uint issues; bool light_active; float3 diffuse; float3 specular;
};struct qcm_SkinLightMaterial {
    uint issues; uint4 raw_r8; uint runtime_flags;
    float3 diffuse; float3 f0; float3 normal;
    float occlusion; float coverage; float roughness_filtered; float smoothness_second;
    float3 back_transmission; float3 emission;
    float aux_diffuse; float extra_diffuse; float film_amount; float h_amount;
    float h_material; float3 h_rgb;
};struct qcm_SkinLightEntityResponse {
    uint issues; float3 front_correction; float3 front_add; float3 other;
};struct qcm_SkinLightAmbientInputs {
    bool provided; float3 front_irradiance; float3 back_irradiance;
    float3 reflection_radiance; qcm_SkinLightEntityResponse entity;
    bool t31_sample_provided; float4 t31_rgba;
};
qcm_SkinLightAmbientInputs qcm_SkinLightAmbientInputs_make(bool provided, float3 front_irradiance, float3 back_irradiance, float3 reflection_radiance, qcm_SkinLightEntityResponse entity, bool t31_sample_provided, float4 t31_rgba) { qcm_SkinLightAmbientInputs result_struct = {provided, front_irradiance, back_irradiance, reflection_radiance, entity, t31_sample_provided, t31_rgba}; return result_struct; }struct qcm_SkinLightMainInputs {
    bool provided; float3 direction; float control_w;
    float3 radiance_rgb; float exposure;
    float width_normalization; float cap_threshold;
    int smoothness_mode; float smoothness_multiplier;
    bool visibility_provided; float3 visibility_rgb;
    bool self_visibility_provided; float self_visibility; int scene724_x;
    bool t31_sample_provided; float4 t31_rgba;
};struct qcm_SkinLightAux {
    uint issues; bool enabled; bool mark_blocks; bool write_albedo;
    uint sss_flag; float3 screen_mfp; float3 encoded_mfp;
    float4 albedo_write; float4 aux_write;
};struct qcm_SkinLightMRT {
    uint issues; bool deferred; float4 target0; float4 target1;
};struct qcm_SkinLightView {
    uint issues; float3 away; float nv_raw; float nv; float3 reflection;
};bool qcm_skin_lighting_supported(uint issues) { return issues == 0u; }
bool qcm_skin_lighting_finite(float x) {
    return (asuint(x) & 0x7f800000u) != 0x7f800000u;
}
bool qcm_skin_lighting_finite3(float3 x) {
    return qcm_skin_lighting_finite(x.x) && qcm_skin_lighting_finite(x.y) && qcm_skin_lighting_finite(x.z);
}
bool qcm_skin_lighting_finite4(float4 x) {
    return qcm_skin_lighting_finite3(x.xyz) && qcm_skin_lighting_finite(x.w);
}
float qcm_skin_lighting_sat(float x) { return clamp(x, 0.0, 1.0); }

// PS7820/11780/12299: source sub nsw int. Its lower input bound is exact;
// unsigned transport performs only the already-qualified original signed sum.
qcm_SkinLightScalar qcm_skin_lighting_rcp_bits(float x) {
    qcm_SkinLightScalar result = (qcm_SkinLightScalar)0;
    if (!qcm_skin_lighting_finite(x)) { result.issues = qcm_skin_lighting_issue_nonfinite; return result; }
    int word = asint(x);
    if (word < -17624637) { result.issues = qcm_skin_lighting_issue_integer_domain; return result; }
    result.value = asfloat(2129859010u - asuint(x));
    if (!qcm_skin_lighting_finite(result.value)) { result.issues = qcm_skin_lighting_issue_numeric_domain; }
    return result;
}

// PS11420–11424/11927–11938. Signed arithmetic shift, original bit approximation.
// Shifted signed32+532487669 always fits signed32. No mathematical sqrt substitute.
qcm_SkinLightScalar qcm_skin_lighting_sqrt_bits(float x) {
    qcm_SkinLightScalar result = (qcm_SkinLightScalar)0;
    if (!qcm_skin_lighting_finite(x)) { result.issues = qcm_skin_lighting_issue_nonfinite; return result; }
    int word = (asint(x) >> 1u) + 532487669;
    result.value = asfloat(word);
    if (!qcm_skin_lighting_finite(result.value)) { result.issues = qcm_skin_lighting_issue_numeric_domain; }
    return result;
}

// Source normalization uses DXIL Rsqrt(dot), not a made-up epsilon or identity axis.
qcm_SkinLightRGB qcm_skin_lighting_normalize(float3 x) {
    qcm_SkinLightRGB result = (qcm_SkinLightRGB)0;
    precise float length2 = dot(x, x);
    if (!qcm_skin_lighting_finite3(x) || !qcm_skin_lighting_finite(length2)) {
        result.issues = qcm_skin_lighting_issue_nonfinite; return result;
    }
    if (length2 <= 0.0) { result.issues = qcm_skin_lighting_issue_normalization; return result; }
    precise float inverse = rsqrt(length2);
    result.value = inverse * x;
    if (!qcm_skin_lighting_finite3(result.value)) { result.issues = qcm_skin_lighting_issue_normalization; }
    return result;
}

// PS4629,4744–4745. Distinct second-lobe lane; caller keeps the ordinary .8 lane
// and its geometric roughness filter separate. No alias to ordinary smoothness.
qcm_SkinLightScalar qcm_skin_lighting_second_smoothness(float local_g) {
    qcm_SkinLightScalar result = (qcm_SkinLightScalar)0;
    if (!qcm_skin_lighting_finite(local_g)) { result.issues = qcm_skin_lighting_issue_nonfinite; return result; }
    precise float g = qcm_skin_lighting_sat(local_g);
    result.value = qcm_skin_lighting_sat(g * asfloat(0x3fbae148u));
    return result;
}

// PS6882–6884,7584–7625. Caller supplies coarse derivatives of the normalized
// frontFace-signed raw geometric N, NEVER derivatives of mapped material N.
// signed_geo is that original normalized endpoint; no scene scale is assumed.
qcm_SkinLightScalar qcm_skin_lighting_filtered_roughness(bool provided, float ordinary_smoothness, float3 signed_geo, float3 derivative_x, float3 derivative_y, float camera9_z) {
    qcm_SkinLightScalar result = (qcm_SkinLightScalar)0;
    if (!provided) { result.issues = qcm_skin_lighting_issue_missing_input; return result; }
    if (!qcm_skin_lighting_finite(ordinary_smoothness) || !qcm_skin_lighting_finite3(signed_geo) ||
        !qcm_skin_lighting_finite3(derivative_x) || !qcm_skin_lighting_finite3(derivative_y) ||
        !qcm_skin_lighting_finite(camera9_z)) {
        result.issues = qcm_skin_lighting_issue_nonfinite; return result;
    }
    precise float derivative_scale = camera9_z * asfloat(0x3eb504f3u);
    precise float3 derivative_sum = abs(derivative_y) + abs(derivative_x);
    precise float3 offset = derivative_sum * derivative_scale;
    qcm_SkinLightRGB perturbed = qcm_skin_lighting_normalize(offset + signed_geo);
    result.issues = perturbed.issues;
    if (!qcm_skin_lighting_finite(derivative_scale) || !qcm_skin_lighting_finite3(derivative_sum) ||
        !qcm_skin_lighting_finite3(offset)) { result.issues |= qcm_skin_lighting_issue_numeric_domain; }
    if (result.issues != 0u) { return result; }
    precise float c = dot(perturbed.value, signed_geo) - 1.0;
    precise float r = max(1.0 - ordinary_smoothness, asfloat(0x3cf5c28fu));
    precise float r2 = r * r;
    precise float r4 = r2 * r2;
    precise float correction = c * asfloat(0x3c5e5bd8u);
    precise float difference = r4 - correction;
    if (!qcm_skin_lighting_finite(c) || !qcm_skin_lighting_finite(r) ||
        !qcm_skin_lighting_finite(r2) || !qcm_skin_lighting_finite(r4) ||
        !qcm_skin_lighting_finite(correction) || !qcm_skin_lighting_finite(difference)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain; return result;
    }
    precise float w = max(difference, 0.0);
    if (w <= 0.0) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
    precise float exponent = log2(w) * 0.25;
    result.value = exp2(exponent);
    if (!qcm_skin_lighting_finite(exponent) || !qcm_skin_lighting_finite(result.value) || result.value <= 0.0) {
        result.issues = qcm_skin_lighting_issue_numeric_domain;
    }
    return result;
}

// Qualify prepared original local attributes, not a material identity matcher.
// raw_r8 is resource8 offset40; flags is resource85.x first140, NEVER r85.y.
// Only this intact single-layer side14/16/24, inactive13/15/17/18 contract is ported.
// Runtime overlays changing inactive aux/film/h/sheen or gMaterial are unsupported.
// Values are original prepared %5109.., %5681.., %5685.., %6417; no samples invented.
qcm_SkinLightMaterial qcm_skin_lighting_material(bool provided, uint4 raw_r8, uint runtime_flags, uint layer_flags, uint layers, float3 cd, float3 f0, float3 normal, float occlusion, float coverage, float roughness_filtered, float smoothness_second, float3 transmission, float3 emission, float aux_diffuse, float extra_diffuse, float film_amount, float h_amount, float h_material, float3 h_rgb) {
    qcm_SkinLightMaterial result = (qcm_SkinLightMaterial)0;
    if (!provided) { result.issues = qcm_skin_lighting_issue_missing_input; return result; }
    // PS7887–7889: original%3891 bit0 selects classified blue-channel/F0/lighting
    // formulas. An explicit ordinary flag is required before this bounded port.
    if ((runtime_flags & 1u) != 0u) { result.issues = qcm_skin_lighting_issue_classification; return result; }
    if (layers != 1u || (raw_r8.y & 0x400000u) != 0u || (raw_r8.x & 0x20000u) != 0u ||
        (layer_flags & 0x01014000u) != 0x01014000u || (layer_flags & 0x0006a000u) != 0u) {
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
        h_amount != 0.0 || h_material != 0.0) {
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

// PS8502–8506. Nv is original saturated dot(N,V), roughness is %6417.
qcm_SkinLightUV qcm_skin_lighting_view_lut_uv(float nv, float roughness) {
    qcm_SkinLightUV result = (qcm_SkinLightUV)0;
    if (!qcm_skin_lighting_finite(nv) || !qcm_skin_lighting_finite(roughness)) {
        result.issues = qcm_skin_lighting_issue_nonfinite; return result;
    }
    if (nv < 0.0 || nv > 1.0) { result.issues = qcm_skin_lighting_issue_range; return result; }
    result.value = float2(nv * 0.984375 + 0.0078125, (1.0 - roughness) * 0.984375 + 0.0078125);
    if (!qcm_skin_lighting_finite(result.value.x) || !qcm_skin_lighting_finite(result.value.y)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain;
    }
    return result;
}

// PS11973–11977. Preserve signed rawNL; native s3 clamp addresses out-of-range UV.
qcm_SkinLightUV qcm_skin_lighting_main_lut_uv(float raw_nl, float light_smoothness) {
    qcm_SkinLightUV result = (qcm_SkinLightUV)0;
    if (!qcm_skin_lighting_finite(raw_nl) || !qcm_skin_lighting_finite(light_smoothness)) {
        result.issues = qcm_skin_lighting_issue_nonfinite; return result;
    }
    result.value = float2(raw_nl * 0.984375 + 0.0078125, light_smoothness * 0.984375 + 0.0078125);
    if (!qcm_skin_lighting_finite(result.value.x) || !qcm_skin_lighting_finite(result.value.y)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain;
    }
    return result;
}

// PS8507–8515/11978–12019, actual filmAmount0. Input is native t31 RGBA16F
// sampled LOD0 with native s3 at the caller's exact UV. Read B/A, not R/G.
qcm_SkinLightEnergy qcm_skin_lighting_energy(bool provided, float4 sample_rgba, float3 f0) {
    qcm_SkinLightEnergy result = (qcm_SkinLightEnergy)0;
    if (!provided) { result.issues = qcm_skin_lighting_issue_missing_input; return result; }
    if (!qcm_skin_lighting_finite4(sample_rgba) || !qcm_skin_lighting_finite3(f0)) {
        result.issues = qcm_skin_lighting_issue_nonfinite; return result;
    }
    result.specular = sample_rgba.z * f0 + ((float3)(sample_rgba.w));
    result.remainder = 1.0 - max(result.specular.x, max(result.specular.y, result.specular.z));
    if (!qcm_skin_lighting_finite3(result.specular) || !qcm_skin_lighting_finite(result.remainder)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain;
    }
    return result;
}

// PS11418–11451. Ambient's material diffuse is separate from the main light.
qcm_SkinLightScalar qcm_skin_lighting_ambient_cd(float nv, float r, float aux) {
    qcm_SkinLightScalar result = (qcm_SkinLightScalar)0;
    if (!qcm_skin_lighting_finite(nv) || !qcm_skin_lighting_finite(r) || !qcm_skin_lighting_finite(aux)) {
        result.issues = qcm_skin_lighting_issue_nonfinite; return result;
    }
    if (nv < 0.0 || nv > 1.0) { result.issues = qcm_skin_lighting_issue_range; return result; }
    precise float t = nv * 0.5 + 0.5;
    qcm_SkinLightScalar root = qcm_skin_lighting_sqrt_bits(t);
    result.issues = root.issues;
    if (result.issues != 0u) { return result; }
    precise float r2 = r * r;
    precise float a = 1.25 - r * asfloat(0x3fcccccdu);
    precise float b = asfloat(0x3f0ccccdu) - r * asfloat(0x3e4ccccdu);
    precise float shape = max(b, a);
    precise float four_r2 = r2 * 4.0;
    precise float u0 = (min(four_r2, 1.0) + root.value) * shape;
    precise float u1 = u0 / (root.value + asfloat(0x3ccccccdu));
    precise float u = u1 * t;
    if (!qcm_skin_lighting_finite(r2) || !qcm_skin_lighting_finite(a) || !qcm_skin_lighting_finite(b) ||
        !qcm_skin_lighting_finite(four_r2) || !qcm_skin_lighting_finite(u0) ||
        !qcm_skin_lighting_finite(u1) || !qcm_skin_lighting_finite(u)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain; return result;
    }
    precise float fraction = asfloat(qcm_cached_power5_word(asuint(1.0 - nv)));
    precise float base = (1.0 - fraction) * asfloat(0x3f866666u);
    precise float delta = (u - base) * r;
    precise float tail = r2 * asfloat(0x3ec28f5cu);
    precise float cd = (base + tail) + delta;
    result.value = (1.0 - cd) * aux + cd;
    if (!qcm_skin_lighting_finite(result.value)) { result.issues = qcm_skin_lighting_issue_numeric_domain; }
    return result;
}

// PS11372–11386: source derivative lerp before the independently rounded cached
// Fresnel coefficient/bias FFMA. No h clamp; callers may supply a native-prepared
// h instead. These preceding F32 operations retain the declared backend boundary.
qcm_SkinLightScalar qcm_skin_lighting_frame_h(bool provided, float derivative_x, float derivative_y, float entity_e12, float scene7_y, float scene7_z) {
    qcm_SkinLightScalar result = (qcm_SkinLightScalar)0;
    if (!provided) { result.issues = qcm_skin_lighting_issue_missing_input; return result; }
    if (!qcm_skin_lighting_finite(derivative_x) || !qcm_skin_lighting_finite(derivative_y) ||
        !qcm_skin_lighting_finite(entity_e12) || !qcm_skin_lighting_finite(scene7_y) || !qcm_skin_lighting_finite(scene7_z)) {
        result.issues = qcm_skin_lighting_issue_nonfinite; return result;
    }
    precise float d2 = derivative_y * derivative_y + derivative_x * derivative_x;
    if (!qcm_skin_lighting_finite(d2)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
    precise float mix_factor = qcm_skin_lighting_sat(max(sqrt(d2), entity_e12));
    precise float difference = scene7_z - scene7_y;
    result.value = difference * mix_factor + scene7_y;
    if (!qcm_skin_lighting_finite(result.value)) { result.issues = qcm_skin_lighting_issue_numeric_domain; }
    else if (result.value < 0.0 || result.value > 1.0) { result.issues = qcm_skin_lighting_issue_range; }
    return result;
}

// PS11359–11417,11465–11490. Explicit prepared semantic endpoints retain native
// t11/entity position/axis response: k8=%9786,k16=%9787, entityColor=%9808..10,
// entity48=%9906..08. No source record, distance, frame coefficient or gain defaults.
// frame_h is the exact %9824 input, not material%2584 or a fixed3.4 assumption.
qcm_SkinLightEntityResponse qcm_skin_lighting_entity_response(bool provided, float3 cd, float nv, float3 front_irradiance, float3 emission, float k8, float k16, float3 entity_color, float3 entity48, float scene7_x, qcm_SkinLightScalar frame_h) {
    qcm_SkinLightEntityResponse result = (qcm_SkinLightEntityResponse)0;
    result.issues = frame_h.issues;
    if (!provided) { result.issues |= qcm_skin_lighting_issue_missing_input; return result; }
    if (!qcm_skin_lighting_finite3(cd) || !qcm_skin_lighting_finite(nv) ||
        !qcm_skin_lighting_finite3(front_irradiance) || !qcm_skin_lighting_finite3(emission) ||
        !qcm_skin_lighting_finite(k8) || !qcm_skin_lighting_finite(k16) ||
        !qcm_skin_lighting_finite3(entity_color) || !qcm_skin_lighting_finite3(entity48) ||
        !qcm_skin_lighting_finite(scene7_x)) {
        result.issues |= qcm_skin_lighting_issue_nonfinite; return result;
    }
    if (result.issues != 0u) { return result; }
    if (nv < 0.0 || nv > 1.0) { result.issues = qcm_skin_lighting_issue_range; return result; }
    qcm_SkinCachedNumericResult frame = qcm_skin_cached_fresnel_word(asuint(1.0 - nv), asuint(frame_h.value));
    if (frame.issues != 0u) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
    precise float frame_value = asfloat(frame.value_word);
    precise float3 blend = scene7_x * (((float3)(1.0)) - front_irradiance) + front_irradiance;
    precise float scaled = k8 * frame_value;
    result.other = ((scaled * entity_color) * blend) + emission;
    precise float3 front_base = (k16 + 1.0) * entity48;
    result.front_correction = scene7_x * (((float3)(1.0)) - front_base) + front_base;
    result.front_add = (scene7_x * k16) * entity48;
    if (!qcm_skin_lighting_finite3(result.other) || !qcm_skin_lighting_finite3(result.front_correction) ||
        !qcm_skin_lighting_finite3(result.front_add)) { result.issues = qcm_skin_lighting_issue_numeric_domain; }
    return result;
}

// PS8491–8555,11491–11665. Only actual bit22-clear allocation. No extra roughness
// suppression/Beer power. native R/Ifront/Iback and entity terms are explicit.
qcm_SkinLightAmbient qcm_skin_lighting_ambient(qcm_SkinLightMaterial material, float nv, qcm_SkinLightAmbientInputs input) {
    qcm_SkinLightAmbient result = (qcm_SkinLightAmbient)0;
    result.issues = material.issues;
    if (result.issues != 0u) { return result; }
    if ((material.raw_r8.z & 0x100000u) != 0u) {
        result.specular = material.coverage * material.emission;
        if (!qcm_skin_lighting_finite3(result.specular)) { result.issues = qcm_skin_lighting_issue_numeric_domain; }
        return result; //original ambient skip: D0/m0, not a missing-input fallback
    }
    if (!input.provided) { result.issues = qcm_skin_lighting_issue_missing_input; return result; }
    result.issues = input.entity.issues;
    if (!qcm_skin_lighting_finite3(input.front_irradiance) || !qcm_skin_lighting_finite3(input.back_irradiance) ||
        !qcm_skin_lighting_finite3(input.reflection_radiance)) { result.issues |= qcm_skin_lighting_issue_nonfinite; }
    if (result.issues != 0u) { return result; }
    qcm_SkinLightEnergy energy = qcm_skin_lighting_energy(input.t31_sample_provided, input.t31_rgba, material.f0);
    qcm_SkinLightScalar cd = qcm_skin_lighting_ambient_cd(nv, material.roughness_filtered, material.aux_diffuse);
    result.issues = energy.issues | cd.issues;
    // F11452..11464: original %5127>0 branch and phi %9899 (otherwise +0).
    // Original NV is saturated %6658. No positive branch operand is sampled or
    // synthesized here; extra_diffuse is the caller's original material carry.
    if (!qcm_skin_lighting_finite(material.extra_diffuse)) {
        result.issues |= qcm_skin_lighting_issue_nonfinite; return result;
    }
    precise float v9899 = 0.0;
    if (material.extra_diffuse > 0.0) {
        precise float v9893 = nv * asfloat(0x3f630ea2u);
        if (!qcm_skin_lighting_finite(v9893)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v9894 = v9893 + asfloat(0x3d090258u);
        if (!qcm_skin_lighting_finite(v9894)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v9895 = v9894 * nv;
        if (!qcm_skin_lighting_finite(v9895)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v9896 = v9895 + asfloat(0x3c98a28eu);
        if (!qcm_skin_lighting_finite(v9896)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v9897 = v9896 * material.extra_diffuse;
        if (!qcm_skin_lighting_finite(v9897)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        v9899 = v9897;
    }
    precise float ba_sum = input.t31_rgba.z + input.t31_rgba.w;
    if (!qcm_skin_lighting_finite(ba_sum) || ba_sum == 0.0) { result.issues |= qcm_skin_lighting_issue_numeric_domain; }
    if (result.issues != 0u) { return result; }
    result.multiscatter = 1.0 / ba_sum - 1.0;
    qcm_SkinCachedNumericResult h_kernel = qcm_skin_cached_fresnel_word(asuint(1.0 - nv), asuint(material.h_material));
    if (h_kernel.issues != 0u) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
    precise float h = asfloat(h_kernel.value_word) * material.h_amount;
    precise float remain = 1.0 - h;
    precise float ee = remain * energy.remainder;
    precise float3 interpolation = (input.front_irradiance - input.reflection_radiance) * material.h_material + input.reflection_radiance;
    precise float3 c_spec = (interpolation * material.h_rgb) * h;
    // F11518..11523: extra is added AFTER Cd times each entity correction.
    precise float3 c_front = ((float3)(v9899)) + cd.value * input.entity.front_correction;
    precise float3 front = ((c_front * input.front_irradiance) * ee) + input.entity.front_add;
    precise float3 front_d = front * material.coverage;
    precise float3 back_base = ((material.back_transmission * ee - ((float3)(1.0))) * material.coverage) + ((float3)(1.0));
    precise float3 env = ((input.reflection_radiance * energy.specular) * remain) + c_spec;
    precise float3 compensated = env * (result.multiscatter * material.f0 + ((float3)(1.0)));
    result.specular = (input.entity.other + compensated) * material.coverage;
    precise float back_coverage = 1.0 * material.coverage; //actual bit22-clear %10057
    precise float3 back_d = (back_base * input.back_irradiance) * back_coverage;
    result.diffuse = back_d + front_d;
    result.specular = ((float3)(0.0)) + result.specular; //actual %10068+%10025
    result.light_active = true;
    if (!qcm_skin_lighting_finite3(result.diffuse) || !qcm_skin_lighting_finite3(result.specular) ||
        !qcm_skin_lighting_finite(result.multiscatter)) { result.issues = qcm_skin_lighting_issue_numeric_domain; }
    return result;
}

// PS1024–1031,7890–7899. Native reconstructed camera-relative position is
// normalized once. Mapped N remains raw; only the later specular step normalizes N.
// A display/model-normalized position is not interchangeable with this input.
qcm_SkinLightView qcm_skin_lighting_view(bool provided, qcm_SkinLightMaterial material, float3 reconstructed_position) {
    qcm_SkinLightView result = (qcm_SkinLightView)0;
    result.issues = material.issues;
    if (!provided) { result.issues |= qcm_skin_lighting_issue_missing_input; return result; }
    if (result.issues != 0u) { return result; }
    qcm_SkinLightRGB away = qcm_skin_lighting_normalize(reconstructed_position);
    result.issues = away.issues;
    if (result.issues != 0u) { return result; }
    result.away = away.value;
    result.nv_raw = dot(material.normal, -away.value);
    precise float projection = dot(away.value, material.normal);
    if (!qcm_skin_lighting_finite(result.nv_raw) || !qcm_skin_lighting_finite(projection)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain; return result;
    }
    result.nv = qcm_skin_lighting_sat(result.nv_raw);
    result.reflection = away.value - (2.0 * projection) * material.normal;
    if (!qcm_skin_lighting_finite3(result.reflection)) { result.issues = qcm_skin_lighting_issue_numeric_domain; }
    return result;
}

// PS11789–11831. Raw signed nl is intentional. Fixed5 kernels consume exact
// words; saturation exists inside those native kernels, not on their inputs.
qcm_SkinLightScalar qcm_skin_lighting_direct_cd(float smoothness, float abs_nv_raw, float abs_nh, float vh, float raw_nl, float aux) {
    qcm_SkinLightScalar result = (qcm_SkinLightScalar)0;
    if (!qcm_skin_lighting_finite(smoothness) || !qcm_skin_lighting_finite(abs_nv_raw) ||
        !qcm_skin_lighting_finite(abs_nh) || !qcm_skin_lighting_finite(vh) ||
        !qcm_skin_lighting_finite(raw_nl) || !qcm_skin_lighting_finite(aux)) {
        result.issues = qcm_skin_lighting_issue_nonfinite; return result;
    }
    if (abs_nv_raw < 0.0 || abs_nh < 0.0) { result.issues = qcm_skin_lighting_issue_range; return result; }
    precise float r = 1.0 - smoothness;
    precise float r2 = r * r;
    precise float a = 1.25 - r * asfloat(0x3fcccccdu);
    precise float b = asfloat(0x3f0ccccdu) - r * asfloat(0x3e4ccccdu);
    precise float shape = max(b, a);
    precise float four_r2 = r2 * 4.0;
    precise float u0 = (min(four_r2, 1.0) + abs_nh) * shape;
    precise float denominator = abs_nh + asfloat(0x3ccccccdu);
    precise float u1 = u0 / denominator;
    precise float vh2 = vh * vh;
    precise float u = vh2 * u1;
    precise float input_nl = 1.0 - raw_nl;
    precise float input_nv = asfloat(0x3f7fff58u) - abs_nv_raw;
    if (!qcm_skin_lighting_finite(r) || !qcm_skin_lighting_finite(r2) ||
        !qcm_skin_lighting_finite(a) || !qcm_skin_lighting_finite(b) ||
        !qcm_skin_lighting_finite(four_r2) || !qcm_skin_lighting_finite(u0) ||
        !qcm_skin_lighting_finite(denominator) || !qcm_skin_lighting_finite(u1) ||
        !qcm_skin_lighting_finite(vh2) || !qcm_skin_lighting_finite(u) ||
        !qcm_skin_lighting_finite(input_nl) || !qcm_skin_lighting_finite(input_nv)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain; return result;
    }
    precise float f_nl = asfloat(qcm_cached_power5_word(asuint(input_nl)));
    precise float f_nv = asfloat(qcm_cached_power5_word(asuint(input_nv)));
    precise float base0 = (1.0 - f_nl) * asfloat(0x3f866666u);
    precise float base = base0 * (1.0 - f_nv);
    precise float delta = (u - base) * r;
    precise float tail = r2 * asfloat(0x3ec28f5cu);
    precise float cd = (base + tail) + delta;
    result.value = (1.0 - cd) * aux + cd;
    if (!qcm_skin_lighting_finite(result.value)) { result.issues = qcm_skin_lighting_issue_numeric_domain; }
    return result;
}

// PS11913–11942,12269–12362. Called twice with the separate native G1/G2 lanes.
// The original signed-bit sqrt/rcp and unsaturated .7489 word response remain.
// Alternate is ONLY the original selfVisibility!=1 && scene724.x!=0 selection.
qcm_SkinLightScalar qcm_skin_lighting_lobe(float smoothness, float nh2, float nv, float nl_abs, float width_normalization, bool alternate, float self_visibility) {
    qcm_SkinLightScalar result = (qcm_SkinLightScalar)0;
    if (!qcm_skin_lighting_finite(smoothness) || !qcm_skin_lighting_finite(nh2) ||
        !qcm_skin_lighting_finite(nv) || !qcm_skin_lighting_finite(nl_abs) ||
        !qcm_skin_lighting_finite(width_normalization) || !qcm_skin_lighting_finite(self_visibility)) {
        result.issues = qcm_skin_lighting_issue_nonfinite; return result;
    }
    if (nh2 < 0.0 || nv < 0.0 || nv > 1.0 || nl_abs < 0.0) {
        result.issues = qcm_skin_lighting_issue_range; return result;
    }
    precise float a = max(1.0 - smoothness, asfloat(0x3cf5c28fu));
    precise float a2 = a * a;
    precise float a4 = a2 * a2;
    precise float denominator = a4 * nh2 + (1.0 - nh2);
    precise float nv2 = nv * nv;
    precise float nl2 = nl_abs * nl_abs;
    precise float root_input0 = nv2 * (1.0 - a4) + a4;
    precise float root_input1 = nl2 * (1.0 - a4) + a4;
    if (!qcm_skin_lighting_finite(a) || !qcm_skin_lighting_finite(a2) ||
        !qcm_skin_lighting_finite(a4) || !qcm_skin_lighting_finite(denominator) ||
        !qcm_skin_lighting_finite(nl2) || !qcm_skin_lighting_finite(root_input0) ||
        !qcm_skin_lighting_finite(root_input1)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain; return result;
    }
    qcm_SkinLightScalar root0 = qcm_skin_lighting_sqrt_bits(root_input0);
    qcm_SkinLightScalar root1 = qcm_skin_lighting_sqrt_bits(root_input1);
    result.issues = root0.issues | root1.issues;
    if (result.issues != 0u) { return result; }
    precise float mask0 = root0.value * nl_abs;
    precise float mask1 = root1.value * nv;
    precise float mask = mask0 + mask1;
    precise float denominator2 = denominator * denominator;
    precise float mask2 = mask * 2.0;
    if (!qcm_skin_lighting_finite(mask0) || !qcm_skin_lighting_finite(mask1) ||
        !qcm_skin_lighting_finite(mask) || !qcm_skin_lighting_finite(denominator2) ||
        !qcm_skin_lighting_finite(mask2)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain; return result;
    }
    float base = (float)0;
    if (!alternate) {
        precise float base_denominator = mask2 * denominator2;
        if (!qcm_skin_lighting_finite(base_denominator)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        base = (1.0 / max(base_denominator, asfloat(0x00800000u))) * a4;
    } else {
        if (denominator2 == 0.0) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float scaled = a4 * self_visibility;
        precise float inverse_denom = 1.0 / denominator2;
        precise float weighted = scaled * inverse_denom;
        precise float inverse_mask = 1.0 / max(mask2, asfloat(0x33ff8cf1u));
        if (!qcm_skin_lighting_finite(scaled) || !qcm_skin_lighting_finite(inverse_denom) ||
            !qcm_skin_lighting_finite(weighted) || !qcm_skin_lighting_finite(inverse_mask)) {
            result.issues = qcm_skin_lighting_issue_numeric_domain; return result;
        }
        base = weighted * inverse_mask;
    }
    precise float p = asfloat(qcm_cached_power07489_word(asuint(a4)));
    precise float width = width_normalization * asfloat(0x3ec074ebu);
    precise float total = p + width;
    if (!qcm_skin_lighting_finite(base) || !qcm_skin_lighting_finite(p) ||
        !qcm_skin_lighting_finite(width) || !qcm_skin_lighting_finite(total)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain; return result;
    }
    qcm_SkinLightScalar reciprocal = qcm_skin_lighting_rcp_bits(total);
    result.issues = reciprocal.issues;
    if (result.issues != 0u) { return result; }
    precise float factor = reciprocal.value * p;
    result.value = factor * base;
    if (!qcm_skin_lighting_finite(factor) || !qcm_skin_lighting_finite(result.value)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain;
    }
    return result;
}

// PS11666–12438. Ordinary native main directional light, actual single layer.
// The visibility input is a prepared native endpoint, not an assumed shadow1.
// Negative control_w explicitly selects the original constant visibility branch.
// Native SamplerState call is caller-owned; t31 UV is main_lut_uv(rawNL,G1).
// view must be from qcm_skin_lighting_view or the same native prepared endpoint.
qcm_SkinLightMain qcm_skin_lighting_main(qcm_SkinLightMaterial material, qcm_SkinLightView view, qcm_SkinLightAmbient ambient, qcm_SkinLightMainInputs input) {
    qcm_SkinLightMain result = (qcm_SkinLightMain)0;
    result.issues = material.issues;
    if (result.issues != 0u) { return result; }
    if (!input.provided) { result.issues = qcm_skin_lighting_issue_missing_input; return result; }
    if (!qcm_skin_lighting_finite(input.control_w)) { result.issues = qcm_skin_lighting_issue_nonfinite; return result; }
    if (input.control_w < -1.0 || (material.raw_r8.y & 0x40000u) != 0u) { return result; }
    float3 visibility = (float3)0;
    if (input.control_w < 0.0) { visibility = ((float3)(1.0)); }
    else {
        if (!input.visibility_provided) { result.issues = qcm_skin_lighting_issue_missing_input; return result; }
        if (!qcm_skin_lighting_finite3(input.visibility_rgb)) { result.issues = qcm_skin_lighting_issue_nonfinite; return result; }
        visibility = input.visibility_rgb;
    }
    if (min(visibility.x, min(visibility.y, visibility.z)) < asfloat(0x38800000u)) { return result; }
    result.issues = view.issues | ambient.issues;
    if (!input.self_visibility_provided) { result.issues |= qcm_skin_lighting_issue_missing_input; }
    if (!qcm_skin_lighting_finite3(input.direction) || !qcm_skin_lighting_finite3(input.radiance_rgb) ||
        !qcm_skin_lighting_finite(input.exposure) || !qcm_skin_lighting_finite(input.width_normalization) ||
        !qcm_skin_lighting_finite(input.cap_threshold) || !qcm_skin_lighting_finite(input.self_visibility) ||
        !qcm_skin_lighting_finite(ambient.multiscatter) ||
        (input.smoothness_mode != 2 && !qcm_skin_lighting_finite(input.smoothness_multiplier))) {
        result.issues |= qcm_skin_lighting_issue_nonfinite;
    }
    if (result.issues != 0u) { return result; }
    precise float multiplier = select(input.smoothness_mode == 2, 1.0, input.smoothness_multiplier);
    precise float g1 = multiplier * (1.0 - material.roughness_filtered);
    precise float g2 = multiplier * material.smoothness_second;
    precise float3 h_source = input.direction - view.away;
    qcm_SkinLightRGB light_half = qcm_skin_lighting_normalize(h_source);
    result.issues = light_half.issues;
    if (result.issues != 0u) { return result; }
    precise float vh = dot(-view.away, light_half.value);
    precise float raw_nl = dot(input.direction, material.normal);
    if (!qcm_skin_lighting_finite(g1) || !qcm_skin_lighting_finite(g2) ||
        !qcm_skin_lighting_finite(vh) || !qcm_skin_lighting_finite(raw_nl)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain; return result;
    }
    precise float nl = qcm_skin_lighting_sat(raw_nl);
    precise float back_nl = qcm_skin_lighting_sat(-raw_nl);
    qcm_SkinLightScalar micro_rcp = qcm_skin_lighting_rcp_bits(1.0 - material.occlusion);
    result.issues = micro_rcp.issues;
    if (result.issues != 0u) { return result; }
    precise float micro_input = (nl * nl) * micro_rcp.value;
    if (!qcm_skin_lighting_finite(micro_input)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
    precise float micro = qcm_skin_lighting_sat(micro_input) * nl;
    qcm_SkinLightScalar cd = qcm_skin_lighting_direct_cd(g1, abs(view.nv_raw), abs(dot(material.normal, light_half.value)),
        vh, raw_nl, material.aux_diffuse);
    result.issues = cd.issues;
    if (result.issues != 0u) { return result; }
    // F11832..11855: positive extra branch uses L + the original reflection,
    // then Rsqrt(dot) and raw mapped N. It is not the earlier L - V half-vector.
    if (!qcm_skin_lighting_finite(material.extra_diffuse)) {
        result.issues = qcm_skin_lighting_issue_nonfinite; return result;
    }
    precise float v10256 = cd.value;
    if (material.extra_diffuse > 0.0) {
        precise float v10239 = input.direction.x + view.reflection.x;
        precise float v10240 = input.direction.y + view.reflection.y;
        precise float v10241 = input.direction.z + view.reflection.z;
        if (!qcm_skin_lighting_finite(v10239) || !qcm_skin_lighting_finite(v10240) ||
            !qcm_skin_lighting_finite(v10241)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10242 = dot(float3(v10239, v10240, v10241), float3(v10239, v10240, v10241));
        if (!qcm_skin_lighting_finite(v10242)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        if (v10242 <= 0.0) { result.issues = qcm_skin_lighting_issue_normalization; return result; }
        precise float v10243 = rsqrt(v10242);
        if (!qcm_skin_lighting_finite(v10243)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10244 = v10243 * v10239;
        precise float v10245 = v10243 * v10240;
        precise float v10246 = v10243 * v10241;
        if (!qcm_skin_lighting_finite(v10244) || !qcm_skin_lighting_finite(v10245) ||
            !qcm_skin_lighting_finite(v10246)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10247 = dot(material.normal, float3(v10244, v10245, v10246));
        if (!qcm_skin_lighting_finite(v10247)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10248 = v10247 * v10247;
        if (!qcm_skin_lighting_finite(v10248)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10249 = v10248 * asfloat(0x3f7ded29u);
        if (!qcm_skin_lighting_finite(v10249)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10250 = 1.0 - v10249;
        if (!qcm_skin_lighting_finite(v10250)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10251 = v10250 * v10250;
        if (!qcm_skin_lighting_finite(v10251) || v10251 == 0.0) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10252 = asfloat(0x3b04b5ddu) / v10251;
        if (!qcm_skin_lighting_finite(v10252)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10253 = v10252 * material.extra_diffuse;
        if (!qcm_skin_lighting_finite(v10253)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10254 = v10253 + cd.value;
        if (!qcm_skin_lighting_finite(v10254)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        v10256 = v10254;
    }
    if (material.film_amount != 0.0) {
        result.issues = qcm_skin_lighting_issue_material_branch; return result;
    }
    precise float representative_projection = dot(input.direction, view.reflection);
    if (!qcm_skin_lighting_finite(representative_projection)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
    float3 representative = (float3)0;
    if (representative_projection > input.cap_threshold) { representative = view.reflection; }
    else {
        // PS11860–11886 computes rsqrt(length2)*transverseCoefficient BEFORE
        // multiplying the cross vector; normalizing it first would regroup F32.
        precise float3 transverse = cross(input.direction, cross(view.reflection, input.direction));
        precise float transverse_length2 = dot(transverse, transverse);
        if (!qcm_skin_lighting_finite3(transverse) || !qcm_skin_lighting_finite(transverse_length2)) {
            result.issues = qcm_skin_lighting_issue_nonfinite; return result;
        }
        if (transverse_length2 <= 0.0) { result.issues = qcm_skin_lighting_issue_normalization; return result; }
        precise float transverse_scale = rsqrt(transverse_length2) * abs(input.control_w);
        precise float3 transverse_part = transverse_scale * transverse;
        precise float3 cap_part = input.cap_threshold * input.direction;
        if (!qcm_skin_lighting_finite(transverse_scale) || !qcm_skin_lighting_finite3(transverse_part) ||
            !qcm_skin_lighting_finite3(cap_part)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        representative = transverse_part + cap_part;
    }
    qcm_SkinLightRGB spec_half = qcm_skin_lighting_normalize(representative - view.away);
    qcm_SkinLightRGB spec_normal = qcm_skin_lighting_normalize(material.normal);
    result.issues = spec_half.issues | spec_normal.issues;
    if (result.issues != 0u) { return result; }
    precise float nh = dot(spec_normal.value, spec_half.value);
    precise float nh2 = nh * nh;
    bool alternate = input.self_visibility != 1.0 && input.scene724_x != 0;
    qcm_SkinLightScalar k1 = qcm_skin_lighting_lobe(g1, nh2, view.nv, abs(raw_nl), input.width_normalization,
        alternate, input.self_visibility);
    qcm_SkinLightScalar k2 = qcm_skin_lighting_lobe(g2, nh2, view.nv, abs(raw_nl), input.width_normalization,
        alternate, input.self_visibility);
    qcm_SkinLightEnergy energy = qcm_skin_lighting_energy(input.t31_sample_provided, input.t31_rgba, material.f0);
    result.issues = k1.issues | k2.issues | energy.issues;
    if (result.issues != 0u) { return result; }
    precise float ks = (k2.value - k1.value) * asfloat(0x3e19999au) + k1.value;
    precise float fresnel = asfloat(qcm_cached_power5_word(asuint(1.0 - abs(vh))));
    precise float3 fs = fresnel * (((float3)(1.0)) - material.f0) + material.f0;
    qcm_SkinCachedNumericResult h_kernel = qcm_skin_cached_fresnel_word(asuint(1.0 - vh), asuint(material.h_material));
    if (h_kernel.issues != 0u) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
    precise float h = asfloat(h_kernel.value_word) * material.h_amount;
    precise float3 extra_s = h * material.h_rgb;
    precise float remain = 1.0 - h;
    // Original actual bit22-clear phi: backEnergy1/backDiffuse1/backSpec0.
    // Keep their source multiplication/addition order, including the known zeros.
    precise float back_weight = 1.0 * back_nl;
    precise float3 back_term = material.back_transmission * back_weight;
    precise float3 back_d = back_term * 1.0;
    precise float3 back_s = back_term * 0.0;
    precise float front_d0 = (energy.remainder * micro) * remain;
    precise float front_d = front_d0 * v10256; // F12213..12215: original Cd plus positive extra phi
    precise float3 response_d = back_d + ((float3)(front_d));
    precise float front_s0 = remain * ks;
    precise float3 front_s1 = front_s0 * fs;
    precise float3 multiscatter = (ambient.multiscatter * material.f0) * front_s1;
    precise float3 front_s2 = multiscatter + front_s1;
    precise float3 front_s = front_s2 + extra_s;
    precise float3 response_s = back_s + front_s * micro;
    precise float3 radiance = input.radiance_rgb * input.exposure;
    precise float3 incident = radiance * visibility;
    precise float3 lit_d = response_d * incident;
    precise float3 lit_s = response_s * incident;
    if (!qcm_skin_lighting_finite(ks) || !qcm_skin_lighting_finite3(fs) ||
        !qcm_skin_lighting_finite(h) || !qcm_skin_lighting_finite3(extra_s) ||
        !qcm_skin_lighting_finite3(response_d) || !qcm_skin_lighting_finite3(front_s1) ||
        !qcm_skin_lighting_finite3(multiscatter) || !qcm_skin_lighting_finite3(response_s) ||
        !qcm_skin_lighting_finite3(radiance) || !qcm_skin_lighting_finite3(incident) ||
        !qcm_skin_lighting_finite3(lit_d) || !qcm_skin_lighting_finite3(lit_s)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain; return result;
    }
    result.diffuse = min(lit_d, ((float3)(32255.0))) * material.coverage;
    result.specular = min(lit_s, ((float3)(32255.0))) * material.coverage;
    result.light_active = true;
    if (!qcm_skin_lighting_finite3(result.diffuse) || !qcm_skin_lighting_finite3(result.specular)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain;
    }
    return result;
}

// Native t31 B/A, own t32 RGB, original lane order and active SAT phi.
// No reciprocal/multiscatter belongs to this main-light energy span.
qcm_SkinLightEnergy qcm_skin_lighting_main_h_energy(bool provided, float4 sample_rgba, float3 f0, float h_material, bool h_sample_provided, float3 h_rgb, float3 one_minus_f0) {
    qcm_SkinLightEnergy r = (qcm_SkinLightEnergy)0;
    if (!qcm_skin_lighting_finite(h_material)) {r.issues=qcm_skin_lighting_issue_nonfinite;return r;}
    if (h_material<=0.0) {return qcm_skin_lighting_energy(provided,sample_rgba,f0);}
    if (!provided||!h_sample_provided) {r.issues=qcm_skin_lighting_issue_missing_input;return r;}
    if (!qcm_skin_lighting_finite(sample_rgba.z)||!qcm_skin_lighting_finite(sample_rgba.w)||
        !qcm_skin_lighting_finite3(f0)||!qcm_skin_lighting_finite3(h_rgb)||!qcm_skin_lighting_finite3(one_minus_f0)) {
        r.issues=qcm_skin_lighting_issue_nonfinite;return r;
    }
    precise float v10373 = sample_rgba.z*f0.x;
    precise float v10374 = sample_rgba.z*f0.y;
    precise float v10375 = sample_rgba.z*f0.z;
    precise float v10376 = v10373+sample_rgba.w;
    precise float v10377 = v10374+sample_rgba.w;
    precise float v10378 = v10375+sample_rgba.w;
    precise float v10384 = h_rgb.x-0.5;
    precise float v10385 = h_rgb.y-0.5;
    precise float v10386 = h_rgb.z-0.5;
    // Source %10731..33 were computed once before the first t32 request.
    precise float v10731 = one_minus_f0.x;
    precise float v10732 = one_minus_f0.y;
    precise float v10733 = one_minus_f0.z;
    precise float v10387 = f0.x*4.0;
    precise float v10388 = v10387*v10731;
    precise float v10389 = v10388*v10384;
    precise float v10390 = f0.y*4.0;
    precise float v10391 = v10390*v10732;
    precise float v10392 = v10391*v10385;
    precise float v10393 = f0.z*4.0;
    precise float v10394 = v10393*v10733;
    precise float v10395 = v10394*v10386;
    precise float v10396 = v10389+v10376;
    precise float v10397 = v10392+v10377;
    precise float v10398 = v10395+v10378;
    if (!qcm_skin_lighting_finite3(float3(v10373, v10374, v10375))||
        !qcm_skin_lighting_finite3(float3(v10376, v10377, v10378))||
        !qcm_skin_lighting_finite3(float3(v10384, v10385, v10386))||
        !qcm_skin_lighting_finite3(float3(v10731, v10732, v10733))||
        !qcm_skin_lighting_finite3(float3(v10387, v10390, v10393))||
        !qcm_skin_lighting_finite3(float3(v10388, v10391, v10394))||
        !qcm_skin_lighting_finite3(float3(v10389, v10392, v10395))||
        !qcm_skin_lighting_finite3(float3(v10396, v10397, v10398))) {
        r.issues=qcm_skin_lighting_issue_numeric_domain;return r;
    }
    precise float v10403 = qcm_skin_lighting_sat(v10396);
    precise float v10404 = qcm_skin_lighting_sat(v10397);
    precise float v10405 = qcm_skin_lighting_sat(v10398);
    precise float v10406 = max(v10404,v10405);
    precise float v10407 = max(v10403,v10406);
    precise float v10408 = 1.0-v10407;
    r.specular=float3(v10403, v10404, v10405);r.remainder=v10408;
    if (!qcm_skin_lighting_finite3(r.specular)||!qcm_skin_lighting_finite(r.remainder)) {
        r.issues=qcm_skin_lighting_issue_numeric_domain;
    }
    return r;
}

// F11940..11965 / %10340..10365: distinct H/abs(VH) sample, not H/rawNL energy.
struct qcm_SkinLightMainHFresnel { uint issues;float3 value;float3 one_minus_f0; };
qcm_SkinLightMainHFresnel qcm_skin_lighting_main_h_fresnel(float fresnel, float3 f0, bool provided, float3 rgb) {
    qcm_SkinLightMainHFresnel r = (qcm_SkinLightMainHFresnel)0;
    if (!provided) {r.issues=qcm_skin_lighting_issue_missing_input;return r;}
    if (!qcm_skin_lighting_finite(fresnel)||!qcm_skin_lighting_finite3(f0)||!qcm_skin_lighting_finite3(rgb)) {
        r.issues=qcm_skin_lighting_issue_nonfinite;return r;
    }
    precise float v10731 = 1.0-f0.x;
    precise float v10732 = 1.0-f0.y;
    precise float v10733 = 1.0-f0.z;
    precise float v10734 = fresnel*v10731;
    precise float v10735 = fresnel*v10732;
    precise float v10736 = fresnel*v10733;
    precise float v10737 = v10734+f0.x;
    precise float v10738 = v10735+f0.y;
    precise float v10739 = v10736+f0.z;
    precise float v10344 = rgb.x-0.5;
    precise float v10345 = rgb.y-0.5;
    precise float v10346 = rgb.z-0.5;
    precise float v10347 = f0.x*4.0;
    precise float v10348 = v10347*v10731;
    precise float v10349 = v10348*v10344;
    precise float v10350 = f0.y*4.0;
    precise float v10351 = v10350*v10732;
    precise float v10352 = v10351*v10345;
    precise float v10353 = f0.z*4.0;
    precise float v10354 = v10353*v10733;
    precise float v10355 = v10354*v10346;
    precise float v10356 = v10349+v10737;
    precise float v10357 = v10352+v10738;
    precise float v10358 = v10355+v10739;
    if (!qcm_skin_lighting_finite3(float3(v10731, v10732, v10733))||
        !qcm_skin_lighting_finite3(float3(v10734, v10735, v10736))||
        !qcm_skin_lighting_finite3(float3(v10737, v10738, v10739))||
        !qcm_skin_lighting_finite3(float3(v10344, v10345, v10346))||
        !qcm_skin_lighting_finite3(float3(v10347, v10350, v10353))||
        !qcm_skin_lighting_finite3(float3(v10348, v10351, v10354))||
        !qcm_skin_lighting_finite3(float3(v10349, v10352, v10355))||
        !qcm_skin_lighting_finite3(float3(v10356, v10357, v10358))) {
        r.issues=qcm_skin_lighting_issue_numeric_domain;return r;
    }
    r.value=float3(qcm_skin_lighting_sat(v10356), qcm_skin_lighting_sat(v10357), qcm_skin_lighting_sat(v10358));
    r.one_minus_f0=float3(v10731, v10732, v10733);
    return r;
}

// Actual H main producer. Original main guards/math through both lobes run once.
// No editor may supply these computed fields or treat inactive zero as a sample.
struct qcm_SkinLightMainHPlan {
    uint issues;bool light_active;float3 visibility;float vh;float raw_nl;
    float back_nl;float micro;float cd;qcm_SkinLightScalar k1;qcm_SkinLightScalar k2;
    float ks;float fresnel;float2 t31_uv;float2 h_fresnel_uv;float2 h_energy_uv;
};
qcm_SkinLightMainHPlan qcm_skin_lighting_main_h_plan(qcm_SkinLightMaterial material, qcm_SkinLightView view, qcm_SkinLightAmbient ambient, qcm_SkinLightMainInputs input) {
    qcm_SkinLightMainHPlan result = (qcm_SkinLightMainHPlan)0;
    result.issues = material.issues;
    if (result.issues != 0u) { return result; }
    if (!input.provided) { result.issues = qcm_skin_lighting_issue_missing_input; return result; }
    if (!qcm_skin_lighting_finite(input.control_w)) { result.issues = qcm_skin_lighting_issue_nonfinite; return result; }
    if (input.control_w < -1.0 || (material.raw_r8.y & 0x40000u) != 0u) { return result; }
    float3 visibility = (float3)0;
    if (input.control_w < 0.0) { visibility = ((float3)(1.0)); }
    else {
        if (!input.visibility_provided) { result.issues = qcm_skin_lighting_issue_missing_input; return result; }
        if (!qcm_skin_lighting_finite3(input.visibility_rgb)) { result.issues = qcm_skin_lighting_issue_nonfinite; return result; }
        visibility = input.visibility_rgb;
    }
    if (min(visibility.x, min(visibility.y, visibility.z)) < asfloat(0x38800000u)) { return result; }
    result.issues = view.issues | ambient.issues;
    if (!input.self_visibility_provided) { result.issues |= qcm_skin_lighting_issue_missing_input; }
    if (!qcm_skin_lighting_finite3(input.direction) || !qcm_skin_lighting_finite3(input.radiance_rgb) ||
        !qcm_skin_lighting_finite(input.exposure) || !qcm_skin_lighting_finite(input.width_normalization) ||
        !qcm_skin_lighting_finite(input.cap_threshold) || !qcm_skin_lighting_finite(input.self_visibility) ||
        !qcm_skin_lighting_finite(ambient.multiscatter) ||
        (input.smoothness_mode != 2 && !qcm_skin_lighting_finite(input.smoothness_multiplier))) {
        result.issues |= qcm_skin_lighting_issue_nonfinite;
    }
    if (result.issues != 0u) { return result; }
    precise float multiplier = select(input.smoothness_mode == 2, 1.0, input.smoothness_multiplier);
    precise float g1 = multiplier * (1.0 - material.roughness_filtered);
    precise float g2 = multiplier * material.smoothness_second;
    precise float3 h_source = input.direction - view.away;
    qcm_SkinLightRGB light_half = qcm_skin_lighting_normalize(h_source);
    result.issues = light_half.issues;
    if (result.issues != 0u) { return result; }
    precise float vh = dot(-view.away, light_half.value);
    precise float raw_nl = dot(input.direction, material.normal);
    if (!qcm_skin_lighting_finite(g1) || !qcm_skin_lighting_finite(g2) ||
        !qcm_skin_lighting_finite(vh) || !qcm_skin_lighting_finite(raw_nl)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain; return result;
    }
    precise float nl = qcm_skin_lighting_sat(raw_nl);
    precise float back_nl = qcm_skin_lighting_sat(-raw_nl);
    qcm_SkinLightScalar micro_rcp = qcm_skin_lighting_rcp_bits(1.0 - material.occlusion);
    result.issues = micro_rcp.issues;
    if (result.issues != 0u) { return result; }
    precise float micro_input = (nl * nl) * micro_rcp.value;
    if (!qcm_skin_lighting_finite(micro_input)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
    precise float micro = qcm_skin_lighting_sat(micro_input) * nl;
    qcm_SkinLightScalar cd = qcm_skin_lighting_direct_cd(g1, abs(view.nv_raw), abs(dot(material.normal, light_half.value)),
        vh, raw_nl, material.aux_diffuse);
    result.issues = cd.issues;
    if (result.issues != 0u) { return result; }
    // F11832..11855: positive extra branch uses L + the original reflection,
    // then Rsqrt(dot) and raw mapped N. It is not the earlier L - V half-vector.
    if (!qcm_skin_lighting_finite(material.extra_diffuse)) {
        result.issues = qcm_skin_lighting_issue_nonfinite; return result;
    }
    precise float v10256 = cd.value;
    if (material.extra_diffuse > 0.0) {
        precise float v10239 = input.direction.x + view.reflection.x;
        precise float v10240 = input.direction.y + view.reflection.y;
        precise float v10241 = input.direction.z + view.reflection.z;
        if (!qcm_skin_lighting_finite(v10239) || !qcm_skin_lighting_finite(v10240) ||
            !qcm_skin_lighting_finite(v10241)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10242 = dot(float3(v10239, v10240, v10241), float3(v10239, v10240, v10241));
        if (!qcm_skin_lighting_finite(v10242)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        if (v10242 <= 0.0) { result.issues = qcm_skin_lighting_issue_normalization; return result; }
        precise float v10243 = rsqrt(v10242);
        if (!qcm_skin_lighting_finite(v10243)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10244 = v10243 * v10239;
        precise float v10245 = v10243 * v10240;
        precise float v10246 = v10243 * v10241;
        if (!qcm_skin_lighting_finite(v10244) || !qcm_skin_lighting_finite(v10245) ||
            !qcm_skin_lighting_finite(v10246)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10247 = dot(material.normal, float3(v10244, v10245, v10246));
        if (!qcm_skin_lighting_finite(v10247)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10248 = v10247 * v10247;
        if (!qcm_skin_lighting_finite(v10248)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10249 = v10248 * asfloat(0x3f7ded29u);
        if (!qcm_skin_lighting_finite(v10249)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10250 = 1.0 - v10249;
        if (!qcm_skin_lighting_finite(v10250)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10251 = v10250 * v10250;
        if (!qcm_skin_lighting_finite(v10251) || v10251 == 0.0) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10252 = asfloat(0x3b04b5ddu) / v10251;
        if (!qcm_skin_lighting_finite(v10252)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10253 = v10252 * material.extra_diffuse;
        if (!qcm_skin_lighting_finite(v10253)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        precise float v10254 = v10253 + cd.value;
        if (!qcm_skin_lighting_finite(v10254)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        v10256 = v10254;
    }
    if (material.film_amount != 0.0) {
        result.issues = qcm_skin_lighting_issue_material_branch; return result;
    }
    precise float representative_projection = dot(input.direction, view.reflection);
    if (!qcm_skin_lighting_finite(representative_projection)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
    float3 representative = (float3)0;
    if (representative_projection > input.cap_threshold) { representative = view.reflection; }
    else {
        // PS11860–11886 computes rsqrt(length2)*transverseCoefficient BEFORE
        // multiplying the cross vector; normalizing it first would regroup F32.
        precise float3 transverse = cross(input.direction, cross(view.reflection, input.direction));
        precise float transverse_length2 = dot(transverse, transverse);
        if (!qcm_skin_lighting_finite3(transverse) || !qcm_skin_lighting_finite(transverse_length2)) {
            result.issues = qcm_skin_lighting_issue_nonfinite; return result;
        }
        if (transverse_length2 <= 0.0) { result.issues = qcm_skin_lighting_issue_normalization; return result; }
        precise float transverse_scale = rsqrt(transverse_length2) * abs(input.control_w);
        precise float3 transverse_part = transverse_scale * transverse;
        precise float3 cap_part = input.cap_threshold * input.direction;
        if (!qcm_skin_lighting_finite(transverse_scale) || !qcm_skin_lighting_finite3(transverse_part) ||
            !qcm_skin_lighting_finite3(cap_part)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
        representative = transverse_part + cap_part;
    }
    qcm_SkinLightRGB spec_half = qcm_skin_lighting_normalize(representative - view.away);
    qcm_SkinLightRGB spec_normal = qcm_skin_lighting_normalize(material.normal);
    result.issues = spec_half.issues | spec_normal.issues;
    if (result.issues != 0u) { return result; }
    precise float nh = dot(spec_normal.value, spec_half.value);
    precise float nh2 = nh * nh;
    bool alternate = input.self_visibility != 1.0 && input.scene724_x != 0;
    qcm_SkinLightScalar k1 = qcm_skin_lighting_lobe(g1, nh2, view.nv, abs(raw_nl), input.width_normalization,
        alternate, input.self_visibility);
    qcm_SkinLightScalar k2 = qcm_skin_lighting_lobe(g2, nh2, view.nv, abs(raw_nl), input.width_normalization,
        alternate, input.self_visibility);
    result.issues=k1.issues|k2.issues;if (result.issues!=0u) {return result;}
    precise float ks = (k2.value - k1.value) * asfloat(0x3e19999au) + k1.value;
    precise float fresnel = asfloat(qcm_cached_power5_word(asuint(1.0 - abs(vh))));
    qcm_SkinLightUV main_uv = qcm_skin_lighting_main_lut_uv(raw_nl,g1);
    result.issues=main_uv.issues;if (result.issues!=0u) {return result;}
    result.visibility=visibility;result.vh=vh;result.raw_nl=raw_nl;
    result.back_nl=back_nl;result.micro=micro;result.cd=v10256;result.k1=k1;result.k2=k2;
    result.ks=ks;result.fresnel=fresnel;result.t31_uv=main_uv.value;
    result.h_fresnel_uv=float2(material.h_material, abs(vh));
    result.h_energy_uv=float2(material.h_material, raw_nl);result.light_active=true;return result;
}

qcm_SkinLightMain qcm_skin_lighting_main_h_finish(qcm_SkinLightMaterial material, qcm_SkinLightView view, qcm_SkinLightAmbient ambient, qcm_SkinLightMainInputs input, qcm_SkinLightMainHPlan plan, qcm_SkinLightMainHFresnel h_fresnel, bool h_energy_provided, float3 h_energy_rgb) {
    qcm_SkinLightMain result = (qcm_SkinLightMain)0;result.issues=plan.issues;
    if (result.issues!=0u||!plan.light_active) {return result;}
    precise float3 visibility = plan.visibility;precise float vh = plan.vh;precise float back_nl = plan.back_nl;
    precise float micro = plan.micro;precise float v10256 = plan.cd;qcm_SkinLightScalar k1 = plan.k1;qcm_SkinLightScalar k2 = plan.k2;
    qcm_SkinLightEnergy energy = qcm_skin_lighting_main_h_energy(input.t31_sample_provided,input.t31_rgba,material.f0,
        material.h_material,h_energy_provided,h_energy_rgb,h_fresnel.one_minus_f0);
    result.issues = k1.issues | k2.issues | energy.issues;
    if (result.issues != 0u) { return result; }
    precise float ks = plan.ks;
    precise float fresnel = plan.fresnel;
    result.issues=h_fresnel.issues;if (result.issues!=0u) {return result;}
    precise float3 fs = h_fresnel.value;
    qcm_SkinCachedNumericResult h_kernel = qcm_skin_cached_fresnel_word(asuint(1.0 - vh), asuint(material.h_material));
    if (h_kernel.issues != 0u) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
    precise float h = asfloat(h_kernel.value_word) * material.h_amount;
    precise float3 extra_s = h * material.h_rgb;
    precise float remain = 1.0 - h;
    // Original actual bit22-clear phi: backEnergy1/backDiffuse1/backSpec0.
    // Keep their source multiplication/addition order, including the known zeros.
    precise float back_weight = 1.0 * back_nl;
    precise float3 back_term = material.back_transmission * back_weight;
    precise float3 back_d = back_term * 1.0;
    precise float3 back_s = back_term * 0.0;
    precise float front_d0 = (energy.remainder * micro) * remain;
    precise float front_d = front_d0 * v10256; // F12213..12215: original Cd plus positive extra phi
    precise float3 response_d = back_d + ((float3)(front_d));
    precise float front_s0 = remain * ks;
    precise float3 front_s1 = front_s0 * fs;
    precise float3 multiscatter = (ambient.multiscatter * material.f0) * front_s1;
    precise float3 front_s2 = multiscatter + front_s1;
    precise float3 front_s = front_s2 + extra_s;
    precise float3 response_s = back_s + front_s * micro;
    precise float3 radiance = input.radiance_rgb * input.exposure;
    precise float3 incident = radiance * visibility;
    precise float3 lit_d = response_d * incident;
    precise float3 lit_s = response_s * incident;
    if (!qcm_skin_lighting_finite(ks) || !qcm_skin_lighting_finite3(fs) ||
        !qcm_skin_lighting_finite(h) || !qcm_skin_lighting_finite3(extra_s) ||
        !qcm_skin_lighting_finite3(response_d) || !qcm_skin_lighting_finite3(front_s1) ||
        !qcm_skin_lighting_finite3(multiscatter) || !qcm_skin_lighting_finite3(response_s) ||
        !qcm_skin_lighting_finite3(radiance) || !qcm_skin_lighting_finite3(incident) ||
        !qcm_skin_lighting_finite3(lit_d) || !qcm_skin_lighting_finite3(lit_s)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain; return result;
    }
    result.diffuse = min(lit_d, ((float3)(32255.0))) * material.coverage;
    result.specular = min(lit_s, ((float3)(32255.0))) * material.coverage;
    result.light_active = true;
    if (!qcm_skin_lighting_finite3(result.diffuse) || !qcm_skin_lighting_finite3(result.specular)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain;
    }
    return result;
}

// PS12439–12448. No original finite-light list kernel is claimed by this port.
// This function proves only an explicitly supplied native inactive-list gate;
// an active list is observable unsupported, never interpreted as a zero list.
uint qcm_skin_lighting_local_list_issues(qcm_SkinLightMaterial material, bool control_provided, int scene71_x) {
    if (material.issues != 0u) { return material.issues; }
    if (!control_provided) { return qcm_skin_lighting_issue_missing_input; }
    if (scene71_x == 0 || (material.raw_r8.x & 0x10000000u) != 0u) { return 0u; }
    return qcm_skin_lighting_issue_control;
}

// PS12214–12267,12429–12438. Original main-first plus ambient ordering.
// local_list_issues must come from an explicit original list gate; this function
// cannot make an active/missing native list into an accepted ambient-only result.
qcm_SkinLightResponse qcm_skin_lighting_combine(qcm_SkinLightAmbient ambient, qcm_SkinLightMain main, uint local_list_issues) {
    qcm_SkinLightResponse result = (qcm_SkinLightResponse)0;
    result.issues = ambient.issues | main.issues | local_list_issues;
    if (result.issues != 0u) { return result; }
    if (main.light_active) {
        result.diffuse = main.diffuse + ambient.diffuse;
        result.specular = main.specular + ambient.specular;
    } else {
        // Original inactive phi selects the ambient accumulator without +zero.
        result.diffuse = ambient.diffuse;
        result.specular = ambient.specular;
    }
    if (!qcm_skin_lighting_finite3(result.diffuse) || !qcm_skin_lighting_finite3(result.specular)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain;
    }
    return result;
}

// PS7810–7883. Original screen-MFP auxiliary producer before lighting.
// position_w is DIRECT native PS input%112, not 1/w or guessed view distance.
// camera8_z/scene133_z and MFP must share an explicit source/preview unit contract.
// The caller owns fptoui coordinates/sample layers and real typed UAV stores.
// Every usable call writes aux_write to u7; albedo_write to u6 ONLY if enabled.
qcm_SkinLightAux qcm_skin_lighting_screen_mfp(qcm_SkinLightMaterial material, bool provided, float3 mfp, float position_w, float camera8_z, float scene133_z, float scene273_x, float scene273_y, float mark) {
    qcm_SkinLightAux result = (qcm_SkinLightAux)0;
    result.issues = material.issues;
    if (!provided) { result.issues |= qcm_skin_lighting_issue_missing_input; return result; }
    if (result.issues != 0u) { return result; }
    if (!qcm_skin_lighting_finite3(mfp) || !qcm_skin_lighting_finite(position_w) ||
        !qcm_skin_lighting_finite(camera8_z) || !qcm_skin_lighting_finite(scene133_z) ||
        !qcm_skin_lighting_finite(scene273_x) || !qcm_skin_lighting_finite(scene273_y) ||
        !qcm_skin_lighting_finite(mark)) {
        result.issues = qcm_skin_lighting_issue_nonfinite; return result;
    }
    if (any(mfp < ((float3)(0.0)))) { result.issues = qcm_skin_lighting_issue_range; return result; }
    precise float3 covered = mfp * material.coverage;
    precise float maximum = max(covered.x, max(covered.y, covered.z));
    qcm_SkinLightScalar reciprocal = qcm_skin_lighting_rcp_bits(maximum);
    result.issues = reciprocal.issues;
    if (result.issues != 0u) { return result; }
    precise float p0 = position_w * asfloat(0x3fe02757u);
    precise float p1 = p0 * camera8_z;
    precise float p2 = p1 * scene133_z;
    precise float p = p2 * reciprocal.value;
    precise float input0 = p * asfloat(0xbfb8aa3bu);
    precise float input1 = p * asfloat(0xbef6384fu);
    if (!qcm_skin_lighting_finite3(covered) || !qcm_skin_lighting_finite(p0) ||
        !qcm_skin_lighting_finite(p1) || !qcm_skin_lighting_finite(p2) ||
        !qcm_skin_lighting_finite(p) || !qcm_skin_lighting_finite(input0) || !qcm_skin_lighting_finite(input1)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain; return result;
    }
    precise float e0 = exp2(input0) * 0.25;
    precise float e1 = exp2(input1) * 0.75;
    precise float sum = e1 + e0;
    if (!qcm_skin_lighting_finite(e0) || !qcm_skin_lighting_finite(e1) || !qcm_skin_lighting_finite(sum)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain; return result;
    }
    precise float w = qcm_skin_lighting_sat(sum);
    precise float v_input = (1.0 - scene273_y) + scene273_x * w;
    if (!qcm_skin_lighting_finite(v_input)) { result.issues = qcm_skin_lighting_issue_numeric_domain; return result; }
    precise float v = qcm_skin_lighting_sat(v_input);
    result.screen_mfp = v * covered;
    result.mark_blocks = mark >= 1.0;
    precise float screen_maximum = max(result.screen_mfp.x, max(result.screen_mfp.y, result.screen_mfp.z));
    result.enabled = screen_maximum > 0.0 && !result.mark_blocks;
    if (result.enabled) {
        result.encoded_mfp = max(result.screen_mfp * 0.5, ((float3)(asfloat(0x3b808081u))));
        result.sss_flag = 128u;
        result.write_albedo = true;
        // No clamp/ideal byte quantization: the native RGBA8_UNORM store owns it.
        result.albedo_write = float4(sqrt(material.diffuse), result.encoded_mfp.x);
    }
    // Original disabled encoded0 and unconditional u7 write; no disabled u6 write.
    result.aux_write = float4(result.encoded_mfp.y, result.encoded_mfp.z, result.encoded_mfp.y, result.encoded_mfp.y);
    if (!qcm_skin_lighting_finite3(result.screen_mfp) || !qcm_skin_lighting_finite3(result.encoded_mfp) ||
        !qcm_skin_lighting_finite4(result.aux_write) ||
        (result.write_albedo && !qcm_skin_lighting_finite4(result.albedo_write))) {
        result.issues = qcm_skin_lighting_issue_numeric_domain;
    }
    return result;
}

// PS13960–14092. Independent opaque S/D outputs, ordinary runtime class only.
// instance_scale is original t11 space1 entity+4; runtime_flags is original%3891.
// Retain the cap BETWEEN sqrtCd multiplications; both native output alphas are0.
// R11/UNORM storage, original aux clears and the selected SSS consumer are separate.
qcm_SkinLightMRT qcm_skin_lighting_terminal(qcm_SkinLightMaterial material, qcm_SkinLightResponse lighting, qcm_SkinLightAux aux, bool provided, float instance_scale, uint runtime_flags) {
    qcm_SkinLightMRT result = (qcm_SkinLightMRT)0;
    result.issues = material.issues | lighting.issues | aux.issues;
    if (!provided) { result.issues |= qcm_skin_lighting_issue_missing_input; return result; }
    if ((runtime_flags & 1u) != 0u) { result.issues |= qcm_skin_lighting_issue_classification; }
    if (runtime_flags != material.runtime_flags) { result.issues |= qcm_skin_lighting_issue_control; }
    if (result.issues != 0u) { return result; }
    if (!qcm_skin_lighting_finite(instance_scale) || !qcm_skin_lighting_finite3(lighting.diffuse) ||
        !qcm_skin_lighting_finite3(lighting.specular) || !qcm_skin_lighting_finite3(material.diffuse)) {
        result.issues = qcm_skin_lighting_issue_nonfinite; return result;
    }
    if (any(material.diffuse < ((float3)(0.0)))) { result.issues = qcm_skin_lighting_issue_range; return result; }
    precise float3 sqrt_cd = sqrt(material.diffuse);
    precise float3 scaled_d = instance_scale * lighting.diffuse;
    precise float3 scaled_s = instance_scale * lighting.specular;
    precise float3 diffuse_product = scaled_d * sqrt_cd;
    if (!qcm_skin_lighting_finite3(sqrt_cd) || !qcm_skin_lighting_finite3(scaled_d) ||
        !qcm_skin_lighting_finite3(scaled_s) || !qcm_skin_lighting_finite3(diffuse_product)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain; return result;
    }
    precise float3 dp = min(diffuse_product, ((float3)(32255.0)));
    precise float3 sp = min(scaled_s, ((float3)(32255.0)));
    result.deferred = aux.enabled || (runtime_flags & 128u) != 0u;
    precise float3 target0 = sp;
    if (!result.deferred) { target0 = sp + dp * sqrt_cd; }
    precise float3 target1 = dp;
    if (aux.mark_blocks) { target1 = ((float3)(0.0)); }
    if ((material.raw_r8.z & 0x2000u) != 0u) { target0 = ((float3)(0.0)); }
    result.target0 = float4(target0, 0.0);
    result.target1 = float4(target1, 0.0);
    if (!qcm_skin_lighting_finite4(result.target0) || !qcm_skin_lighting_finite4(result.target1)) {
        result.issues = qcm_skin_lighting_issue_numeric_domain;
    }
    return result;
}

// Registered f586 local descriptor-row reference extension, F12439..13959.
// Original full PS/source hashes are the same as this library's header.
// One explicitly authored selected row replaces only the unprovided engine
// tile/z-bin producer. No native light selection or shadow descriptor is claimed.
// Every original selected ordinary/bit22-clear arithmetic stage below is retained;
// film-t32 and active atmosphere packets remain unsupported, never neutralized.
struct qcm_SkinLocalRow {
    uint mode; uint flags; uint entity_flags; uint shadow_word; uint media_height_word;
    float3 rgb; float3 centre; float3 axis; float radius; float padding;
    float smoothness_multiplier; float entity_shadow_scale; float2 far_fade;
};
qcm_SkinLocalRow qcm_SkinLocalRow_make(uint mode, uint flags, uint entity_flags, uint shadow_word, uint media_height_word, float3 rgb, float3 centre, float3 axis, float radius, float padding, float smoothness_multiplier, float entity_shadow_scale, float2 far_fade) { qcm_SkinLocalRow result_struct = {mode, flags, entity_flags, shadow_word, media_height_word, rgb, centre, axis, radius, padding, smoothness_multiplier, entity_shadow_scale, far_fade}; return result_struct; }struct qcm_SkinLocalPlan {
    uint issues; bool light_active; float2 uv; float3 radiance; float3 visibility;
    float axis2; float radius; float g1; float g2; float vh; float raw_nl;
    float back_nl; float common_base; float micro_base; float direct_cd; float ks; float3 fs;
};// The original gate is tested before consuming the authored row domain.
// Count1 is one selected row, not truncation of a longer native light list.
qcm_SkinLocalPlan qcm_skin_lighting_local_plan(qcm_SkinLightMaterial material, qcm_SkinLightView view, bool control_provided, int count, qcm_SkinLocalRow row, float3 position, float micro_occlusion, float exposure, bool self_visibility_provided, float self_visibility, int scene724_x) {
    qcm_SkinLocalPlan r = (qcm_SkinLocalPlan)0;r.issues=material.issues;
    if (r.issues!=0u) {return r;}
    if (!control_provided) {r.issues=qcm_skin_lighting_issue_missing_input;return r;}
    if (count==0 || (material.raw_r8.x&0x10000000u)!=0u) {return r;}
    if (count!=1 || row.mode!=1u) {r.issues=qcm_skin_lighting_issue_control;return r;}
    if ((material.runtime_flags&1u)!=0u) {r.issues=qcm_skin_lighting_issue_classification;return r;}
    uint link_mask = ((row.entity_flags<<1u)&2u)|1u;
    if (((row.flags>>16u)&link_mask)==0u) {return r;}
    if (!qcm_skin_lighting_finite3(position)||!qcm_skin_lighting_finite3(row.axis)||
       !qcm_skin_lighting_finite3(row.centre)||!qcm_skin_lighting_finite3(row.rgb)||
       !qcm_skin_lighting_finite(exposure)) {r.issues=qcm_skin_lighting_issue_nonfinite;return r;}
    float v10866 = row.rgb.x;
    float v10867 = row.rgb.y;
    float v10868 = row.rgb.z;
    float v10876 = row.axis.x;
    float v10877 = row.axis.y;
    float v10878 = row.axis.z;
    float v10882 = row.centre.x;
    float v10883 = row.centre.y;
    float v10884 = row.centre.z;
    float v281 = position.x;
    float v283 = position.y;
    float v285 = position.z;
    float v10928 = exposure;
    float v10907 = row.rgb.x;
    float v10905 = row.rgb.y;
    float v10903 = row.rgb.z;
    // F12567 %10904
    float v10904 = dot(float3(v10866, v10867, v10868),float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    if (!qcm_skin_lighting_finite(v10904)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12571 %10908
    float v10908 = dot(float3(v10876, v10877, v10878),float3(v10876, v10877, v10878));
    if (!qcm_skin_lighting_finite(v10908)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12572 %10909
    float v10909 = v281 - v10882;
    if (!qcm_skin_lighting_finite(v10909)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12573 %10910
    float v10910 = v283 - v10883;
    if (!qcm_skin_lighting_finite(v10910)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12574 %10911
    float v10911 = v285 - v10884;
    if (!qcm_skin_lighting_finite(v10911)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12575 %10912
    float v10912 = dot(float3(v10909, v10910, v10911),float3(v10876, v10877, v10878));
    if (!qcm_skin_lighting_finite(v10912)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    if (v10908==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12576 %10913
    float v10913 = v10912 / v10908;
    if (!qcm_skin_lighting_finite(v10913)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12577 %10914
    float v10914 = max(v10913,-1.000000e+00);
    if (!qcm_skin_lighting_finite(v10914)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12578 %10915
    float v10915 = min(v10914,1.000000e+00);
    if (!qcm_skin_lighting_finite(v10915)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12579 %10916
    float v10916 = v10915 * v10876;
    if (!qcm_skin_lighting_finite(v10916)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12580 %10917
    float v10917 = v10915 * v10877;
    if (!qcm_skin_lighting_finite(v10917)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12581 %10918
    float v10918 = v10915 * v10878;
    if (!qcm_skin_lighting_finite(v10918)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12582 %10919
    float v10919 = v10916 + v10882;
    if (!qcm_skin_lighting_finite(v10919)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12583 %10920
    float v10920 = v10917 + v10883;
    if (!qcm_skin_lighting_finite(v10920)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12584 %10921
    float v10921 = v10918 + v10884;
    if (!qcm_skin_lighting_finite(v10921)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12585 %10922
    float v10922 = v10919 - v281;
    if (!qcm_skin_lighting_finite(v10922)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12586 %10923
    float v10923 = v10920 - v283;
    if (!qcm_skin_lighting_finite(v10923)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12587 %10924
    float v10924 = v10921 - v285;
    if (!qcm_skin_lighting_finite(v10924)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12588 %10925
    float v10925 = dot(float3(v10922, v10923, v10924),float3(v10922, v10923, v10924));
    if (!qcm_skin_lighting_finite(v10925)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    if (v10925<0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12589 %10926
    float v10926 = sqrt(v10925);
    if (!qcm_skin_lighting_finite(v10926)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12592 %10929
    float v10929 = v10928 * v10907;
    if (!qcm_skin_lighting_finite(v10929)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12593 %10930
    float v10930 = v10928 * v10905;
    if (!qcm_skin_lighting_finite(v10930)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12594 %10931
    float v10931 = v10928 * v10903;
    if (!qcm_skin_lighting_finite(v10931)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    if (v10926==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12595 %10932
    float v10932 = 1.000000e+00 / v10926;
    if (!qcm_skin_lighting_finite(v10932)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12596 %10933
    float v10933 = v10932 * v10922;
    if (!qcm_skin_lighting_finite(v10933)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12597 %10934
    float v10934 = v10932 * v10923;
    if (!qcm_skin_lighting_finite(v10934)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12598 %10935
    float v10935 = v10932 * v10924;
    if (!qcm_skin_lighting_finite(v10935)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    precise float v10954 = v10929;precise float v10955 = v10930;precise float v10956 = v10931;
    if ((row.flags&0x04000000u)!=0u) {
        if (!qcm_skin_lighting_finite(row.far_fade.x)||!qcm_skin_lighting_finite(row.far_fade.y)) {r.issues=qcm_skin_lighting_issue_nonfinite;return r;}
        precise float v10940 = row.far_fade.x;precise float v10941 = row.far_fade.y;
        // F12602 %10937
        float v10937 = dot(float2(v281, v283),float2(v281, v283));
        if (!qcm_skin_lighting_finite(v10937)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        if (v10937<0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F12603 %10938
        float v10938 = sqrt(v10937);
        if (!qcm_skin_lighting_finite(v10938)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F12607 %10942
        float v10942 = v10938 - v10940;
        if (!qcm_skin_lighting_finite(v10942)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        if (v10941==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F12608 %10943
        float v10943 = v10942 / v10941;
        if (!qcm_skin_lighting_finite(v10943)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F12609 %10944
        float v10944 = qcm_skin_lighting_sat(v10943);
        if (!qcm_skin_lighting_finite(v10944)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F12610 %10945
        float v10945 = v10944 * 2.000000e+00;
        if (!qcm_skin_lighting_finite(v10945)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F12611 %10946
        float v10946 = 3.000000e+00 - v10945;
        if (!qcm_skin_lighting_finite(v10946)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F12612 %10947
        float v10947 = v10944 * v10944;
        if (!qcm_skin_lighting_finite(v10947)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F12613 %10948
        float v10948 = v10947 * v10946;
        if (!qcm_skin_lighting_finite(v10948)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F12614 %10949
        float v10949 = 1.000000e+00 - v10948;
        if (!qcm_skin_lighting_finite(v10949)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F12615 %10950
        float v10950 = v10949 * v10929;
        if (!qcm_skin_lighting_finite(v10950)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F12616 %10951
        float v10951 = v10949 * v10930;
        if (!qcm_skin_lighting_finite(v10951)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F12617 %10952
        float v10952 = v10949 * v10931;
        if (!qcm_skin_lighting_finite(v10952)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        v10954=v10950;v10955=v10951;v10956=v10952;
    }
    // F12624 %10957
    float v10957 = v10882 - v281;
    if (!qcm_skin_lighting_finite(v10957)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12625 %10958
    float v10958 = v10883 - v283;
    if (!qcm_skin_lighting_finite(v10958)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F12626 %10959
    float v10959 = v10884 - v285;
    if (!qcm_skin_lighting_finite(v10959)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // %10963!=0 follows from the declared selected-row membership cut.
    // Original t9 space2 metadata word is an authored primitive, not a visibility RGB.
    uint shadow_type = row.shadow_word&7u;
    if (shadow_type==3u || shadow_type==4u) {r.issues=qcm_skin_lighting_issue_control;return r;}
    precise float3 visibility = ((float3)(select(shadow_type==0u, 1.0, 0.0)));
    if (((row.flags>>16u)&2u)!=0u) {
        if (!qcm_skin_lighting_finite(row.entity_shadow_scale)) {r.issues=qcm_skin_lighting_issue_nonfinite;return r;}
        visibility=visibility*row.entity_shadow_scale;
        if (!qcm_skin_lighting_finite3(visibility)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    }
    if (min(visibility.x,min(visibility.y,visibility.z))<asfloat(0x38800000u)) {return r;}
    if ((row.media_height_word&65535u)!=64504u) {r.issues=qcm_skin_lighting_issue_control;return r;}
    r.issues=view.issues;
    if (!self_visibility_provided) {r.issues|=qcm_skin_lighting_issue_missing_input;}
    if ((material.raw_r8.y&0x400000u)!=0u || material.film_amount>0.0) {r.issues|=qcm_skin_lighting_issue_material_branch;}
    if (!qcm_skin_lighting_finite(row.radius)||!qcm_skin_lighting_finite(row.padding)||
       !qcm_skin_lighting_finite(row.smoothness_multiplier)||!qcm_skin_lighting_finite(micro_occlusion)||!qcm_skin_lighting_finite(self_visibility)) {r.issues|=qcm_skin_lighting_issue_nonfinite;}
    if (r.issues!=0u) {return r;}
    float v10872 = row.smoothness_multiplier;
    float v6418 = 1.0-material.roughness_filtered;
    float v5689 = material.smoothness_second;
    float v10870 = row.padding;
    float v10880 = row.radius;
    float v5678 = material.normal.x;
    float v5679 = material.normal.y;
    float v5680 = material.normal.z;
    float v673 = view.away.x;
    float v675 = view.away.y;
    float v677 = view.away.z;
    float v674 = asfloat(0x80000000u)-view.away.x;
    float v676 = asfloat(0x80000000u)-view.away.y;
    float v678 = asfloat(0x80000000u)-view.away.z;
    float v6657 = view.nv_raw;
    float v6658 = view.nv;
    float v6664 = view.reflection.x;
    float v6665 = view.reflection.y;
    float v6666 = view.reflection.z;
    float v5685 = micro_occlusion;
    // F13101 %11367
    float v11367 = v10872 * v6418;
    if (!qcm_skin_lighting_finite(v11367)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13102 %11368
    float v11368 = v10872 * v5689;
    if (!qcm_skin_lighting_finite(v11368)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13103 %11369
    float v11369 = dot(float3(v5678, v5679, v5680),float3(v10933, v10934, v10935));
    if (!qcm_skin_lighting_finite(v11369)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13104 %11370
    float v11370 = asfloat(0x80000000u) - v11369;
    if (!qcm_skin_lighting_finite(v11370)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13105 %11371
    float v11371 = qcm_skin_lighting_sat(v11370);
    if (!qcm_skin_lighting_finite(v11371)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13106 %11372
    float v11372 = v11371 + 1.000000e+00;
    if (!qcm_skin_lighting_finite(v11372)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13107 %11373
    float v11373 = v11372 * v10933;
    if (!qcm_skin_lighting_finite(v11373)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13108 %11374
    float v11374 = v11372 * v10934;
    if (!qcm_skin_lighting_finite(v11374)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13109 %11375
    float v11375 = v11372 * v10935;
    if (!qcm_skin_lighting_finite(v11375)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13110 %11376
    float v11376 = v11373 + v5678;
    if (!qcm_skin_lighting_finite(v11376)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13111 %11377
    float v11377 = v11374 + v5679;
    if (!qcm_skin_lighting_finite(v11377)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13112 %11378
    float v11378 = v11375 + v5680;
    if (!qcm_skin_lighting_finite(v11378)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13113 %11379
    float v11379 = dot(float3(v10933, v10934, v10935),float3(v10922, v10923, v10924));
    if (!qcm_skin_lighting_finite(v11379)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13114 %11380
    float v11380 = dot(float3(v10933, v10934, v10935),float3(v11376, v11377, v11378));
    if (!qcm_skin_lighting_finite(v11380)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    if (v11380==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13115 %11381
    float v11381 = 1.000000e+00 / v11380;
    if (!qcm_skin_lighting_finite(v11381)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13116 %11382
    float v11382 = v11381 * v11379;
    if (!qcm_skin_lighting_finite(v11382)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13117 %11383
    float v11383 = v11382 * v11376;
    if (!qcm_skin_lighting_finite(v11383)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13118 %11384
    float v11384 = v11382 * v11377;
    if (!qcm_skin_lighting_finite(v11384)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13119 %11385
    float v11385 = v11382 * v11378;
    if (!qcm_skin_lighting_finite(v11385)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13120 %11386
    float v11386 = v11383 + v10909;
    if (!qcm_skin_lighting_finite(v11386)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13121 %11387
    float v11387 = v11384 + v10910;
    if (!qcm_skin_lighting_finite(v11387)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13122 %11388
    float v11388 = v11385 + v10911;
    if (!qcm_skin_lighting_finite(v11388)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13123 %11389
    float v11389 = dot(float3(v11386, v11387, v11388),float3(v10876, v10877, v10878));
    if (!qcm_skin_lighting_finite(v11389)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    if (v10908==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13124 %11390
    float v11390 = v11389 / v10908;
    if (!qcm_skin_lighting_finite(v11390)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13125 %11391
    float v11391 = max(v11390,-1.000000e+00);
    if (!qcm_skin_lighting_finite(v11391)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13126 %11392
    float v11392 = min(v11391,1.000000e+00);
    if (!qcm_skin_lighting_finite(v11392)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13127 %11393
    float v11393 = v11392 * v10876;
    if (!qcm_skin_lighting_finite(v11393)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13128 %11394
    float v11394 = v11392 * v10877;
    if (!qcm_skin_lighting_finite(v11394)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13129 %11395
    float v11395 = v11392 * v10878;
    if (!qcm_skin_lighting_finite(v11395)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13130 %11396
    float v11396 = v11393 + v10957;
    if (!qcm_skin_lighting_finite(v11396)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13131 %11397
    float v11397 = v11394 + v10958;
    if (!qcm_skin_lighting_finite(v11397)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13132 %11398
    float v11398 = v11395 + v10959;
    if (!qcm_skin_lighting_finite(v11398)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13133 %11399
    float v11399 = dot(float3(v11396, v11397, v11398),float3(v11396, v11397, v11398));
    if (!qcm_skin_lighting_finite(v11399)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    if (v11399<0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13134 %11400
    float v11400 = sqrt(v11399);
    if (!qcm_skin_lighting_finite(v11400)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    if (v11400==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13135 %11401
    float v11401 = 1.000000e+00 / v11400;
    if (!qcm_skin_lighting_finite(v11401)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13136 %11402
    float v11402 = v11401 * v11396;
    if (!qcm_skin_lighting_finite(v11402)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13137 %11403
    float v11403 = v11401 * v11397;
    if (!qcm_skin_lighting_finite(v11403)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13138 %11404
    float v11404 = v11401 * v11398;
    if (!qcm_skin_lighting_finite(v11404)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13139 %11405
    float v11405 = v11400 + v10870;
    if (!qcm_skin_lighting_finite(v11405)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    if (v11405==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13140 %11406
    float v11406 = 1.000000e+00 / v11405;
    if (!qcm_skin_lighting_finite(v11406)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13141 %11407
    float v11407 = v11402 - v673;
    if (!qcm_skin_lighting_finite(v11407)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13142 %11408
    float v11408 = v11403 - v675;
    if (!qcm_skin_lighting_finite(v11408)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13143 %11409
    float v11409 = v11404 - v677;
    if (!qcm_skin_lighting_finite(v11409)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13144 %11410
    float v11410 = dot(float3(v11407, v11408, v11409),float3(v11407, v11408, v11409));
    if (!qcm_skin_lighting_finite(v11410)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    if (v11410<=0.0) {r.issues=qcm_skin_lighting_issue_normalization;return r;}
    // F13145 %11411
    float v11411 = rsqrt(v11410);
    if (!qcm_skin_lighting_finite(v11411)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13146 %11412
    float v11412 = v11411 * v11407;
    if (!qcm_skin_lighting_finite(v11412)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13147 %11413
    float v11413 = v11411 * v11408;
    if (!qcm_skin_lighting_finite(v11413)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13148 %11414
    float v11414 = v11411 * v11409;
    if (!qcm_skin_lighting_finite(v11414)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13149 %11415
    float v11415 = dot(float3(v674, v676, v678),float3(v11412, v11413, v11414));
    if (!qcm_skin_lighting_finite(v11415)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13150 %11416
    float v11416 = dot(float3(v11402, v11403, v11404),float3(v5678, v5679, v5680));
    if (!qcm_skin_lighting_finite(v11416)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13151 %11417
    float v11417 = v11406 * v10880;
    if (!qcm_skin_lighting_finite(v11417)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    precise float v11427 = v11416;
    if (v11416<v11417) {
        // F13156 %11420
        float v11420 = asfloat(0x80000000u) - v11417;
        if (!qcm_skin_lighting_finite(v11420)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13157 %11421
        float v11421 = max(v11416,v11420);
        if (!qcm_skin_lighting_finite(v11421)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13158 %11422
        float v11422 = v11421 + v11417;
        if (!qcm_skin_lighting_finite(v11422)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13159 %11423
        float v11423 = v11422 * v11422;
        if (!qcm_skin_lighting_finite(v11423)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13160 %11424
        float v11424 = v11417 * 4.000000e+00;
        if (!qcm_skin_lighting_finite(v11424)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        if (v11424==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13161 %11425
        float v11425 = v11423 / v11424;
        if (!qcm_skin_lighting_finite(v11425)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        v11427=v11425;
    }
    // F13166 %11428
    float v11428 = v11417 * v11417;
    if (!qcm_skin_lighting_finite(v11428)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13167 %11429
    float v11429 = asfloat(0x80000000u) - v11416;
    if (!qcm_skin_lighting_finite(v11429)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    precise float v11439 = v11429;
    if (v11417>v11429) {
        // F13172 %11432
        float v11432 = asfloat(0x80000000u) - v11417;
        if (!qcm_skin_lighting_finite(v11432)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13173 %11433
        float v11433 = max(v11429,v11432);
        if (!qcm_skin_lighting_finite(v11433)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13174 %11434
        float v11434 = v11433 + v11417;
        if (!qcm_skin_lighting_finite(v11434)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13175 %11435
        float v11435 = v11434 * v11434;
        if (!qcm_skin_lighting_finite(v11435)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13176 %11436
        float v11436 = v11417 * 4.000000e+00;
        if (!qcm_skin_lighting_finite(v11436)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        if (v11436==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13177 %11437
        float v11437 = v11435 / v11436;
        if (!qcm_skin_lighting_finite(v11437)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        v11439=v11437;
    }
    precise float v11450 = 1.0;
    if (!(v10908<asfloat(0x3dcccccdu))) {
        if (v10880==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        precise float v11443 = 1.0/v10880;
        if (!qcm_skin_lighting_finite(v11443)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        precise float v11444 = select(v11417>1.0, v11443, v11406);
        // F13189 %11445
        float v11445 = v11444 * v11444;
        if (!qcm_skin_lighting_finite(v11445)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13190 %11446
        float v11446 = v11445 * v10908;
        if (!qcm_skin_lighting_finite(v11446)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13191 %11447
        float v11447 = v11446 + 1.000000e+00;
        if (!qcm_skin_lighting_finite(v11447)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        if (v11447<=0.0) {r.issues=qcm_skin_lighting_issue_normalization;return r;}
        // F13192 %11448
        float v11448 = rsqrt(v11447);
        if (!qcm_skin_lighting_finite(v11448)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        v11450=v11448;
    }
    // F13197 %11451
    float v11451 = qcm_skin_lighting_sat(v11416);
    if (!qcm_skin_lighting_finite(v11451)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13198 %11452
    float v11452 = 1.000000e+00 - v5685;
    if (!qcm_skin_lighting_finite(v11452)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    qcm_SkinLightScalar micro_reciprocal = qcm_skin_lighting_rcp_bits(v11452);
    r.issues=micro_reciprocal.issues;if (r.issues!=0u) {return r;}
    precise float v11455 = micro_reciprocal.value;
    // F13202 %11456
    float v11456 = v11451 * v11451;
    if (!qcm_skin_lighting_finite(v11456)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13203 %11457
    float v11457 = v11456 * v11455;
    if (!qcm_skin_lighting_finite(v11457)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13204 %11458
    float v11458 = qcm_skin_lighting_sat(v11457);
    if (!qcm_skin_lighting_finite(v11458)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13205 %11459
    float v11459 = v11450 * v11428;
    if (!qcm_skin_lighting_finite(v11459)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13206 %11460
    float v11460 = v11459 * v11427;
    if (!qcm_skin_lighting_finite(v11460)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13207 %11461
    float v11461 = v11460 * v11458;
    if (!qcm_skin_lighting_finite(v11461)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13208 %11462
    float v11462 = abs(v6657);
    if (!qcm_skin_lighting_finite(v11462)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13209 %11463
    float v11463 = v10933 - v673;
    if (!qcm_skin_lighting_finite(v11463)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13210 %11464
    float v11464 = v10934 - v675;
    if (!qcm_skin_lighting_finite(v11464)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13211 %11465
    float v11465 = v10935 - v677;
    if (!qcm_skin_lighting_finite(v11465)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13212 %11466
    float v11466 = dot(float3(v11463, v11464, v11465),float3(v11463, v11464, v11465));
    if (!qcm_skin_lighting_finite(v11466)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    if (v11466<=0.0) {r.issues=qcm_skin_lighting_issue_normalization;return r;}
    // F13213 %11467
    float v11467 = rsqrt(v11466);
    if (!qcm_skin_lighting_finite(v11467)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13214 %11468
    float v11468 = v11467 * v11463;
    if (!qcm_skin_lighting_finite(v11468)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13215 %11469
    float v11469 = v11467 * v11464;
    if (!qcm_skin_lighting_finite(v11469)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13216 %11470
    float v11470 = v11467 * v11465;
    if (!qcm_skin_lighting_finite(v11470)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13217 %11471
    float v11471 = dot(float3(v5678, v5679, v5680),float3(v11468, v11469, v11470));
    if (!qcm_skin_lighting_finite(v11471)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13218 %11472
    float v11472 = abs(v11471);
    if (!qcm_skin_lighting_finite(v11472)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13219..13261 matches the same-PS direct_cd producer, all operands explicit.
    qcm_SkinLightScalar cd = qcm_skin_lighting_direct_cd(v11367,v11462,v11472,v11415,v11416,material.aux_diffuse);
    r.issues=cd.issues;if (r.issues!=0u) {return r;}
    precise float v11535 = cd.value;
    if (material.extra_diffuse>0.0) {
        precise float v5127 = material.extra_diffuse;
        // F13266 %11518
        float v11518 = v10933 + v6664;
        if (!qcm_skin_lighting_finite(v11518)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13267 %11519
        float v11519 = v10934 + v6665;
        if (!qcm_skin_lighting_finite(v11519)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13268 %11520
        float v11520 = v10935 + v6666;
        if (!qcm_skin_lighting_finite(v11520)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13269 %11521
        float v11521 = dot(float3(v11518, v11519, v11520),float3(v11518, v11519, v11520));
        if (!qcm_skin_lighting_finite(v11521)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        if (v11521<=0.0) {r.issues=qcm_skin_lighting_issue_normalization;return r;}
        // F13270 %11522
        float v11522 = rsqrt(v11521);
        if (!qcm_skin_lighting_finite(v11522)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13271 %11523
        float v11523 = v11522 * v11518;
        if (!qcm_skin_lighting_finite(v11523)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13272 %11524
        float v11524 = v11522 * v11519;
        if (!qcm_skin_lighting_finite(v11524)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13273 %11525
        float v11525 = v11522 * v11520;
        if (!qcm_skin_lighting_finite(v11525)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13274 %11526
        float v11526 = dot(float3(v5678, v5679, v5680),float3(v11523, v11524, v11525));
        if (!qcm_skin_lighting_finite(v11526)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13275 %11527
        float v11527 = v11526 * v11526;
        if (!qcm_skin_lighting_finite(v11527)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13276 %11528
        float v11528 = v11527 * asfloat(0x3f7ded29u);
        if (!qcm_skin_lighting_finite(v11528)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13277 %11529
        float v11529 = 1.000000e+00 - v11528;
        if (!qcm_skin_lighting_finite(v11529)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13278 %11530
        float v11530 = v11529 * v11529;
        if (!qcm_skin_lighting_finite(v11530)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        if (v11530==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13279 %11531
        float v11531 = asfloat(0x3b04b5ddu) / v11530;
        if (!qcm_skin_lighting_finite(v11531)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13280 %11532
        float v11532 = v11531 * v5127;
        if (!qcm_skin_lighting_finite(v11532)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13281 %11533
        float v11533 = v11532 + cd.value;
        if (!qcm_skin_lighting_finite(v11533)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        v11535=v11533;
    }
    precise float v11473 = 1.0-v11367;
    if (!qcm_skin_lighting_finite(v11473)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13286 %11536
    float v11536 = max(v11473,asfloat(0x3cf5c28fu));
    if (!qcm_skin_lighting_finite(v11536)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13287 %11537
    float v11537 = v11536 * v11536;
    if (!qcm_skin_lighting_finite(v11537)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13288 %11538
    float v11538 = dot(float3(v10876, v10877, v10878),float3(v6664, v6665, v6666));
    if (!qcm_skin_lighting_finite(v11538)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13289 %11539
    float v11539 = dot(float3(v10876, v10877, v10878),float3(v10957, v10958, v10959));
    if (!qcm_skin_lighting_finite(v11539)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13290 %11540
    float v11540 = dot(float3(v6664, v6665, v6666),float3(v10957, v10958, v10959));
    if (!qcm_skin_lighting_finite(v11540)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13291 %11541
    float v11541 = v11538 * v11538;
    if (!qcm_skin_lighting_finite(v11541)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13292 %11542
    float v11542 = v10908 - v11541;
    if (!qcm_skin_lighting_finite(v11542)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13293 %11543
    float v11543 = v11540 * v11538;
    if (!qcm_skin_lighting_finite(v11543)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13294 %11544
    float v11544 = v11543 - v11539;
    if (!qcm_skin_lighting_finite(v11544)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    if (v11542==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13295 %11545
    float v11545 = v11544 / v11542;
    if (!qcm_skin_lighting_finite(v11545)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13296 %11546
    float v11546 = max(v11545,-1.500000e+00);
    if (!qcm_skin_lighting_finite(v11546)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13297 %11547
    float v11547 = min(v11546,1.500000e+00);
    if (!qcm_skin_lighting_finite(v11547)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13298 %11548
    float v11548 = v11547 * v11547;
    if (!qcm_skin_lighting_finite(v11548)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13299 %11549
    float v11549 = v11548 * asfloat(0x3e17b41cu);
    if (!qcm_skin_lighting_finite(v11549)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13300 %11550
    float v11550 = v11549 * v11547;
    if (!qcm_skin_lighting_finite(v11550)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13301 %11551
    float v11551 = v11547 - v11550;
    if (!qcm_skin_lighting_finite(v11551)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13302 %11552
    float v11552 = v11551 * v10876;
    if (!qcm_skin_lighting_finite(v11552)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13303 %11553
    float v11553 = v11551 * v10877;
    if (!qcm_skin_lighting_finite(v11553)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13304 %11554
    float v11554 = v11551 * v10878;
    if (!qcm_skin_lighting_finite(v11554)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13305 %11555
    float v11555 = v10882 - v281;
    if (!qcm_skin_lighting_finite(v11555)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13306 %11556
    float v11556 = v11555 + v11552;
    if (!qcm_skin_lighting_finite(v11556)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13307 %11557
    float v11557 = v10883 - v283;
    if (!qcm_skin_lighting_finite(v11557)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13308 %11558
    float v11558 = v11557 + v11553;
    if (!qcm_skin_lighting_finite(v11558)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13309 %11559
    float v11559 = v10884 - v285;
    if (!qcm_skin_lighting_finite(v11559)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13310 %11560
    float v11560 = v11559 + v11554;
    if (!qcm_skin_lighting_finite(v11560)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13311 %11561
    float v11561 = dot(float3(v11556, v11558, v11560),float3(v6664, v6665, v6666));
    if (!qcm_skin_lighting_finite(v11561)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13312 %11562
    float v11562 = v11561 * v6664;
    if (!qcm_skin_lighting_finite(v11562)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13313 %11563
    float v11563 = v11561 * v6665;
    if (!qcm_skin_lighting_finite(v11563)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13314 %11564
    float v11564 = v11561 * v6666;
    if (!qcm_skin_lighting_finite(v11564)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13315 %11565
    float v11565 = v11562 - v11556;
    if (!qcm_skin_lighting_finite(v11565)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13316 %11566
    float v11566 = v11563 - v11558;
    if (!qcm_skin_lighting_finite(v11566)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13317 %11567
    float v11567 = v11564 - v11560;
    if (!qcm_skin_lighting_finite(v11567)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13318 %11568
    float v11568 = dot(float3(v11565, v11566, v11567),float3(v11565, v11566, v11567));
    if (!qcm_skin_lighting_finite(v11568)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13319 %11569
    int v11569 = asint(v11568);
    // F13320 %11570
    int v11570 = v11569 >> 1u;
    // F13321 %11571
    int v11571 = 1597463007 - v11570;
    // F13322 %11572
    float v11572 = asfloat(v11571);
    if (!qcm_skin_lighting_finite(v11572)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13323 %11573
    float v11573 = v11572 * v10880;
    if (!qcm_skin_lighting_finite(v11573)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13324 %11574
    float v11574 = dot(float3(v11556, v11558, v11560),float3(v11556, v11558, v11560));
    if (!qcm_skin_lighting_finite(v11574)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13325 %11575
    int v11575 = asint(v11574);
    // F13326 %11576
    int v11576 = v11575 >> 1u;
    // F13327 %11577
    int v11577 = 1597463007 - v11576;
    // F13328 %11578
    float v11578 = asfloat(v11577);
    if (!qcm_skin_lighting_finite(v11578)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13329 %11579
    float v11579 = v11537 + asfloat(0xba6bedfau);
    if (!qcm_skin_lighting_finite(v11579)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13330 %11580
    float v11580 = v11579 * 5.000000e+01;
    if (!qcm_skin_lighting_finite(v11580)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13331 %11581
    float v11581 = qcm_skin_lighting_sat(v11580);
    if (!qcm_skin_lighting_finite(v11581)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13332 %11582
    float v11582 = v11573 * v11573;
    if (!qcm_skin_lighting_finite(v11582)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13333 %11583
    float v11583 = v11582 + 1.250000e-01;
    if (!qcm_skin_lighting_finite(v11583)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    if (v11583<=0.0) {r.issues=qcm_skin_lighting_issue_normalization;return r;}
    // F13334 %11584
    float v11584 = rsqrt(v11583);
    if (!qcm_skin_lighting_finite(v11584)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13335 %11585
    float v11585 = v11573 * v11584;
    if (!qcm_skin_lighting_finite(v11585)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13336 %11586
    float v11586 = min(v11573,1.000000e+00);
    if (!qcm_skin_lighting_finite(v11586)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13337 %11587
    float v11587 = v11585 - v11586;
    if (!qcm_skin_lighting_finite(v11587)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13338 %11588
    float v11588 = v11587 * v11581;
    if (!qcm_skin_lighting_finite(v11588)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13339 %11589
    float v11589 = v11588 + v11586;
    if (!qcm_skin_lighting_finite(v11589)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13340 %11590
    float v11590 = v11589 * v11565;
    if (!qcm_skin_lighting_finite(v11590)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13341 %11591
    float v11591 = v11589 * v11566;
    if (!qcm_skin_lighting_finite(v11591)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13342 %11592
    float v11592 = v11589 * v11567;
    if (!qcm_skin_lighting_finite(v11592)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13343 %11593
    float v11593 = v11590 + v11556;
    if (!qcm_skin_lighting_finite(v11593)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13344 %11594
    float v11594 = v11591 + v11558;
    if (!qcm_skin_lighting_finite(v11594)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13345 %11595
    float v11595 = v11592 + v11560;
    if (!qcm_skin_lighting_finite(v11595)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13346 %11596
    float v11596 = dot(float3(v11593, v11594, v11595),float3(v11593, v11594, v11595));
    if (!qcm_skin_lighting_finite(v11596)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    if (v11596<=0.0) {r.issues=qcm_skin_lighting_issue_normalization;return r;}
    // F13347 %11597
    float v11597 = rsqrt(v11596);
    if (!qcm_skin_lighting_finite(v11597)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13348 %11598
    float v11598 = v11593 * v11597;
    if (!qcm_skin_lighting_finite(v11598)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13349 %11599
    float v11599 = v11594 * v11597;
    if (!qcm_skin_lighting_finite(v11599)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13350 %11600
    float v11600 = v11595 * v11597;
    if (!qcm_skin_lighting_finite(v11600)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13351 %11601
    float v11601 = v11598 - v673;
    if (!qcm_skin_lighting_finite(v11601)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13352 %11602
    float v11602 = v11599 - v675;
    if (!qcm_skin_lighting_finite(v11602)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13353 %11603
    float v11603 = v11600 - v677;
    if (!qcm_skin_lighting_finite(v11603)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13354 %11604
    float v11604 = dot(float3(v5678, v5679, v5680),float3(v5678, v5679, v5680));
    if (!qcm_skin_lighting_finite(v11604)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    if (v11604<=0.0) {r.issues=qcm_skin_lighting_issue_normalization;return r;}
    // F13355 %11605
    float v11605 = rsqrt(v11604);
    if (!qcm_skin_lighting_finite(v11605)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13356 %11606
    float v11606 = v11605 * v5678;
    if (!qcm_skin_lighting_finite(v11606)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13357 %11607
    float v11607 = v11605 * v5679;
    if (!qcm_skin_lighting_finite(v11607)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13358 %11608
    float v11608 = v11605 * v5680;
    if (!qcm_skin_lighting_finite(v11608)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13359 %11609
    float v11609 = dot(float3(v11601, v11602, v11603),float3(v11601, v11602, v11603));
    if (!qcm_skin_lighting_finite(v11609)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    if (v11609<=0.0) {r.issues=qcm_skin_lighting_issue_normalization;return r;}
    // F13360 %11610
    float v11610 = rsqrt(v11609);
    if (!qcm_skin_lighting_finite(v11610)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13361 %11611
    float v11611 = v11601 * v11610;
    if (!qcm_skin_lighting_finite(v11611)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13362 %11612
    float v11612 = v11602 * v11610;
    if (!qcm_skin_lighting_finite(v11612)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13363 %11613
    float v11613 = v11603 * v11610;
    if (!qcm_skin_lighting_finite(v11613)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13364 %11614
    float v11614 = dot(float3(v11606, v11607, v11608),float3(v11611, v11612, v11613));
    if (!qcm_skin_lighting_finite(v11614)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13365 %11615
    float v11615 = v11614 * v11614;
    if (!qcm_skin_lighting_finite(v11615)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13366 %11616
    float v11616 = abs(v11416);
    if (!qcm_skin_lighting_finite(v11616)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13367 %11617
    float v11617 = v11537 * v11537;
    if (!qcm_skin_lighting_finite(v11617)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    bool alternate = self_visibility!=1.0&&scene724_x!=0;
    // F13372 %11622
    float v11622 = v11615 * v11617;
    if (!qcm_skin_lighting_finite(v11622)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13373 %11623
    float v11623 = 1.000000e+00 - v11615;
    if (!qcm_skin_lighting_finite(v11623)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13374 %11624
    float v11624 = v11623 + v11622;
    if (!qcm_skin_lighting_finite(v11624)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13375 %11625
    float v11625 = 1.000000e+00 - v11617;
    if (!qcm_skin_lighting_finite(v11625)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13376 %11626
    float v11626 = v6658 * v6658;
    if (!qcm_skin_lighting_finite(v11626)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13377 %11627
    float v11627 = v11626 * v11625;
    if (!qcm_skin_lighting_finite(v11627)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13378 %11628
    float v11628 = v11627 + v11617;
    if (!qcm_skin_lighting_finite(v11628)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13379 %11629
    int v11629 = asint(v11628);
    // F13380 %11630
    int v11630 = v11629 >> 1u;
    // F13381 %11631
    int v11631 = v11630 + 532487669;
    // F13382 %11632
    float v11632 = asfloat(v11631);
    if (!qcm_skin_lighting_finite(v11632)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13383 %11633
    float v11633 = v11616 * v11632;
    if (!qcm_skin_lighting_finite(v11633)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13384 %11634
    float v11634 = v11616 * v11616;
    if (!qcm_skin_lighting_finite(v11634)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13385 %11635
    float v11635 = v11634 * v11625;
    if (!qcm_skin_lighting_finite(v11635)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13386 %11636
    float v11636 = v11635 + v11617;
    if (!qcm_skin_lighting_finite(v11636)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13387 %11637
    int v11637 = asint(v11636);
    // F13388 %11638
    int v11638 = v11637 >> 1u;
    // F13389 %11639
    int v11639 = v11638 + 532487669;
    // F13390 %11640
    float v11640 = asfloat(v11639);
    if (!qcm_skin_lighting_finite(v11640)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13391 %11641
    float v11641 = v11640 * v6658;
    if (!qcm_skin_lighting_finite(v11641)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13392 %11642
    float v11642 = v11641 + v11633;
    if (!qcm_skin_lighting_finite(v11642)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13393 %11643
    float v11643 = v11624 * v11624;
    if (!qcm_skin_lighting_finite(v11643)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    float v12011 = (float)0;
    if (!alternate) {
        // F13771 %11997
        float v11997 = v11642 * 2.000000e+00;
        if (!qcm_skin_lighting_finite(v11997)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13772 %11998
        float v11998 = v11997 * v11643;
        if (!qcm_skin_lighting_finite(v11998)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13773 %11999
        float v11999 = max(v11998,asfloat(0x00800000u));
        if (!qcm_skin_lighting_finite(v11999)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        if (v11999==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13774 %12000
        float v12000 = 1.000000e+00 / v11999;
        if (!qcm_skin_lighting_finite(v12000)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13775 %12001
        float v12001 = v12000 * v11617;
        if (!qcm_skin_lighting_finite(v12001)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        v12011=v12001;
    } else {
        precise float v6376 = self_visibility;
        // F13779 %12003
        float v12003 = v11642 * 2.000000e+00;
        if (!qcm_skin_lighting_finite(v12003)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        if (v11643==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13780 %12004
        float v12004 = 1.000000e+00 / v11643;
        if (!qcm_skin_lighting_finite(v12004)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13781 %12005
        float v12005 = max(v12003,asfloat(0x33ff8cf1u));
        if (!qcm_skin_lighting_finite(v12005)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        if (v12005==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13782 %12006
        float v12006 = 1.000000e+00 / v12005;
        if (!qcm_skin_lighting_finite(v12006)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13783 %12007
        float v12007 = v11617 * v6376;
        if (!qcm_skin_lighting_finite(v12007)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13784 %12008
        float v12008 = v12007 * v12004;
        if (!qcm_skin_lighting_finite(v12008)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13785 %12009
        float v12009 = v12008 * v12006;
        if (!qcm_skin_lighting_finite(v12009)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        v12011=v12009;
    }
    // F13790..13795: same-profile cached .7489 word affine.
    precise float v12017 = asfloat(qcm_cached_power07489_word(asuint(v11617)));
    // F13796 %12018
    float v12018 = v10880 * asfloat(0x3ec074ebu);
    if (!qcm_skin_lighting_finite(v12018)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13797 %12019
    float v12019 = v12018 * v11578;
    if (!qcm_skin_lighting_finite(v12019)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13798 %12020
    float v12020 = v12019 + v12017;
    if (!qcm_skin_lighting_finite(v12020)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    qcm_SkinLightScalar reciprocal1 = qcm_skin_lighting_rcp_bits(v12020);
    r.issues=reciprocal1.issues;if (r.issues!=0u) {return r;}
    precise float v12023 = reciprocal1.value;
    // F13802 %12024
    float v12024 = v12023 * v12017;
    if (!qcm_skin_lighting_finite(v12024)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13803 %12025
    float v12025 = v12024 * v12011;
    if (!qcm_skin_lighting_finite(v12025)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13804 %12026
    float v12026 = 1.000000e+00 - v11368;
    if (!qcm_skin_lighting_finite(v12026)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13805 %12027
    float v12027 = max(v12026,asfloat(0x3cf5c28fu));
    if (!qcm_skin_lighting_finite(v12027)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13806 %12028
    float v12028 = v12027 * v12027;
    if (!qcm_skin_lighting_finite(v12028)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13807 %12029
    float v12029 = v12028 * v12028;
    if (!qcm_skin_lighting_finite(v12029)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13808 %12030
    float v12030 = v12029 * v11615;
    if (!qcm_skin_lighting_finite(v12030)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13809 %12031
    float v12031 = v12030 + v11623;
    if (!qcm_skin_lighting_finite(v12031)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13810 %12032
    float v12032 = 1.000000e+00 - v12029;
    if (!qcm_skin_lighting_finite(v12032)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13811 %12033
    float v12033 = v11626 * v12032;
    if (!qcm_skin_lighting_finite(v12033)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13812 %12034
    float v12034 = v12033 + v12029;
    if (!qcm_skin_lighting_finite(v12034)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13813 %12035
    int v12035 = asint(v12034);
    // F13814 %12036
    int v12036 = v12035 >> 1u;
    // F13815 %12037
    int v12037 = v12036 + 532487669;
    // F13816 %12038
    float v12038 = asfloat(v12037);
    if (!qcm_skin_lighting_finite(v12038)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13817 %12039
    float v12039 = v12038 * v11616;
    if (!qcm_skin_lighting_finite(v12039)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13818 %12040
    float v12040 = v11634 * v12032;
    if (!qcm_skin_lighting_finite(v12040)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13819 %12041
    float v12041 = v12040 + v12029;
    if (!qcm_skin_lighting_finite(v12041)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13820 %12042
    int v12042 = asint(v12041);
    // F13821 %12043
    int v12043 = v12042 >> 1u;
    // F13822 %12044
    int v12044 = v12043 + 532487669;
    // F13823 %12045
    float v12045 = asfloat(v12044);
    if (!qcm_skin_lighting_finite(v12045)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13824 %12046
    float v12046 = v12045 * v6658;
    if (!qcm_skin_lighting_finite(v12046)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13825 %12047
    float v12047 = v12039 + v12046;
    if (!qcm_skin_lighting_finite(v12047)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13826 %12048
    float v12048 = v12031 * v12031;
    if (!qcm_skin_lighting_finite(v12048)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    float v12064 = (float)0;
    if (!alternate) {
        // F13830 %12050
        float v12050 = v12047 * 2.000000e+00;
        if (!qcm_skin_lighting_finite(v12050)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13831 %12051
        float v12051 = v12050 * v12048;
        if (!qcm_skin_lighting_finite(v12051)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13832 %12052
        float v12052 = max(v12051,asfloat(0x00800000u));
        if (!qcm_skin_lighting_finite(v12052)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        if (v12052==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13833 %12053
        float v12053 = 1.000000e+00 / v12052;
        if (!qcm_skin_lighting_finite(v12053)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13834 %12054
        float v12054 = v12053 * v12029;
        if (!qcm_skin_lighting_finite(v12054)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        v12064=v12054;
    } else {
        precise float v6376 = self_visibility;
        // F13838 %12056
        float v12056 = v12047 * 2.000000e+00;
        if (!qcm_skin_lighting_finite(v12056)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        if (v12048==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13839 %12057
        float v12057 = 1.000000e+00 / v12048;
        if (!qcm_skin_lighting_finite(v12057)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13840 %12058
        float v12058 = max(v12056,asfloat(0x33ff8cf1u));
        if (!qcm_skin_lighting_finite(v12058)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        if (v12058==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13841 %12059
        float v12059 = 1.000000e+00 / v12058;
        if (!qcm_skin_lighting_finite(v12059)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13842 %12060
        float v12060 = v12029 * v6376;
        if (!qcm_skin_lighting_finite(v12060)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13843 %12061
        float v12061 = v12060 * v12057;
        if (!qcm_skin_lighting_finite(v12061)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        // F13844 %12062
        float v12062 = v12061 * v12059;
        if (!qcm_skin_lighting_finite(v12062)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
        v12064=v12062;
    }
    precise float v12070 = asfloat(qcm_cached_power07489_word(asuint(v12029)));
    // F13855 %12071
    float v12071 = v12070 + v12019;
    if (!qcm_skin_lighting_finite(v12071)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    qcm_SkinLightScalar reciprocal2 = qcm_skin_lighting_rcp_bits(v12071);
    r.issues=reciprocal2.issues;if (r.issues!=0u) {return r;}
    precise float v12074 = reciprocal2.value;
    // F13859 %12075
    float v12075 = v12074 * v12070;
    if (!qcm_skin_lighting_finite(v12075)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13860 %12076
    float v12076 = v12075 * v12064;
    if (!qcm_skin_lighting_finite(v12076)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13861 %12077
    float v12077 = v12076 - v12025;
    if (!qcm_skin_lighting_finite(v12077)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13862 %12078
    float v12078 = v12077 * asfloat(0x3e19999au);
    if (!qcm_skin_lighting_finite(v12078)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13863 %12079
    float v12079 = v12078 + v12025;
    if (!qcm_skin_lighting_finite(v12079)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13864 %12080
    float v12080 = abs(v11415);
    if (!qcm_skin_lighting_finite(v12080)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13865 %12081
    float v12081 = 1.000000e+00 - v12080;
    if (!qcm_skin_lighting_finite(v12081)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    precise float v12088 = asfloat(qcm_cached_power5_word(asuint(v12081)));
    float v5681 = material.f0.x;
    float v5682 = material.f0.y;
    float v6656 = material.f0.z;
    // F13873 %12089
    float v12089 = 1.000000e+00 - v5681;
    if (!qcm_skin_lighting_finite(v12089)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13874 %12090
    float v12090 = 1.000000e+00 - v5682;
    if (!qcm_skin_lighting_finite(v12090)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13875 %12091
    float v12091 = 1.000000e+00 - v6656;
    if (!qcm_skin_lighting_finite(v12091)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13876 %12092
    float v12092 = v12088 * v12089;
    if (!qcm_skin_lighting_finite(v12092)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13877 %12093
    float v12093 = v12088 * v12090;
    if (!qcm_skin_lighting_finite(v12093)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13878 %12094
    float v12094 = v12088 * v12091;
    if (!qcm_skin_lighting_finite(v12094)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13879 %12095
    float v12095 = v12092 + v5681;
    if (!qcm_skin_lighting_finite(v12095)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13880 %12096
    float v12096 = v12093 + v5682;
    if (!qcm_skin_lighting_finite(v12096)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13881 %12097
    float v12097 = v12094 + v6656;
    if (!qcm_skin_lighting_finite(v12097)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13425 %11671
    float v11671 = v11416 * 9.843750e-01;
    if (!qcm_skin_lighting_finite(v11671)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13426 %11672
    float v11672 = v11367 * 9.843750e-01;
    if (!qcm_skin_lighting_finite(v11672)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13427 %11673
    float v11673 = v11671 + 7.812500e-03;
    if (!qcm_skin_lighting_finite(v11673)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13428 %11674
    float v11674 = v11672 + 7.812500e-03;
    if (!qcm_skin_lighting_finite(v11674)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    r.uv=float2(v11673, v11674);r.radiance=float3(v10954, v10955, v10956);r.visibility=visibility;
    r.axis2=v10908;r.radius=v10880;r.g1=v11367;r.g2=v11368;r.vh=v11415;r.raw_nl=v11416;
    r.back_nl=v11439;r.common_base=v11459;r.micro_base=v11461;r.direct_cd=v11535;r.ks=v12079;
    r.fs=float3(v12095, v12096, v12097);r.light_active=true;return r;
}
// F13429..13767: actual t31 B/A sample is consumed once, after the plan.
qcm_SkinLightMain qcm_skin_lighting_local_finish(qcm_SkinLightMaterial material, qcm_SkinLightAmbient ambient, qcm_SkinLocalPlan plan, bool sample_provided, float4 sample_rgba) {
    qcm_SkinLightMain r = (qcm_SkinLightMain)0;r.issues=material.issues|plan.issues;
    if (r.issues!=0u || !plan.light_active) {return r;}
    if (!sample_provided) {r.issues=qcm_skin_lighting_issue_missing_input;return r;}
    r.issues|=ambient.issues;
    if (!qcm_skin_lighting_finite(sample_rgba.z)||!qcm_skin_lighting_finite(sample_rgba.w)||
       !qcm_skin_lighting_finite(ambient.multiscatter)) {r.issues|=qcm_skin_lighting_issue_nonfinite;}
    if (r.issues!=0u) {return r;}
    float v11676 = sample_rgba.z;
    float v11677 = sample_rgba.w;
    float v5681 = material.f0.x;
    float v5682 = material.f0.y;
    float v6656 = material.f0.z;
    // F13432 %11678
    float v11678 = v11676 * v5681;
    if (!qcm_skin_lighting_finite(v11678)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13433 %11679
    float v11679 = v11676 * v5682;
    if (!qcm_skin_lighting_finite(v11679)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13434 %11680
    float v11680 = v11676 * v6656;
    if (!qcm_skin_lighting_finite(v11680)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13435 %11681
    float v11681 = v11678 + v11677;
    if (!qcm_skin_lighting_finite(v11681)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13436 %11682
    float v11682 = v11679 + v11677;
    if (!qcm_skin_lighting_finite(v11682)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13437 %11683
    float v11683 = v11680 + v11677;
    if (!qcm_skin_lighting_finite(v11683)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    float v11708 = v11681;
    float v11709 = v11682;
    float v11710 = v11683;
    // F13469 %11711
    float v11711 = max(v11709,v11710);
    if (!qcm_skin_lighting_finite(v11711)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13470 %11712
    float v11712 = max(v11708,v11711);
    if (!qcm_skin_lighting_finite(v11712)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13471 %11713
    float v11713 = 1.000000e+00 - v11712;
    if (!qcm_skin_lighting_finite(v11713)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    qcm_SkinCachedNumericResult h_kernel = qcm_skin_cached_fresnel_word(asuint(1.0-plan.vh),asuint(material.h_material));
    if (h_kernel.issues!=0u) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    precise float v11725 = asfloat(h_kernel.value_word);
    float v5687 = material.h_amount;
    float v2572 = material.h_rgb.x;
    float v2573 = material.h_rgb.y;
    float v2574 = material.h_rgb.z;
    float v11668 = plan.fs.x;
    float v11669 = plan.fs.y;
    float v11670 = plan.fs.z;
    // F13484 %11726
    float v11726 = v11725 * v5687;
    if (!qcm_skin_lighting_finite(v11726)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13485 %11727
    float v11727 = v11726 * v2572;
    if (!qcm_skin_lighting_finite(v11727)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13486 %11728
    float v11728 = v11726 * v2573;
    if (!qcm_skin_lighting_finite(v11728)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13487 %11729
    float v11729 = v11726 * v2574;
    if (!qcm_skin_lighting_finite(v11729)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13488 %11730
    float v11730 = 1.000000e+00 - v11726;
    if (!qcm_skin_lighting_finite(v11730)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13489 %11731
    float v11731 = v11730 * v11668;
    if (!qcm_skin_lighting_finite(v11731)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13490 %11732
    float v11732 = v11730 * v11669;
    if (!qcm_skin_lighting_finite(v11732)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13491 %11733
    float v11733 = v11730 * v11670;
    if (!qcm_skin_lighting_finite(v11733)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    float v11881 = 1.0;
    float v11882 = 0.0;
    float v11883 = 1.0;
    float v11904 = material.back_transmission.x;
    float v11905 = material.back_transmission.y;
    float v11906 = material.back_transmission.z;
    float v11459 = plan.common_base;
    float v11439 = plan.back_nl;
    float v11461 = plan.micro_base;
    float v11535 = plan.direct_cd;
    float v12079 = plan.ks;
    float v10084 = ambient.multiscatter;
    float v10908 = plan.axis2;
    float v10880 = plan.radius;
    float v11364 = plan.visibility.x;
    float v11365 = plan.visibility.y;
    float v11366 = plan.visibility.z;
    float v10954 = plan.radiance.x;
    float v10955 = plan.radiance.y;
    float v10956 = plan.radiance.z;
    float v3733 = material.coverage;
    // F13679 %11907
    float v11907 = v11459 * v11439;
    if (!qcm_skin_lighting_finite(v11907)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13680 %11908
    float v11908 = v11907 * v11883;
    if (!qcm_skin_lighting_finite(v11908)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13681 %11909
    float v11909 = v11904 * v11908;
    if (!qcm_skin_lighting_finite(v11909)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13682 %11910
    float v11910 = v11905 * v11908;
    if (!qcm_skin_lighting_finite(v11910)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13683 %11911
    float v11911 = v11906 * v11908;
    if (!qcm_skin_lighting_finite(v11911)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13684 %11912
    float v11912 = v11909 * v11881;
    if (!qcm_skin_lighting_finite(v11912)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13685 %11913
    float v11913 = v11910 * v11881;
    if (!qcm_skin_lighting_finite(v11913)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13686 %11914
    float v11914 = v11911 * v11881;
    if (!qcm_skin_lighting_finite(v11914)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13687 %11915
    float v11915 = v11909 * v11882;
    if (!qcm_skin_lighting_finite(v11915)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13688 %11916
    float v11916 = v11910 * v11882;
    if (!qcm_skin_lighting_finite(v11916)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13689 %11917
    float v11917 = v11911 * v11882;
    if (!qcm_skin_lighting_finite(v11917)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13690 %11918
    float v11918 = v11713 * v11461;
    if (!qcm_skin_lighting_finite(v11918)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13691 %11919
    float v11919 = v11918 * v11730;
    if (!qcm_skin_lighting_finite(v11919)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13692 %11920
    float v11920 = v11919 * v11535;
    if (!qcm_skin_lighting_finite(v11920)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13693 %11921
    float v11921 = v11919 * v11535;
    if (!qcm_skin_lighting_finite(v11921)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13694 %11922
    float v11922 = v11919 * v11535;
    if (!qcm_skin_lighting_finite(v11922)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13695 %11923
    float v11923 = v11912 + v11920;
    if (!qcm_skin_lighting_finite(v11923)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13696 %11924
    float v11924 = v11913 + v11921;
    if (!qcm_skin_lighting_finite(v11924)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13697 %11925
    float v11925 = v11914 + v11922;
    if (!qcm_skin_lighting_finite(v11925)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13698 %11926
    float v11926 = v11731 * v12079;
    if (!qcm_skin_lighting_finite(v11926)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13699 %11927
    float v11927 = v11732 * v12079;
    if (!qcm_skin_lighting_finite(v11927)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13700 %11928
    float v11928 = v11733 * v12079;
    if (!qcm_skin_lighting_finite(v11928)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13701 %11929
    float v11929 = v10084 * v5681;
    if (!qcm_skin_lighting_finite(v11929)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13702 %11930
    float v11930 = v11929 * v11926;
    if (!qcm_skin_lighting_finite(v11930)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13703 %11931
    float v11931 = v10084 * v5682;
    if (!qcm_skin_lighting_finite(v11931)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13704 %11932
    float v11932 = v11931 * v11927;
    if (!qcm_skin_lighting_finite(v11932)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13705 %11933
    float v11933 = v10084 * v6656;
    if (!qcm_skin_lighting_finite(v11933)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13706 %11934
    float v11934 = v11933 * v11928;
    if (!qcm_skin_lighting_finite(v11934)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13707 %11935
    float v11935 = v11926 + v11727;
    if (!qcm_skin_lighting_finite(v11935)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13708 %11936
    float v11936 = v11935 + v11930;
    if (!qcm_skin_lighting_finite(v11936)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13709 %11937
    float v11937 = v11927 + v11728;
    if (!qcm_skin_lighting_finite(v11937)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13710 %11938
    float v11938 = v11937 + v11932;
    if (!qcm_skin_lighting_finite(v11938)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13711 %11939
    float v11939 = v11928 + v11729;
    if (!qcm_skin_lighting_finite(v11939)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13712 %11940
    float v11940 = v11939 + v11934;
    if (!qcm_skin_lighting_finite(v11940)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13713 %11941
    float v11941 = v11936 * v11461;
    if (!qcm_skin_lighting_finite(v11941)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13714 %11942
    float v11942 = v11938 * v11461;
    if (!qcm_skin_lighting_finite(v11942)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13715 %11943
    float v11943 = v11940 * v11461;
    if (!qcm_skin_lighting_finite(v11943)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    if (v10908<0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13716 %11944
    float v11944 = sqrt(v10908);
    if (!qcm_skin_lighting_finite(v11944)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13717 %11945
    float v11945 = v11944 + v10880;
    if (!qcm_skin_lighting_finite(v11945)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    if (v11945==0.0) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13718 %11946
    float v11946 = v10880 / v11945;
    if (!qcm_skin_lighting_finite(v11946)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13719 %11947
    float v11947 = min(v11923,v11946);
    if (!qcm_skin_lighting_finite(v11947)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13720 %11948
    float v11948 = min(v11924,v11946);
    if (!qcm_skin_lighting_finite(v11948)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13721 %11949
    float v11949 = min(v11925,v11946);
    if (!qcm_skin_lighting_finite(v11949)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13722 %11950
    float v11950 = v11731 + v11727;
    if (!qcm_skin_lighting_finite(v11950)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13723 %11951
    float v11951 = v11732 + v11728;
    if (!qcm_skin_lighting_finite(v11951)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13724 %11952
    float v11952 = v11733 + v11729;
    if (!qcm_skin_lighting_finite(v11952)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13725 %11953
    float v11953 = qcm_skin_lighting_sat(v11950);
    if (!qcm_skin_lighting_finite(v11953)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13726 %11954
    float v11954 = qcm_skin_lighting_sat(v11951);
    if (!qcm_skin_lighting_finite(v11954)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13727 %11955
    float v11955 = qcm_skin_lighting_sat(v11952);
    if (!qcm_skin_lighting_finite(v11955)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13728 %11956
    float v11956 = v11953 * v11946;
    if (!qcm_skin_lighting_finite(v11956)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13729 %11957
    float v11957 = v11954 * v11946;
    if (!qcm_skin_lighting_finite(v11957)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13730 %11958
    float v11958 = v11955 * v11946;
    if (!qcm_skin_lighting_finite(v11958)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13731 %11959
    float v11959 = min(v11941,v11956);
    if (!qcm_skin_lighting_finite(v11959)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13732 %11960
    float v11960 = min(v11942,v11957);
    if (!qcm_skin_lighting_finite(v11960)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13733 %11961
    float v11961 = min(v11943,v11958);
    if (!qcm_skin_lighting_finite(v11961)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13734 %11962
    float v11962 = v11946 * v11883;
    if (!qcm_skin_lighting_finite(v11962)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13735 %11963
    float v11963 = min(v11915,v11962);
    if (!qcm_skin_lighting_finite(v11963)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13736 %11964
    float v11964 = min(v11916,v11962);
    if (!qcm_skin_lighting_finite(v11964)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13737 %11965
    float v11965 = min(v11917,v11962);
    if (!qcm_skin_lighting_finite(v11965)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13738 %11966
    float v11966 = v11963 + v11959;
    if (!qcm_skin_lighting_finite(v11966)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13739 %11967
    float v11967 = v11964 + v11960;
    if (!qcm_skin_lighting_finite(v11967)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13740 %11968
    float v11968 = v11965 + v11961;
    if (!qcm_skin_lighting_finite(v11968)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13741 %11969
    float v11969 = v11364 * v10954;
    if (!qcm_skin_lighting_finite(v11969)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13742 %11970
    float v11970 = v11365 * v10955;
    if (!qcm_skin_lighting_finite(v11970)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13743 %11971
    float v11971 = v11366 * v10956;
    if (!qcm_skin_lighting_finite(v11971)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13744 %11972
    float v11972 = v11947 * v11969;
    if (!qcm_skin_lighting_finite(v11972)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13745 %11973
    float v11973 = v11948 * v11970;
    if (!qcm_skin_lighting_finite(v11973)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13746 %11974
    float v11974 = v11949 * v11971;
    if (!qcm_skin_lighting_finite(v11974)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13747 %11975
    float v11975 = min(v11972,3.225500e+04);
    if (!qcm_skin_lighting_finite(v11975)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13748 %11976
    float v11976 = min(v11973,3.225500e+04);
    if (!qcm_skin_lighting_finite(v11976)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13749 %11977
    float v11977 = min(v11974,3.225500e+04);
    if (!qcm_skin_lighting_finite(v11977)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13750 %11978
    float v11978 = v11966 * v11969;
    if (!qcm_skin_lighting_finite(v11978)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13751 %11979
    float v11979 = v11967 * v11970;
    if (!qcm_skin_lighting_finite(v11979)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13752 %11980
    float v11980 = v11968 * v11971;
    if (!qcm_skin_lighting_finite(v11980)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13753 %11981
    float v11981 = min(v11978,3.225500e+04);
    if (!qcm_skin_lighting_finite(v11981)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13754 %11982
    float v11982 = min(v11979,3.225500e+04);
    if (!qcm_skin_lighting_finite(v11982)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13755 %11983
    float v11983 = min(v11980,3.225500e+04);
    if (!qcm_skin_lighting_finite(v11983)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13756 %11984
    float v11984 = v11975 * v3733;
    if (!qcm_skin_lighting_finite(v11984)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13757 %11985
    float v11985 = v11976 * v3733;
    if (!qcm_skin_lighting_finite(v11985)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13758 %11986
    float v11986 = v11977 * v3733;
    if (!qcm_skin_lighting_finite(v11986)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13762 %11990
    float v11990 = v11981 * v3733;
    if (!qcm_skin_lighting_finite(v11990)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13763 %11991
    float v11991 = v11982 * v3733;
    if (!qcm_skin_lighting_finite(v11991)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    // F13764 %11992
    float v11992 = v11983 * v3733;
    if (!qcm_skin_lighting_finite(v11992)) {r.issues=qcm_skin_lighting_issue_numeric_domain;return r;}
    r.diffuse=float3(v11984, v11985, v11986);r.specular=float3(v11990, v11991, v11992);
    r.light_active=true;return r;
}
// F13759..13765, local delta + existing accumulator; legal skipped rows keep
// the old accumulator without adding computed zeros.
qcm_SkinLightResponse qcm_skin_lighting_local_add(qcm_SkinLightResponse previous, qcm_SkinLightMain local) {
    qcm_SkinLightResponse r = previous;r.issues|=local.issues;if (r.issues!=0u||!local.light_active) {return r;}
    r.diffuse=local.diffuse+previous.diffuse;r.specular=local.specular+previous.specular;
    if (!qcm_skin_lighting_finite3(r.diffuse)||!qcm_skin_lighting_finite3(r.specular)) {r.issues=qcm_skin_lighting_issue_numeric_domain;}
    return r;
}
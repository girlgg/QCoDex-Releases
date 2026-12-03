// Native thin-surface accumulation and resolve; namespace qcm_.
// Material formula only: original 7af1abb6 producer and f1fcfadbaa13 resolve.
// Scene depth, VBT integral, water attenuation, lighting and coverage are inputs.
// S/R/H must be accumulated independently per sample, before this resolve.

struct qcm_OitAccumulation {
    float4 color;
    float3 auxiliary;
};

struct qcm_OitResolve {
    float3 source;
    float3 transmittance;
};

float qcm_oit_luma601(float3 value) {
    return dot(value, float3(0.29899999499320984, 0.5870000123977661, 0.11400000005960464));
}

float2 qcm_oit_brdf_uv(float ndv, float filtered_smoothness) {
    return float2(ndv, filtered_smoothness) * 0.984375 + ((float2)(0.0078125));
}

/** @brief 原薄膜 RGB 数值修正；调用方保留自己的基础 Fresnel/积分能量与加法顺序。 */
float3 qcm_oit_film_delta(float3 reflectance_rgb, float3 sampled_film) {
    return (4.0 * reflectance_rgb) * (((float3)(1.0)) - reflectance_rgb)
        * (sampled_film - ((float3)(0.5)));
}

// The no-film path intentionally has no additional saturate.
float3 qcm_oit_specular_energy(float2 brdf_rg, float3 reflectance_rgb, float thin_film_parameter, float3 sampled_film) {
    precise float3 energy = brdf_rg.x * reflectance_rgb + ((float3)(brdf_rg.y));
    if (thin_film_parameter > 0.0) {
        energy = clamp(energy + (4.0 * reflectance_rgb) * (((float3)(1.0)) - reflectance_rgb) * (sampled_film - ((float3)(0.5))), ((float3)(0.0)), ((float3)(1.0)));
    }
    return energy;
}

// PS7959-7998. The caller supplies the signed geometric normal, distinct
// from the final material normal used by the energy lookup's N.V.
struct qcm_OitFilteredMaterial {
    float roughness;
    uint filtered_smoothness_word;
};
qcm_OitFilteredMaterial qcm_OitFilteredMaterial_make(float roughness, uint filtered_smoothness_word) { qcm_OitFilteredMaterial result_struct = {roughness, filtered_smoothness_word}; return result_struct; }

qcm_OitFilteredMaterial qcm_oit_filtered_material(float smoothness, float3 geometric_normal, float derivative_scale) {
    precise float3 n = normalize(geometric_normal);
    precise float k = derivative_scale * 0.3535533845424652;
    precise float3 probe_normal = normalize(n + k * (abs(ddx_coarse(n)) + abs(ddy_coarse(n))));
    precise float q = max(1.0 - smoothness, 0.029999999329447746);
    precise float q2 = q * q;
    precise float raw = max(q2 * q2 - 0.013571701943874359 * (dot(probe_normal, n) - 1.0), 0.0);
    precise float roughness = exp2(log2(raw) * 0.25);
    // Own source %6711 -> %6712. This is the current preview producer's word,
    // not an original quad/MUFU/cached-word capture.
    precise float filtered_smoothness = 1.0 - roughness;
    return qcm_OitFilteredMaterial_make(roughness, asuint(filtered_smoothness));
}

// Preserve the existing private roughness API. New coherent callers consume
// both values from qcm_oit_filtered_material instead of reconstructing either.
float qcm_oit_filtered_roughness(float smoothness, float3 geometric_normal, float derivative_scale) {
    return qcm_oit_filtered_material(smoothness, geometric_normal, derivative_scale).roughness;
}

// Current PS default fade branch, after the renderer/depth bridge restores
// compatible depth quantities in native units. No projection is guessed here.
float qcm_oit_depth_fade(float scene_depth, float surface_depth, float inverse_depth_width) {
    return clamp(min(scene_depth - surface_depth, 3.4028234663852886e38) * inverse_depth_width, 0.0, 1.0);
}

// Original instance branch. Inputs must avoid its undefined zero-denominator
// configurations; the material/instance adapter owns that input obligation.
float qcm_oit_instance_coverage(float layer_weight, float instance_coverage, bool soft_transition, float threshold, float scale) {
    if (!soft_transition) {
        return instance_coverage * layer_weight;
    }
    precise float x = clamp(instance_coverage * (1.0 + threshold) - threshold, 0.0, 1.0);
    precise float v = clamp(layer_weight * scale, 0.0, 1.0);
    precise float hi = clamp(1.0 + threshold - x, 0.0, 1.0);
    precise float lo = clamp(1.0 - threshold - x, 0.0, 1.0);
    precise float u = clamp((v - lo) / (hi - lo), 0.0, 1.0);
    return (u * u) * (3.0 - 2.0 * u);
}

// Both producers apply coverage twice. Their energy terms differ.
// These are material-local base opacities, before the native runtime override.
float qcm_oit_prepass_opacity(float coverage, float3 angular_transmission) {
    precise float3 first = ((float3)(1.0)) + coverage * (angular_transmission - ((float3)(1.0)));
    precise float3 second = ((float3)(1.0)) + coverage * (first - ((float3)(1.0)));
    return 1.0 - dot(second, ((float3)(1.0 / 3.0)));
}

float qcm_oit_lit_opacity(float coverage, float3 angular_transmission, float3 specular_energy, float additional_energy) {
    precise float energy = 1.0 - max(specular_energy.x, max(specular_energy.y, specular_energy.z));
    precise float attenuation = (1.0 - additional_energy) * energy;
    precise float3 first = ((float3)(1.0)) + coverage * (attenuation * angular_transmission - ((float3)(1.0)));
    precise float3 second = ((float3)(1.0)) + coverage * (first - ((float3)(1.0)));
    return 1.0 - dot(second, ((float3)(1.0 / 3.0)));
}

qcm_OitAccumulation qcm_oit_accumulate(float3 lit_radiance, float3 terminal_transmittance, float opacity, bool suppress_color) {
    precise float3 color = terminal_transmittance * lit_radiance;
    qcm_OitAccumulation result = (qcm_OitAccumulation)0;
    result.color = float4(select(suppress_color, ((float3)(0.0)), min(color, ((float3)(32255.0)))), min(opacity, 32255.0));
    // The low-opacity term uses the unsuppressed and unclipped radiance.
    precise float low_opacity_luma = 0.0;
    if (opacity <= 0.00006103515625) {
        low_opacity_luma = qcm_oit_luma601(color);
    }
    result.auxiliary = float3(dot(terminal_transmittance, float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023)) * opacity, log2(1.0 - opacity * 0.99993896484375) * -0.6931471824645996, low_opacity_luma);
    return result;
}

/** @brief 原光学 RGB 覆盖率尾段；first 是各自已形成的首轮覆盖值。 */
float3 qcm_oit_covered_opacity_rgb(float coverage, float3 first) {
    precise float3 shifted = first - 1.0;
    precise float red_product = shifted.r * coverage;
    precise float negative_coverage = -coverage;
    return float3(-red_product, shifted.g * negative_coverage, shifted.b * negative_coverage);
}

/** @brief 原准备 RGB 覆盖率；保留自身负乘积顺序，不经标量平均恢复分量。 */
float3 qcm_oit_prepass_opacity_rgb(float coverage, float3 angular_transmission) {
    precise float3 first = 1.0 + coverage * (angular_transmission - 1.0);
    return qcm_oit_covered_opacity_rgb(coverage,first);
}

/** @brief 原照明 RGB 覆盖率；能量输入沿各自原程序形成，不把 RGB 输出换为平均 Alpha。 */
float3 qcm_oit_lit_opacity_rgb(float coverage, float3 angular_transmission,
    float3 specular_energy, float additional_energy) {
    precise float energy = 1.0 - max(specular_energy.x, max(specular_energy.y, specular_energy.z));
    precise float attenuation = (1.0 - additional_energy) * energy;
    return qcm_oit_prepass_opacity_rgb(coverage, attenuation * angular_transmission);
}

struct qcm_OitChromaticAccumulation {
    float4 color;
    float3 auxiliary;
    float3 chroma;
};

/** @brief 自身 RGB 光学累积的三个 MRT；所有分支参数均为调用方已声明输入。
 * @param[in] response_sum 原重平衡分支的三分量和，仅该分支启用时消费。
 * @note 原分类、帧选择和重平衡不是材质默认值；工作台 caller 明确声明自己的编码约定。
 */
qcm_OitChromaticAccumulation qcm_oit_accumulate_chromatic(float3 lit_radiance,
    float3 terminal_transmittance, float3 opacity, float response_sum,
    bool skip_chroma, bool chroma_enabled, bool normalize_chroma, bool rebalance_chroma,
    bool suppress_color) {
    precise float3 color = terminal_transmittance * lit_radiance;
    precise float alpha = qcm_oit_luma601(opacity);
    precise float low_opacity_luma = 0.0;
    if (alpha <= asfloat(0x38800000u)) { low_opacity_luma = qcm_oit_luma601(color); }
    precise float logarithm = log2(1.0 - alpha * asfloat(0x3f7ffc00u));
    precise float negative_depth = logarithm * asfloat(0x3f317218u);
    precise float depth = -negative_depth;
    precise float3 optical = 0.0;
    if (!skip_chroma && chroma_enabled) {
        precise float3 rgb_logarithm = log2(1.0 - opacity * asfloat(0x3f7ffc00u));
        optical = rgb_logarithm * asfloat(0xbf317218u);
        if (rebalance_chroma) {
            precise float scale = response_sum * asfloat(0x3e6c9820u);
            precise float3 weighted = terminal_transmittance * scale;
            optical = weighted * (logarithm - rgb_logarithm) - negative_depth;
        }
        if (normalize_chroma && negative_depth < -0.0) {
            precise float3 transmitted = saturate(exp2(optical * asfloat(0xbfb8aa3bu)));
            precise float luminance = qcm_oit_luma601(transmitted);
            precise float inverse_luminance = luminance > 0.0 ? 1.0 / luminance : 1.0;
            transmitted *= inverse_luminance;
            color /= transmitted;
        }
        depth = 0.0;
    }
    qcm_OitChromaticAccumulation result;
    result.color = float4(select(suppress_color, 0.0, min(color, 32255.0)), 0.0);
    result.auxiliary = float3(dot(terminal_transmittance,
        float3(asfloat(0x3e59b3d0u),asfloat(0x3f371759u),asfloat(0x3d93dd98u))) * alpha,
        depth, low_opacity_luma);
    result.chroma = optical;
    return result;
}

// f1fc final algebra, after its scene-selected sample/reconstruction joins.
// Chroma is an explicit accumulated input; the 7af producer does not write it.
// Fixed-function composition is source + transmittance * destination RGB.
qcm_OitResolve qcm_oit_resolve(float3 color, float3 auxiliary, float3 chroma_optical, bool chroma_enabled, bool normalize_chroma) {
    precise float scalar_transmittance = clamp((exp2(-1.4426950216293335 * auxiliary.y) - 0.003921568859368563) * 1.003937005996704, 0.0, 1.0);
    precise float3 chroma_transmittance = ((float3)(1.0));
    if (chroma_enabled) {
        chroma_transmittance = clamp(exp2(-1.4426950216293335 * chroma_optical), ((float3)(0.0)), ((float3)(1.0)));
    }
    precise float3 chroma_scale = ((float3)(1.0));
    if (chroma_enabled && normalize_chroma) {
        chroma_scale = chroma_transmittance;
        precise float chroma_luma = qcm_oit_luma601(chroma_transmittance);
        if (chroma_luma > 0.0) {
            chroma_scale /= chroma_luma;
        }
    }
    precise float3 transmittance = scalar_transmittance * chroma_transmittance;
    precise float u = clamp(254.99998474121094 * auxiliary.x, 0.0, 1.0);
    precise float weight = u * u * (3.0 - 2.0 * u);
    precise float normalization = 1.0;
    if (auxiliary.x != 0.0) {
        normalization += weight * (1.0 / auxiliary.x - 1.0);
    }
    precise float f = normalization * weight * (1.0 - qcm_oit_luma601(transmittance));
    precise float b = (f - 1.0) * weight;
    precise float low_opacity_fraction = 0.0;
    precise float color_luma = qcm_oit_luma601(color);
    if (color_luma > 0.00006103515625) {
        low_opacity_fraction = clamp(auxiliary.z / color_luma, 0.0, 1.0);
    }
    qcm_OitResolve result = (qcm_OitResolve)0;
    result.source = color * chroma_scale * (1.0 + b - low_opacity_fraction * b);
    result.transmittance = transmittance;
    return result;
}

// requires: qcm_thin_width_word
// FF25 PS7af1abb6 pure material lighting, h=0 / thinFilm=0.
// Original PS DXBC SHA256:
// 7af1abb6a9f1c35f5e36f1f5745509bfbcdb1b8c880c388e8c05a6cfe261f2b1
// No resources, scene defaults, renderer globals or sampling operations.
// Source line numbers identify the unchanged original DXIL dump.
//
// Domain contract: finite source inputs; every normalized vector must be
// nonzero. N is the native final mapped normal. Only N used by the specular
// distribution is normalized again. L is passed unchanged, as in the source.
// Native signed integer arithmetic also requires no overflow. These formulas
// do not promise a native result for every finite caller parameter range.
//
// Fixed bit-power kernels use qcm_cached_numeric: original cached SM120
// I2FP.RN -> FFMA.FTZ -> F2I.FTZ.TRUNC.NTZ -> reinterpret -> original optional
// FADD.FTZ.SAT. Their integer implementation reproduces the explicit cached
// profile by compiler-backed static inference, including conversion bounds;
// it is not historical GPU measurement or a universal DXIL overflow rule.
// Apart from the checked main width tuple, preceding/later floating operations
// retain their backend/input domain. Do not replace the kernels with pow fits or clamp
// original dot/input expressions. The unsaturated .7489 result preserves its
// exceptional word domain; callers must establish their applicable domain.

struct qcm_ThinEnergy {
    float3 specular;
    float remainder;
    float multiscatter;
};
qcm_ThinEnergy qcm_ThinEnergy_make(float3 specular, float remainder, float multiscatter) { qcm_ThinEnergy result_struct = {specular, remainder, multiscatter}; return result_struct; }

// Native accumulators: diffuse is colored by final material albedo only at
// the final material multiplication. Specular also contains native additive
// sources. Both outputs of environment/apply_light already include coverage.
struct qcm_ThinLightingResponse {
    float3 diffuse;
    float3 specular;
};
qcm_ThinLightingResponse qcm_ThinLightingResponse_make(float3 diffuse, float3 specular) { qcm_ThinLightingResponse result_struct = {diffuse, specular}; return result_struct; }

float qcm_thin_sat(float x) {
    return clamp(x, 0.0, 1.0);
}

float qcm_thin_native_sqrt(float x) {
    // PS11330-11333 / 14620-14631: signed arithmetic shift.
    return asfloat((asint(x) >> 1u) + 532487669);
}

float qcm_thin_native_rcp(float x) {
    // PS14472-14474 / 14811-14813.
    return asfloat(2129859010 - asint(x));
}

float qcm_thin_native_pow5(float x) {
    // PS14498-14504, exact cached fixed-affine word profile.
    return qcm_cached_power5(x);
}

float qcm_thin_native_pow075(float x) {
    // PS14803-14808: 0x3f3fb98c / 0x4d7f13e2.
    return qcm_cached_power07489(x);
}

float3 qcm_thin_native_fresnel(float vh, float3 f_material) {
    // PS14816-14833. Native exponent-fit coefficient is 3.4, not pow5.
    precise float input = 1.0 - abs(vh);
    precise float fraction = qcm_cached_fresnel3p4(input);
    return f_material + (((float3)(1.0)) - f_material) * fraction;
}

float3 qcm_thin_reflectance(float m, float3 final_color) {
    // PS5108-5128. m is the native decoded reflectance scalar, not roughness.
    precise float weight = qcm_thin_sat(m - 0.10000000149011612) * 1.1111111640930176;
    precise float base = min(m, 0.10000000149011612);
    return clamp(final_color * weight + ((float3)(base)), ((float3)(0.0)), ((float3)(1.0)));
}

float3 qcm_thin_reflection(float3 n, float3 v) {
    // PS8046-8053. Preserve N; the source does not normalize R afterward.
    precise float3 incoming = -v;
    return incoming - (2.0 * dot(incoming, n)) * n;
}

float2 qcm_thin_view_lut_uv(float nv, float roughness) {
    // Nv is already saturate(dot(N,V)); PS8293-8297.
    return float2(nv * 0.984375 + 0.0078125, (1.0 - roughness) * 0.984375 + 0.0078125);
}

float2 qcm_thin_light_lut_uv(float raw_nl, float effective_smoothness) {
    // PS14666-14670. raw_nl is deliberately not saturated before sampling.
    // The original clamp SamplerState handles texture coordinates outside [0,1].
    return float2(raw_nl * 0.984375 + 0.0078125, effective_smoothness * 0.984375 + 0.0078125);
}

qcm_ThinEnergy qcm_thin_energy(float2 ab, float3 f_material) {
    // PS8300-8346 no-film branch. No additional specEnergy saturate.
    precise float3 energy = ab.x * f_material + ((float3)(ab.y));
    precise float remainder = 1.0 - max(energy.x, max(energy.y, energy.z));
    precise float multiscatter = 1.0 / (ab.x + ab.y) - 1.0;
    return qcm_ThinEnergy_make(energy, remainder, multiscatter);
}

float2 qcm_thin_environment_diffuse(float nv, float roughness, float diffuse_bias, float extra_lobe) {
    // PS11327-11373. Return native base response and independent extra lobe.
    precise float x = nv * 0.5 + 0.5;
    precise float root = qcm_thin_native_sqrt(x);
    precise float r2 = roughness * roughness;
    precise float shape = max(1.25 - roughness * 1.600000023841858,
        0.550000011920929 - roughness * 0.20000000298023224);
    precise float term0 = (min(4.0 * r2, 1.0) + root) * shape;
    precise float term1 = term0 / (root + 0.02500000037252903);
    precise float term = term1 * x;
    precise float base = (1.0 - qcm_thin_native_pow5(1.0 - nv)) * 1.0499999523162842;
    precise float result = (base + r2 * 0.3799999952316284) + (term - base) * roughness;
    precise float biased = result + (1.0 - result) * diffuse_bias;
    precise float extra = 0.0;
    if (extra_lobe > 0.0) {
        extra = ((nv * 0.8869420289993286 + 0.03344950079917908) * nv
            + 0.018632199615240097) * extra_lobe;
    }
    return float2(biased, extra);
}

qcm_ThinLightingResponse qcm_thin_environment_response(float nv, float roughness, float3 f_material, qcm_ThinEnergy view_energy, float diffuse_bias, float extra_lobe, float coverage, float3 reflected_radiance, float3 native_diffuse_input, float3 diffuse_weight, float3 diffuse_fill, float3 native_additive_rgb) {
    // PS11427-11495 with h=0. native_diffuse_input is %6982..84, which
    // already contains native probe/material/SELFVIS projection; it is not
    // arbitrary unmodified ambient RGB. Caller supplies it explicitly.
    precise float2 lobes = qcm_thin_environment_diffuse(nv, roughness, diffuse_bias, extra_lobe);
    precise float3 coefficient = lobes.x * diffuse_weight + ((float3)(lobes.y));
    precise float3 diffuse = (coefficient * native_diffuse_input * view_energy.remainder
        + diffuse_fill) * coverage;
    precise float3 reflected = reflected_radiance * view_energy.specular;
    precise float3 multi = ((float3)(1.0)) + view_energy.multiscatter * f_material;
    precise float3 specular = (native_additive_rgb + reflected * multi) * coverage;
    return qcm_ThinLightingResponse_make(diffuse, specular);
}

qcm_ThinLightingResponse qcm_thin_main_response(float3 n, float3 v, float3 l, qcm_ThinWidthWordResult width_tuple, float3 f_material, float side_b, float diffuse_bias, float extra_lobe, float cap_threshold, float transverse_coefficient, float selfvis_normalization, bool alternate_normalization, float view_multiscatter, float2 light_ab) {
    // PS14459-14835. Pure coefficient response before incident RGB/coverage.
    // Caller must pass the same checked success/issues0 width tuple used for
    // the main LUT UV. Its endpoint words are supplied/current-preview values,
    // not an original game quad/MUFU/GPU capture. L and cap remain independent.
    precise float3 h0 = normalize(l + v);
    precise float vh = dot(v, h0);
    precise float raw_nl = dot(l, n);
    precise float nl = qcm_thin_sat(raw_nl);
    precise float raw_nv = dot(n, v);
    precise float nv = qcm_thin_sat(raw_nv);
    precise float abs_nv = abs(raw_nv);
    precise float nh0 = abs(dot(n, h0));
    precise float micro = nl * qcm_thin_sat((nl * nl) * qcm_thin_native_rcp(1.0 - side_b));
    precise float q = asfloat(width_tuple.q_word);
    precise float q2 = q * q;
    precise float shape = max(1.25 - q * 1.600000023841858,
        0.550000011920929 - q * 0.20000000298023224);
    precise float term0 = (min(4.0 * q2, 1.0) + nh0) * shape;
    precise float term1 = term0 / (nh0 + 0.02500000037252903);
    precise float term = (vh * vh) * term1;
    precise float base_l = (1.0 - qcm_thin_native_pow5(1.0 - raw_nl)) * 1.0499999523162842;
    precise float base = base_l * (1.0 - qcm_thin_native_pow5(0.9999899864196777 - abs_nv));
    precise float diffuse0 = (base + q2 * 0.3799999952316284) + (term - base) * q;
    precise float diffuse = diffuse0 + (1.0 - diffuse0) * diffuse_bias;
    precise float3 reflected_direction = qcm_thin_reflection(n, v);
    if (extra_lobe > 0.0) {
        precise float3 extra_h = normalize(l + reflected_direction);
        precise float extra_nh = dot(n, extra_h);
        precise float denominator = 1.0 - (extra_nh * extra_nh) * 0.9919000267982483;
        diffuse += (0.002025000052526593 / (denominator * denominator)) * extra_lobe;
    }

    precise float3 representative = reflected_direction;
    if (dot(l, reflected_direction) <= cap_threshold) {
        // PS14557-14583: cross(L,cross(R,L)), including original orientation.
        precise float3 transverse = cross(l, cross(reflected_direction, l));
        representative = cap_threshold * l + transverse_coefficient * normalize(transverse);
    }
    precise float3 h_spec = normalize(representative + v);
    precise float3 n_spec = normalize(n);
    precise float nh_spec = dot(n_spec, h_spec);
    precise float nh2 = nh_spec * nh_spec;
    precise float alpha4 = asfloat(width_tuple.alpha4_word);
    precise float distribution = alpha4 * nh2 + (1.0 - nh2);
    precise float distribution2 = distribution * distribution;
    precise float abs_nl = abs(raw_nl);
    precise float visibility0 = qcm_thin_native_sqrt((nv * nv) * (1.0 - alpha4) + alpha4) * abs_nl;
    precise float visibility1 = qcm_thin_native_sqrt((abs_nl * abs_nl) * (1.0 - alpha4) + alpha4) * nv;
    precise float masking = visibility0 + visibility1;
    float base_specular = (float)0;
    if (alternate_normalization) {
        base_specular = ((alpha4 * selfvis_normalization) * (1.0 / distribution2))
            * (1.0 / max(2.0 * masking, 1.1899999918796311e-7));
    } else {
        base_specular = (1.0 / max((2.0 * masking) * distribution2, 1.1754943508222875e-38)) * alpha4;
    }
    precise float width_factor = asfloat(width_tuple.factor_word);
    precise float specular_magnitude = width_factor * base_specular;
    precise float3 fresnel = qcm_thin_native_fresnel(vh, f_material);
    precise float3 light_specular_energy = light_ab.x * f_material + ((float3)(light_ab.y));
    precise float light_remainder = 1.0 - max(light_specular_energy.x,
        max(light_specular_energy.y, light_specular_energy.z));
    precise float3 single = specular_magnitude * fresnel;
    precise float3 multi = (view_multiscatter * f_material) * single;
    precise float3 specular_coefficient = single + multi;
    precise float diffuse_coefficient = (light_remainder * micro) * diffuse;
    return qcm_ThinLightingResponse_make(((float3)(diffuse_coefficient)), micro * specular_coefficient);
}

qcm_ThinLightingResponse qcm_thin_apply_light(qcm_ThinLightingResponse response, float3 native_radiance, float3 native_visibility, float coverage) {
    // PS14746-14780: channel cap before coverage; no floor clamp.
    precise float3 incident = native_radiance * native_visibility;
    precise float3 diffuse = min(incident * response.diffuse, ((float3)(32255.0))) * coverage;
    precise float3 specular = min(incident * response.specular, ((float3)(32255.0))) * coverage;
    return qcm_ThinLightingResponse_make(diffuse, specular);
}

qcm_ThinLightingResponse qcm_thin_add_responses(qcm_ThinLightingResponse a, qcm_ThinLightingResponse b) {
    return qcm_ThinLightingResponse_make(a.diffuse + b.diffuse, a.specular + b.specular);
}

float3 qcm_thin_finish_material(qcm_ThinLightingResponse response, float3 final_albedo, float instance_radiance) {
    // PS17442-17447 / 17485-17489. This returns the input to subsequent
    // native water/fog/final-color paths, not final OIT MRT encoding.
    precise float3 specular = response.specular * instance_radiance;
    precise float3 diffuse = (response.diffuse * final_albedo) * instance_radiance;
    return specular + diffuse;
}
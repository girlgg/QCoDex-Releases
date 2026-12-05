// Shared engine-owned model body; each actual model declares its own MaterialAttributes and entries.
// Native HLSL port of surface_lit.wgsl from internal reference 60549b7.
// PS00874's reflectance/smoothness split, native local side/backlight operands
// and db35d68c transmission are retained. Light shapes, SH/environment, GGX
// integration and visibility remain the original offline preview illumination.
// Geometric-normal raster filtering is enabled only for explicitly proven
// native programs below. Diffusion and the complete native light/LUT loop
// retain their independently reported support boundaries.
struct SurfaceLitSide {
    float3 rgb;
    float shape;
    float amount;
    float presence;
    float retro_gain;
    bool angular_diffuse_enabled;
};
struct SurfaceLitAttributes {
    float3 albedo;
    float reflectance;
    float smoothness;
    float3 normal;
    bool material_valid;
    float occlusion;
    float3 emissive;
    float opacity;
    float3 transmittance;
    float coverage;
    float3 scatter_transmittance;
    float3 thin_back_transmission;
    float3 direct_back_transmission;
    float4 mfp_back_lobe;
    float4 f0_override;
    SurfaceLitSide side;
    // Independent angular visibility value and enable flag, not ambient AO.
    float2 angular_visibility;
    // Optional source-derived environment reflection, xyz world direction/w enable.
    float4 environment_reflection;
    // xyz is the face-oriented geometric normal, w the explicitly authored
    // pixel-derivative scale. Kept outside the ray response/BSDF.
    float4 geometric_roughness_filter;
    // Source-selected native local response: zero retains the other families.
    uint native_lighting_profile;
    bool native_view_energy_compensation;
    // Semantic material directions/width and source RGB bias + diffuse gain.
    // Angular light extent, cap and representative-direction policy stay outside.
    float4 directional_first;
    float3 directional_second;
    float4 directional_gain;
    float primary_smoothness_scale;
    bool directional_enabled;
    // Explicit selected native retro coefficients, xyz RGB/w source contract.
    // Screen masks and light size remain outside this local angular response.
    float4 retro_rgb;
    // Internal screen-publishing carriers. Only the explicit source-local screen
    // caller writes the actual fold events; these are not side presence/opacity.
    float3 screen_mean_free_path;
    float screen_mfp_presence;
    float screen_aggregate_wet;
    /// @brief 自身 profile4 的原层薄膜参数；旧 programme 保持零，原图在每个实际角度采样。
    float native_thin_film;
    /// @brief 原生材质选择的薄膜 Fresnel 指数。零表示沿用已有固定公式。
    float native_film_fresnel_power;
    /// @brief 原生 Source35 使用 BA 积分能量对。
    bool native_film_uses_ba_energy;
    /// @brief xyz 是已分离金属响应后的原生漫反射，w 指示材质已选择显式漫反射。
    float4 diffuse_override;
};




SurfaceLitSide SurfaceLitSide_make(float3 rgb, float shape, float amount, float presence, float retro_gain, bool angular_diffuse_enabled) {
    SurfaceLitSide result_value = {rgb, shape, amount, presence, retro_gain, angular_diffuse_enabled};
    return result_value;
}
SurfaceLitAttributes SurfaceLitAttributes_make(float3 albedo, float reflectance, float smoothness, float3 normal, bool material_valid, float occlusion, float3 emissive, float opacity, float3 transmittance, float coverage, float3 scatter_transmittance, float3 thin_back_transmission, float3 direct_back_transmission, float4 mfp_back_lobe, float4 f0_override, SurfaceLitSide side) {
    SurfaceLitAttributes result_value = {albedo, reflectance, smoothness, normal, material_valid, occlusion, emissive, opacity, transmittance, coverage, scatter_transmittance, thin_back_transmission, direct_back_transmission, mfp_back_lobe, f0_override, side, float2(0.0,0.0), float4(0.0,0.0,0.0,0.0), float4(0.0,0.0,0.0,0.0), 0u, false, float4(0.0,0.0,0.0,0.0), float3(0.0,0.0,0.0), float4(0.0,0.0,0.0,0.0), 1.0, false, float4(0.0,0.0,0.0,0.0), float3(0.0,0.0,0.0), 0.0, 0.0, 0.0, 0.0, false, float4(0.0,0.0,0.0,0.0)};
    return result_value;
}

/** @brief 同一工作台帧的照明分量；不从最终 HDR 或颜色反算。 */
struct SurfaceLitLightingComponents {
    float3 combined;
    // Coefficient of the explicit diffuse-colour factors only. F0 and the
    // R84 colour-dependent specular lobe keep their actual material values.
    float3 diffuse_coefficient;
    float3 non_diffuse;
};
static const float IW_LIT_ROUGHNESS_FLOOR = 0.03;
#ifdef QCODEX_TEXTURE_native_thin_film
// The programme-owned qcm_oit library supplies this pure optical coefficient.
float3 qcm_oit_film_delta(float3 reflectance_rgb, float3 sampled_film);
#endif
float3 surface_lit_brdf(float3 n, float3 v, float3 l, float3 diffuse, float roughness, float3 f0);
float3 surface_lit_brdf_components(float3 n, float3 v, float3 l, float3 diffuse, float roughness, float3 f0,
    out float3 diffuse_coefficient, out float3 non_diffuse, float projected_cosine = -1.0);
float3 surface_lit_f0(SurfaceLitAttributes a);
float2 engine_sample_offset(uint count, uint i);
SurfaceLitSide surface_lit_side_defaults() { return (SurfaceLitSide)0; }
SurfaceLitAttributes surface_lit_defaults(Surface s) {
    SurfaceLitAttributes a = (SurfaceLitAttributes)0;
    a.albedo = 1.0; a.reflectance = 0.04; a.smoothness = 0.5; a.normal = s.world_normal;
    a.material_valid = true; a.occlusion = 1.0; a.opacity = 1.0; a.coverage = 1.0;
    a.side = surface_lit_side_defaults(); return a;
}
bool surface_lit_side_enabled(SurfaceLitSide side) {
    // Execution-word presence is independent of amount. Bit17 with amount0
    // still changes rough diffuse response; a zero record retains old shading.
    return side.angular_diffuse_enabled || side.presence != 0.0 || side.amount != 0.0 || side.retro_gain != 0.0;
}
float surface_lit_side_bits_pow5(float x) {
    return qcm_native_pow5_bits(x);
}
float surface_lit_side_grazing(SurfaceLitSide side, float cosine) {
    float x = 1.0 - saturate(cosine);
    if (x <= 0.0) return 0.0;
    precise float exponent = 5.0 - 4.0 * side.shape;
    precise float offset = side.shape * 4261169664.0 - 4261169664.0;
    precise float exponent_bits = float(asint(x)) * exponent + offset;
    float factor = saturate(asfloat(int(exponent_bits)));
    return factor * side.amount;
}
float surface_lit_side_diffuse_direct(float3 n, float3 v, float3 l, float3 h, float r, float presence) {
    // PS93 M15389-15434; screen-filtered R/light modifier remain preview inputs.
    float nh = abs(dot(n, h)), vh = dot(v, h);
    qcm_NativeRoughDiffuseTerms terms=qcm_native_rough_diffuse_terms(r,nh);
    float r2=terms.square;
    float first=vh*vh*terms.numerator*terms.fit/terms.denominator;
    float second = (1.0 - surface_lit_side_bits_pow5(1.0 - saturate(dot(n, l)))) * 1.0499999523162842
        * (1.0 - surface_lit_side_bits_pow5(0.9999899864196777 - abs(dot(n, v))));
    float response = second + (first - second) * r + 0.3799999952316284 * r2;
    return response + (1.0 - response) * presence;
}
float surface_lit_side_diffuse_environment(float cosine, float r, float presence) {
    float a = 0.5 * cosine + 0.5;
    float root = asfloat((asint(a) >> 1u) + 532487669);
    qcm_NativeRoughDiffuseTerms terms=qcm_native_rough_diffuse_terms(r,root);
    float r2=terms.square;
    float first=terms.numerator*terms.fit/terms.denominator*a;
    float second = (1.0 - surface_lit_side_bits_pow5(1.0 - cosine)) * 1.0499999523162842;
    float response = second + (first - second) * r + 0.3799999952316284 * r2;
    return response + (1.0 - response) * presence;
}
float surface_lit_side_retro(float3 n, float3 v, float3 l, float gain) {
    if (gain <= 0.0) return 0.0;
    float3 direction = l + reflect(-v, n);
    float q = dot(n, direction * rsqrt(max(dot(direction, direction), 1e-20)));
    float denominator = 1.0 - 0.9919000267982483 * q * q;
    return gain * 0.002025000052526593 / (denominator * denominator);
}
// SP2335 SSA10125..10145 /11428..11448. The original point-direction
// normalisation is retained here; it is not the scalar helper's epsilon clamp.
// Own 6c7 SSA10394..10414 has the same kernel, including views behind N.
// A degenerate workbench direction cannot publish NaN into another ray's transport.
float3 surface_lit_rgb_retro_direct(SurfaceLitAttributes a, float3 n, float3 v, float3 l) {
    if (a.retro_rgb.w == 0.0 || dot(n,l) <= 0.0) return 0.0;
    float3 direction = l + reflect(-v,n);
    float length_squared = dot(direction,direction);
    if (length_squared <= 0.0) return 0.0;
    float3 unit_direction = direction * rsqrt(length_squared);
    float q = dot(n,unit_direction);
    float denominator = 1.0 - 0.9919000267982483 * (q*q);
    float kernel = 0.002025000052526593 / (denominator*denominator);
    return kernel * a.retro_rgb.xyz;
}
// SP2335 SSA9834..9837,9853 onward. Environment illumination is supplied by
// the workbench; this is the native material polynomial, not a native SH claim.
float3 surface_lit_rgb_retro_environment(SurfaceLitAttributes a, float nv) {
    if (a.retro_rgb.w == 0.0) return 0.0;
    float kernel = (0.8869420289993286 * nv + 0.03344950079917908) * nv
        + 0.018632199615240097;
    return kernel * a.retro_rgb.xyz;
}
// Independent source angular-visibility channel, enabled only by its consumer.
float surface_lit_angular_visibility(SurfaceLitAttributes a,float cosine) {
    if (a.angular_visibility.y==0.0) return 1.0;
    float x=saturate(cosine);
    float inverse=asfloat(2129859010-asint(1.0-a.angular_visibility.x));
    return saturate(x*x*inverse);
}
float3 surface_lit_side_brdf_components(SurfaceLitAttributes a, float3 n, float3 v, float3 l,
    float3 diffuse, float roughness, float3 f0, out float3 diffuse_coefficient, out float3 non_diffuse,
    float projected_cosine = -1.0) {
    float3 ordinary = surface_lit_brdf_components(n, v, l, diffuse, roughness, f0,
        diffuse_coefficient, non_diffuse, projected_cosine);
    const float ndl = max(dot(n, l), 0.0);
    const float cosine_weight = projected_cosine >= 0.0 && ndl > 0.0 ? projected_cosine : ndl;
    if (!surface_lit_side_enabled(a.side)) {
        if (a.retro_rgb.w == 0.0) return ordinary;
        float3 sum = v+l;
        float3 h = sum * rsqrt(max(dot(sum,sum),1e-20));
        float vh = saturate(dot(v,h));
        float3 f = f0 + (1.0-f0)*pow(1.0-vh,5.0);
        // Same workbench cosine measure used by this existing preview model.
        diffuse_coefficient += (1.0-f)*surface_lit_rgb_retro_direct(a,n,v,l)*(cosine_weight/PI);
        return ordinary + (1.0-f)*diffuse*surface_lit_rgb_retro_direct(a,n,v,l)*(cosine_weight/PI);
    }
    if (ndl <= 0.0) return 0.0;
    float3 direction = v + l;
    float3 h = direction * rsqrt(max(dot(direction, direction), 1e-20));
    float vh = saturate(dot(v, h));
    float3 f = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);
    float response = surface_lit_side_diffuse_direct(n, v, l, h, roughness, a.side.presence) + surface_lit_side_retro(n, v, l, a.side.retro_gain);
    float3 delta = (1.0 - f) * diffuse * ((response - 1.0) * cosine_weight / PI);
    float grazing = surface_lit_side_grazing(a.side, vh);
    float3 result = (ordinary + delta) * (1.0 - grazing) +
        a.side.rgb * (grazing * cosine_weight / PI) * surface_lit_angular_visibility(a,ndl);
    diffuse_coefficient = (diffuse_coefficient + (1.0-f)*((response-1.0)*cosine_weight/PI)) * (1.0-grazing);
    non_diffuse = non_diffuse*(1.0-grazing)
        + a.side.rgb*(grazing*cosine_weight/PI)*surface_lit_angular_visibility(a,ndl);
    if (a.retro_rgb.w != 0.0) {
        result += (1.0-f)*diffuse*surface_lit_rgb_retro_direct(a,n,v,l)
            *((1.0-grazing)*cosine_weight/PI);
        diffuse_coefficient += (1.0-f)*surface_lit_rgb_retro_direct(a,n,v,l)
            *((1.0-grazing)*cosine_weight/PI);
    }
    return result;
}
float3 surface_lit_side_brdf(SurfaceLitAttributes a, float3 n, float3 v, float3 l,
    float3 diffuse, float roughness, float3 f0) {
    float3 diffuse_coefficient, non_diffuse;
    return surface_lit_side_brdf_components(a,n,v,l,diffuse,roughness,f0,diffuse_coefficient,non_diffuse);
}
float3 surface_lit_pow0(float3 x, float e) {
    return select(x <= 0.0, float3(0.0, 0.0, 0.0), exp2(e * log2(max(x, 1e-30))));
}
float3 surface_lit_ready_backlight_pow(float3 x, float e) {
    bool3 zero = x <= 0.0;
    float3 safe = select(zero, float3(1.0, 1.0, 1.0), x);
    return select(zero, float3(0.0, 0.0, 0.0), max(exp2(e * log2(safe)), 0.0));
}
float3 surface_lit_transmission(SurfaceLitAttributes a, float ndv, float energy) {
    float3 t = surface_lit_pow0(a.transmittance, 1.0 / max(saturate(ndv), 0.001));
    return qcm_native_transmission_transfer(t, energy, a.coverage);
}
float surface_lit_ior(SurfaceLitAttributes a) { return 7.236539840698242 * surface_lit_f0(a).g + 1.1968400478363037; }
float surface_lit_metal_weight(SurfaceLitAttributes a) {
    if (a.f0_override.w == 1.0) return saturate(a.reflectance - asfloat(0x3dcccccdu)) * asfloat(0x3f8e38e4u);
    return saturate(a.reflectance - 0.1) / 0.9;
}
float3 surface_lit_diffuse(SurfaceLitAttributes a) {
    if (a.diffuse_override.w != 0.0) {
        return a.diffuse_override.xyz;
    }
    return saturate(saturate(1.0 - surface_lit_metal_weight(a)) * a.albedo);
}
float3 surface_lit_f0(SurfaceLitAttributes a) {
    if (a.f0_override.w != 0.0) return a.f0_override.xyz;
    return saturate(surface_lit_metal_weight(a) * a.albedo.g + min(a.reflectance, 0.1));
}
// a86a %3717..3725, fd899 %6872..6882, 1fbb %3908..3918.
// The provider opts in by exact PS identity. Other native response families
// retain their own scalar or independently supplied F0 interpretation.
void surface_lit_rgb_reflectance(inout SurfaceLitAttributes a) {
    precise float metal = saturate(a.reflectance + asfloat(0xbdcccccdu)) * asfloat(0x3f8e38e4u);
    precise float dielectric = min(a.reflectance, asfloat(0x3dcccccdu));
    precise float3 metal_colour = metal * a.albedo;
    precise float3 f0 = saturate(metal_colour + dielectric);
    a.f0_override = float4(f0, 1.0);
}
float surface_lit_primary_smoothness(SurfaceLitAttributes a) {
    precise float g = saturate(a.smoothness);
    if (a.native_lighting_profile == 3u) {
        // Current R84 primary lane is source C9.z * G, independently of lamp G.
        return saturate(g * a.primary_smoothness_scale);
    }
    // a86a %3772 and 1fbb %4017. fd899's independent single lobe does not
    // perform this material-local scaling. Later scene replacements stay separate.
    return (a.native_lighting_profile == 1u || a.native_lighting_profile == 7u) ? g * asfloat(0x3f4ccccdu) : g;
}
float surface_lit_roughness(SurfaceLitAttributes a) {
    return max(1.0 - surface_lit_primary_smoothness(a), IW_LIT_ROUGHNESS_FLOOR);
}
void surface_lit_native_local_inputs(inout SurfaceLitAttributes a, uint profile, bool view_energy_compensation) {
    a.native_lighting_profile = profile;
    a.native_view_energy_compensation = view_energy_compensation;
    if (profile == 0u) {
        return;
    }
#ifdef QCODEX_TEXTURE_native_brdf_energy
    a.material_valid = a.material_valid
#ifdef QCODEX_TEXTURE_native_thin_film
        && profile <= 8u
#else
        && (profile <= 8u && profile != 4u)
#endif
        && engine_native_brdf_energy_is_resident();
#else
    a.material_valid = false;
#endif
}
// a86a %6265..6301, fd899 %9541..9577, 1fbb %6491..6527:
// exact 37-node expression correspondence at normalized geometric N,
// cb2[10].z and roughness-squared boundaries. This is a raster footprint
// filter, not the normal-map decoder or a ray-material roughness policy.
float surface_lit_raster_roughness(SurfaceLitAttributes a) {
    if (all(a.geometric_roughness_filter.xyz == 0.0)) {
        return surface_lit_roughness(a);
    }
    precise float variance=qcm_native_geometric_variance(a.geometric_roughness_filter.xyz,
        a.geometric_roughness_filter.w);
    precise float roughness=max(1.0-surface_lit_primary_smoothness(a),asfloat(0x3cf5c28fu));
    return qcm_native_filtered_roughness(variance,roughness);
}
float surface_lit_mfp_back_response(SurfaceLitAttributes a, float3 n, float3 v, float3 l, float preview_roughness) {
    float back_cosine = max(-dot(n, l), 0.0), view_cosine = max(dot(n, v), 0.0);
    if (back_cosine <= 0.0 || view_cosine <= 0.0) return 0.0;
    float metal = saturate(a.reflectance + -0.10000000149011612) * 1.1111111640930176;
    float f0_g = saturate(metal * a.albedo.g + min(a.reflectance, 0.10000000149011612));
    float luminance = dot(a.mfp_back_lobe.xyz, float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
    float shape = max(saturate(luminance + preview_roughness * (f0_g * 4.7037506103515625 + 0.427946001291275)), 0.03);
    float square = shape * shape, fourth = square * square;
    float3 reflected = reflect(-v, n), half_back = l - reflected;
    float length_squared = dot(half_back, half_back);
    if (length_squared <= 0.0) return 0.0;
    float3 h = half_back * rsqrt(length_squared);
    float nh = dot(-n, h), denominator = nh * nh * (fourth - 1.0) + 1.0;
    float distribution = fourth / (PI * denominator * denominator);
    // Analytic preview visibility still replaces t31/S3 LUT and lamp filtering.
    float k = ((shape + 1.0) * (shape + 1.0)) / 8.0;
    float visibility = (back_cosine / (back_cosine * (1.0 - k) + k)) * (view_cosine / (view_cosine * (1.0 - k) + k));
    float d_vis = distribution * visibility / max(4.0 * back_cosine * view_cosine, 0.0001);
    return ((1.0 - f0_g) * back_cosine) * d_vis;
}
float3 surface_lit_brdf_components(float3 n, float3 v, float3 l, float3 diffuse, float roughness, float3 f0,
    out float3 diffuse_coefficient, out float3 non_diffuse, float projected_cosine) {
    diffuse_coefficient = 0.0;
    non_diffuse = 0.0;
    float ndl = max(dot(n, l), 0.0), ndv = max(dot(n, v), 0.0001);
    if (ndl <= 0.0) return 0.0;
    float3 h = normalize(v + l);
    float ndh = max(dot(n, h), 0.0), vdh = max(dot(v, h), 0.0);
    float alpha = roughness * roughness, a2 = alpha * alpha;
    float d = a2 / (PI * pow(ndh * ndh * (a2 - 1.0) + 1.0, 2.0));
    float k = pow(roughness + 1.0, 2.0) / 8.0;
    float g = (ndl / (ndl * (1.0 - k) + k)) * (ndv / (ndv * (1.0 - k) + k));
    float3 f = f0 + (1.0 - f0) * pow(1.0 - vdh, 5.0);
    const float cosine_weight = projected_cosine >= 0.0 ? projected_cosine : ndl;
    float3 combined = ((1.0 - f) * diffuse / PI + d * g * f / max(4.0 * ndl * ndv, 0.0001)) * cosine_weight;
    diffuse_coefficient = ((1.0 - f) / PI) * cosine_weight;
    non_diffuse = (d * g * f / max(4.0 * ndl * ndv, 0.0001)) * cosine_weight;
    return combined;
}
float3 surface_lit_brdf(float3 n, float3 v, float3 l, float3 diffuse, float roughness, float3 f0) {
    float3 diffuse_coefficient, non_diffuse;
    return surface_lit_brdf_components(n,v,l,diffuse,roughness,f0,diffuse_coefficient,non_diffuse);
}
// The native material response is evaluated from semantic N/V/L and source
// local C/S/G. No game cbuffer, packet or descriptor layout reaches this model.
// a86a %11660..11899; 1fbb has the same two independent smoothness lanes.
// fd899 %16583..16620 uses its own single lobe. All three use actual Sqrt.
float surface_lit_native_distribution(float roughness, float nh_squared, float nv, float nl_absolute) {
    return qcm_native_distribution(roughness, nh_squared, nv, nl_absolute);
}
// Current 3c36 %10661..10694/%10712..10739 and 89e1 %11259..11292/
// %11310..11337. This material kernel uses true Sqrt. The old 0439 R84
// reference's bit sqrt and its analytic lamp-width factor are separate.
float surface_lit_directional_distribution(float roughness, float width, float dh,
    float nh_squared, float nv, float nl_absolute) {
    precise float r = max(roughness, asfloat(0x3cf5c28fu));
    precise float r2 = r * r;
    precise float r4 = r2 * r2;
    precise float width2 = width * width;
    precise float wide = width2 * r4;
    precise float wide2 = wide * r4;
    precise float dh2 = dh * dh;
    precise float remainder = (1.0 - nh_squared) - dh2;
    precise float first = wide * remainder + r4 * dh2;
    precise float shape = first + wide2 * nh_squared;
    precise float inverse_r4 = 1.0 - r4;
    precise float view = sqrt(inverse_r4 * (nv * nv) + r4) * nl_absolute;
    precise float light = sqrt(inverse_r4 * (nl_absolute * nl_absolute) + r4) * nv;
    precise float visibility = light + view;
    precise float denominator = max((shape * shape) * (visibility * 2.0), asfloat(0x00800000u));
    // Native reciprocal/power correction belongs to analytic light integration.
    // A ray supplies the sampled incoming direction directly to this kernel.
    precise float numerator = (width * r4) * wide2;
    return numerator * (1.0 / denominator);
}
// R84 disabled: the native sample phis supply B=0, hence width=1. The
// directional terms cancel. Keep the native pre-clamp scale rather than
// cancelling r4 factors across the FLT_MIN denominator boundary.
float surface_lit_directional_isotropic_distribution(float roughness, float nh_squared,
    float nv, float nl_absolute) {
    precise float r = max(roughness, asfloat(0x3cf5c28fu));
    precise float r2 = r * r;
    precise float r4 = r2 * r2;
    precise float r8 = r4 * r4;
    precise float shape = r4 * (1.0 - nh_squared) + r8 * nh_squared;
    precise float inverse_r4 = 1.0 - r4;
    precise float view = sqrt(inverse_r4 * (nv * nv) + r4) * nl_absolute;
    precise float light = sqrt(inverse_r4 * (nl_absolute * nl_absolute) + r4) * nv;
    precise float visibility = light + view;
    precise float denominator = max((shape * shape) * (visibility * 2.0), asfloat(0x00800000u));
    precise float numerator = r4 * r8;
    return numerator * (1.0 / denominator);
}
/** @brief 原生单方向瓣；关闭方向输入时仍保留其自身各向同性分母和数值下限。 */
float surface_lit_fitted_directional_distribution(SurfaceLitAttributes a, float roughness,
    float3 h, float nh_squared, float nv, float nl_absolute) {
    if (a.directional_enabled) {
        precise float width = max(1.0-a.directional_first.w,asfloat(0x3c23d70au));
        return surface_lit_directional_distribution(roughness,width,
            dot(a.directional_second,h),nh_squared,nv,nl_absolute);
    }
    return surface_lit_directional_isotropic_distribution(roughness,nh_squared,nv,nl_absolute);
}
float4 surface_lit_native_energy(float cosine, float smoothness) {
#ifdef QCODEX_TEXTURE_native_brdf_energy
    // s3 linear/clamp, LOD0. This numerical LUT is independent of the user's
    // material-texture display toggle; source readiness forbids a fallback image.
    precise float2 uv = float2(cosine, smoothness) * 0.984375 + 0.0078125;
    return native_brdf_energy_texture.SampleLevel(native_brdf_energy_sampler, uv, 0.0);
#else
    return 0.0;
#endif
}
/** @brief 自身前向 Source35 的原生通道组合及可用的薄膜修正。
 * @note 原 LUT36 保留 native/sRGB 视图与实际 LOD0，不经用户图像显示开关或默认图。
 */
float3 surface_lit_fitted_energy(SurfaceLitAttributes a, float cosine, float smoothness, float3 f0) {
    precise float4 lut = surface_lit_native_energy(cosine, smoothness);
    precise float2 energy = a.native_film_uses_ba_energy ? lut.ba : lut.rg;
    precise float3 base = energy.x * f0 + energy.y;
#ifdef QCODEX_TEXTURE_native_thin_film
    if (a.native_lighting_profile == 4u && a.native_thin_film > 0.0) {
        precise float3 sampled = native_thin_film_texture.SampleLevel(native_thin_film_sampler,
            float2(a.native_thin_film, cosine), 0.0).rgb;
        // Own SSA7446/7455: correction + base, unlike the old OIT base-first addition.
        return saturate(qcm_oit_film_delta(f0, sampled) + base);
    }
#endif
    return base;
}
/** @brief 原生位拟合 Fresnel；显式指数同时参与偏置计算。 */
float3 surface_lit_fitted_fresnel(float cosine, float3 f0, float authored_power = 0.0) {
    precise float x = 1.0 - abs(cosine);
    precise float power = authored_power > 0.0 ? authored_power : asfloat(0x4059999au);
    precise float bias = authored_power > 0.0 ? (1.0 - power) * asfloat(0x4e7dfc4au) : asfloat(0xcf18642du);
    precise float fit = float(asint(x)) * power + bias;
    float weight = 0.0;
    if (x > 0.0 && fit >= -2147483648.0 && fit <= 2147483520.0) {
        weight = saturate(asfloat(int(fit)));
    }
    return weight * (1.0 - f0) + f0;
}
float3 surface_lit_film_fresnel(SurfaceLitAttributes a, float cosine, float3 f0) {
    precise float3 base = surface_lit_fitted_fresnel(cosine, f0, a.native_film_fresnel_power);
#ifdef QCODEX_TEXTURE_native_thin_film
    if (a.native_thin_film > 0.0) {
        precise float3 sampled = native_thin_film_texture.SampleLevel(native_thin_film_sampler,
            float2(a.native_thin_film, abs(cosine)), 0.0).rgb;
        return saturate(qcm_oit_film_delta(f0, sampled) + base);
    }
#endif
    return base;
}
float surface_lit_transmission_energy(SurfaceLitAttributes a, float cosine, float roughness, float3 f0) {
#ifdef QCODEX_TEXTURE_native_thin_film
    if (a.native_lighting_profile == 4u) {
        float3 integrated = surface_lit_fitted_energy(a, saturate(cosine), 1.0 - roughness, f0);
        return 1.0 - max(integrated.r, max(integrated.g, integrated.b));
    }
#endif
    return 1.0 - max(f0.r, max(f0.g, f0.b));
}
/** @brief 自身单光泽的材质归一化核；原灯宽、代表方向和 camera/CVar 替换不进入此参考响应。 */
float surface_lit_film_distribution(float roughness, float nh_squared, float nv, float nl_absolute) {
    precise float r = max(roughness, asfloat(0x3cf5c28fu));
    precise float square = r * r;
    precise float fourth = square * square;
    precise float fit = float(asint(fourth)) * asfloat(0x3f3fb98cu) + asfloat(0x4d7f13e2u);
    precise float root = asfloat(int(fit));
    precise float inverse = asfloat(2129859010 - asint(root));
    precise float normalization = root * inverse;
    return normalization * qcm_native_distribution(r, nh_squared, nv, nl_absolute);
}
/** @brief 原前向粗糙漫反射的有序标量核；入射余弦是否饱和由具体程序决定。 */
float surface_lit_fitted_diffuse(float raw_nl, float abs_nv, float nh, float vh,
    float roughness, float presence) {
    qcm_NativeRoughDiffuseTerms terms = qcm_native_rough_diffuse_terms(roughness,nh);
    precise float fitted = (terms.numerator * terms.fit) / terms.denominator;
    precise float first = (vh * vh) * fitted;
    precise float light_factor = 1.0 - surface_lit_side_bits_pow5(1.0 - raw_nl);
    precise float view_factor = 1.0 - surface_lit_side_bits_pow5(0.9999899864196777 - abs_nv);
    precise float second = (light_factor * 1.0499999523162842) * view_factor;
    precise float response = (second + terms.square * 0.3799999952316284) + (first - second) * roughness;
    return response + (1.0 - response) * presence;
}
float surface_lit_film_diffuse(float3 n, float3 v, float3 l, float3 h, float roughness, float presence) {
    return surface_lit_fitted_diffuse(saturate(dot(n,l)), abs(dot(n,v)), abs(dot(n,h)), dot(v,h),
        roughness, presence);
}
/** @brief 自身 Ready 背面镜瓣；真实源参数、背向能量和原 log2/exp2 透射仍分别消费。 */
float surface_lit_film_back(SurfaceLitAttributes a, float3 n, float3 v, float3 l, float roughness, float3 f0) {
    precise float back_nl = max(-dot(n,l),0.0);
    precise float nv = saturate(dot(n,v));
    if (back_nl <= 0.0 || nv <= 0.0) return 0.0;
    precise float shape = saturate(roughness * (f0.g * 4.7037506103515625 + 0.427946001291275));
    precise float3 reflected = reflect(-v,n);
    precise float3 sum = l - reflected;
    precise float length_squared = dot(sum,sum);
    if (length_squared <= 0.0) return 0.0;
    precise float3 h = sum * rsqrt(length_squared);
    precise float nh = dot(-n,h);
    precise float distribution = surface_lit_film_distribution(1.0 - shape, nh * nh, nv, back_nl);
    precise float3 energy = surface_lit_fitted_energy(a, back_nl, 1.0 - roughness, f0);
    precise float escape = 1.0 - max(energy.r,max(energy.g,energy.b));
    return (escape * back_nl) * distribution;
}
float3 surface_lit_native_brdf_components(SurfaceLitAttributes a, float3 n, float3 v, float3 l,
    float3 diffuse, float roughness, float3 f0, out float3 diffuse_coefficient, out float3 non_diffuse,
    float projected_cosine = -1.0) {
    diffuse_coefficient = 0.0;
    non_diffuse = 0.0;
    precise float raw_nl = dot(n, l);
    precise float nl = saturate(raw_nl);
    precise float nv = saturate(dot(n, v));
    if (nl <= 0.0 || nv <= 0.0) {
        return 0.0;
    }
    precise float3 sum = v + l;
    precise float length_squared = dot(sum, sum);
    if (length_squared <= asfloat(0x00800000u)) {
        return 0.0;
    }
    precise float3 h = sum * rsqrt(length_squared);
    precise float nh = dot(n, h);
    precise float vh = dot(v, h);
    precise float first_lobe = surface_lit_native_distribution(roughness, nh * nh, nv, abs(raw_nl));
    precise float distribution = first_lobe;
    if (a.native_lighting_profile == 6u || a.native_lighting_profile == 8u) {
        distribution = surface_lit_fitted_directional_distribution(a,roughness,h,nh*nh,nv,abs(raw_nl));
    }
#ifdef QCODEX_TEXTURE_native_thin_film
    if (a.native_lighting_profile == 4u) {
        distribution = surface_lit_film_distribution(roughness, nh * nh, nv, abs(raw_nl));
    }
#endif
    if (a.native_lighting_profile == 1u || a.native_lighting_profile == 7u) {
        precise float second_g = saturate(saturate(a.smoothness) * asfloat(0x3fbae148u));
        precise float second_lobe = surface_lit_native_distribution(1.0 - second_g, nh * nh, nv, abs(raw_nl));
        distribution = (second_lobe - first_lobe) * asfloat(0x3e19999au) + first_lobe;
    }
    precise float fresnel_weight = surface_lit_side_bits_pow5(1.0 - abs(vh));
    precise float3 fresnel = fresnel_weight * (1.0 - f0) + f0;
    if (a.native_lighting_profile == 5u || a.native_lighting_profile == 6u || a.native_lighting_profile == 7u) {
        fresnel = surface_lit_fitted_fresnel(vh, f0);
    }
#ifdef QCODEX_TEXTURE_native_thin_film
    if (a.native_lighting_profile == 4u) {
        fresnel = surface_lit_film_fresnel(a, vh, f0);
    }
#endif
    precise float light_g = 1.0 - roughness;
    precise float4 energy_sample = surface_lit_native_energy(raw_nl, light_g);
    precise float3 integrated_energy = energy_sample.b * f0 + energy_sample.a;
    if (a.native_lighting_profile == 5u || a.native_lighting_profile == 6u || a.native_lighting_profile == 7u) {
        integrated_energy = surface_lit_fitted_energy(a, raw_nl, light_g, f0);
    }
#ifdef QCODEX_TEXTURE_native_thin_film
    if (a.native_lighting_profile == 4u) {
        integrated_energy = surface_lit_fitted_energy(a, raw_nl, light_g, f0);
    }
#endif
    precise float diffuse_energy = 1.0 - max(integrated_energy.r, max(integrated_energy.g, integrated_energy.b));
    precise float response = surface_lit_side_diffuse_direct(n, v, l, h, roughness, a.side.presence)
        + surface_lit_side_retro(n, v, l, a.side.retro_gain);
    if (a.native_lighting_profile == 5u || a.native_lighting_profile == 6u || a.native_lighting_profile == 7u) {
        response = surface_lit_fitted_diffuse(raw_nl, abs(dot(n,v)), abs(nh), vh, roughness, a.side.presence);
    }
#ifdef QCODEX_TEXTURE_native_thin_film
    if (a.native_lighting_profile == 4u) {
        response = surface_lit_film_diffuse(n,v,l,h,roughness,a.side.presence);
    }
#endif
    precise float side_weight = surface_lit_side_grazing(a.side, vh);
    precise float remain = 1.0 - side_weight;
    precise float3 specular = distribution * fresnel;
    if (a.native_lighting_profile == 3u) {
        precise float first;
        precise float second;
        // Only the first lobe has the raster footprint filter. The second lane
        // retains raw local G; ray transport supplies the unfiltered first lane too.
        if (a.directional_enabled) {
            precise float width = max(1.0 - a.directional_first.w, asfloat(0x3c23d70au));
            first = surface_lit_directional_distribution(roughness, width,
                dot(a.directional_first.xyz, h), nh * nh, nv, abs(raw_nl));
            second = surface_lit_directional_distribution(1.0 - saturate(a.smoothness), width,
                dot(a.directional_second, h), nh * nh, nv, abs(raw_nl));
        } else {
            first = surface_lit_directional_isotropic_distribution(roughness, nh * nh, nv, abs(raw_nl));
            second = surface_lit_directional_isotropic_distribution(1.0 - saturate(a.smoothness),
                nh * nh, nv, abs(raw_nl));
        }
        precise float3 gain = a.directional_gain.w * diffuse + a.directional_gain.xyz;
        precise float3 weighted = second + gain * first;
        specular = weighted * fresnel;
    }
    // The provider supplies the decoded source gate, independently of preview
    // environment strength. Both ray transport and raster use this material term.
    if (a.native_view_energy_compensation) {
        precise float4 view_sample = surface_lit_native_energy(nv, light_g);
        precise float mass = view_sample.b + view_sample.a;
        if (a.native_lighting_profile == 5u || a.native_lighting_profile == 6u || a.native_lighting_profile == 7u) {
            mass = view_sample.r + view_sample.g;
        }
#ifdef QCODEX_TEXTURE_native_thin_film
        if (a.native_lighting_profile == 4u && !a.native_film_uses_ba_energy) {
            mass = view_sample.r + view_sample.g;
        }
#endif
        if (mass > 0.0) {
            precise float multiscatter = 1.0 / mass - 1.0;
            specular = (multiscatter * f0) * specular + specular;
        }
    }
    precise float visibility_channel = a.angular_visibility.y != 0.0 ? a.angular_visibility.x : a.occlusion;
    precise float inverse_visibility = asfloat(2129859010 - asint(1.0 - visibility_channel));
    const float cosine_weight = projected_cosine >= 0.0 ? projected_cosine : nl;
    precise float directional = saturate((nl * nl) * inverse_visibility) * cosine_weight;
    precise float3 diffuse_response = response.xxx;
    if (a.retro_rgb.w != 0.0) {
        diffuse_response += surface_lit_rgb_retro_direct(a,n,v,l);
    }
    // Own 6c7 adds RGB response before multiplying diffuse energy and colour.
    precise float3 local_response = remain * (diffuse * (diffuse_energy * diffuse_response) + specular)
        + a.side.rgb * side_weight;
    diffuse_coefficient = (remain*(diffuse_energy*diffuse_response))*(directional/PI);
    non_diffuse = (remain*specular + a.side.rgb*side_weight)*(directional/PI);
    // QCoDex converts this recovered local response to its cosine-weighted
    // BSDF convention with 1/PI. This is a workbench measure adaptation, not
    // evidence of native light-storage units or an upstream native conversion.
    return local_response * (directional / PI);
}
float3 surface_lit_native_brdf(SurfaceLitAttributes a, float3 n, float3 v, float3 l,
    float3 diffuse, float roughness, float3 f0) {
    float3 diffuse_coefficient, non_diffuse;
    return surface_lit_native_brdf_components(a,n,v,l,diffuse,roughness,f0,diffuse_coefficient,non_diffuse);
}


void surface_lit_accumulate_direct_components(inout float3 lit, SurfaceLitAttributes a, float3 n, float3 v,
    float3 l, float3 diffuse, float roughness, float3 f0, float3 radiance, float attenuation,
    inout float3 diffuse_coefficient, inout float3 non_diffuse, float projected_cosine = -1.0) {
        float3 direct_diffuse=diffuse;
        direct_diffuse*=surface_lit_angular_visibility(a,dot(n,l));
        float3 native_coefficient=0.0, native_non_diffuse=0.0;
        float3 side_coefficient=0.0, side_non_diffuse=0.0;
        float3 direct_response = a.native_lighting_profile != 0u
            ? surface_lit_native_brdf_components(a, n, v, l, diffuse, roughness, f0,
                native_coefficient,native_non_diffuse, projected_cosine)
            : surface_lit_side_brdf_components(a, n, v, l, direct_diffuse, roughness, f0,
                side_coefficient,side_non_diffuse, projected_cosine);
        // The existing preview multiplies only its explicit diffuse colour by
        // this visibility. Its F0 and independent side colour stay actual.
        float3 direct_coefficient = a.native_lighting_profile != 0u ? native_coefficient
            : side_coefficient * surface_lit_angular_visibility(a,dot(n,l));
        float3 direct_non_diffuse = a.native_lighting_profile != 0u ? native_non_diffuse : side_non_diffuse;
        lit += direct_response * radiance * attenuation;
        diffuse_coefficient += direct_coefficient * radiance * attenuation;
        non_diffuse += direct_non_diffuse * radiance * attenuation;
        if (any(a.thin_back_transmission > 0.0)) {
            float cosine = dot(n, l);
            float3 transmission = surface_lit_ready_backlight_pow(a.thin_back_transmission, 1.0 / max(abs(cosine), 0.001));
            float response = max(-cosine, 0.0);
            if (a.mfp_back_lobe.w != 0.0) response = surface_lit_mfp_back_response(a, n, v, l, roughness);
#ifdef QCODEX_TEXTURE_native_thin_film
            if (a.native_lighting_profile == 4u) {
                response = surface_lit_film_back(a,n,v,l,roughness,f0);
            }
#endif
            lit += transmission * response * radiance * attenuation;
            non_diffuse += transmission * response * radiance * attenuation;
        }
        if (any(a.direct_back_transmission > 0.0)) {
            lit += a.direct_back_transmission * max(-dot(n, l), 0.0) * radiance * attenuation;
            non_diffuse += a.direct_back_transmission * max(-dot(n, l), 0.0) * radiance * attenuation;
        }
        if (any(a.scatter_transmittance > 0.0)) {
            float back = max(dot(-n, l), 0.0);
            lit += a.scatter_transmittance * diffuse * (1.0 - f0) * (back / PI) * radiance * attenuation;
            diffuse_coefficient += a.scatter_transmittance * (1.0-f0) * (back/PI) * radiance * attenuation;
        }
}
void surface_lit_accumulate_direct(inout float3 lit, SurfaceLitAttributes a, float3 n, float3 v,
    float3 l, float3 diffuse, float roughness, float3 f0, float3 radiance, float attenuation) {
    float3 diffuse_coefficient=0.0, non_diffuse=0.0;
    surface_lit_accumulate_direct_components(lit,a,n,v,l,diffuse,roughness,f0,radiance,attenuation,
        diffuse_coefficient,non_diffuse);
}
/** @brief 将现有工作台环境照明累加到同一材质的显式颜色系数和独立项。 */
void surface_lit_accumulate_environment_components(inout float3 lit, SurfaceLitAttributes a,
    float3 n, float3 v, float3 diffuse, float roughness, float3 f0,
    inout float3 diffuse_coefficient, inout float3 non_diffuse) {
    if (frame.environment.y > 0.0) {
        float3 reflection = a.environment_reflection.w!=0.0 ? a.environment_reflection.xyz : reflect(-v, n);
        float3 env_specular = scene_specular_environment(reflection, roughness);
        float3 irradiance = sh_irradiance(n);
        bool fitted_environment = a.native_lighting_profile == 5u || a.native_lighting_profile == 6u || a.native_lighting_profile == 7u;
#ifdef QCODEX_TEXTURE_native_thin_film
        fitted_environment = fitted_environment || a.native_lighting_profile == 4u;
#endif
        if (fitted_environment) {
            float nv = saturate(dot(n, v));
            float3 energy = surface_lit_fitted_energy(a, nv, 1.0 - roughness, f0);
            float3 reflected_energy = env_specular * energy;
            if (a.native_lighting_profile == 7u) {
                // 自身双光泽分别读取积分能量；只有工作台环境采样替代原生 SG。
                // 第二层保留原始 G 的1.46倍饱和，不复用首层几何法线足迹。
                float second_g = saturate(saturate(a.smoothness) * asfloat(0x3fbae148u));
                float3 second_energy = surface_lit_fitted_energy(a, nv, second_g, f0);
                float3 second_reflected = scene_specular_environment(reflection, 1.0 - second_g) * second_energy;
                reflected_energy = (second_reflected - reflected_energy) * asfloat(0x3e19999au) + reflected_energy;
                energy = (second_energy - energy) * asfloat(0x3e19999au) + energy;
            }
            float escape = 1.0 - max(energy.r, max(energy.g, energy.b));
            float response = surface_lit_side_diffuse_environment(nv, roughness, a.side.presence);
            float grazing = surface_lit_side_grazing(a.side, nv);
            float3 side_illumination = env_specular + (irradiance - env_specular) * a.side.shape;
            lit += ((irradiance * diffuse * a.occlusion * (escape * response) + reflected_energy)
                * (1.0 - grazing) + side_illumination * a.side.rgb * grazing) * frame.environment.y;
            diffuse_coefficient += irradiance * a.occlusion * (escape * response)
                * (1.0 - grazing) * frame.environment.y;
            non_diffuse += (reflected_energy * (1.0 - grazing)
                + side_illumination * a.side.rgb * grazing) * frame.environment.y;
        } else if (surface_lit_side_enabled(a.side)) {
            float nv = saturate(dot(n, v));
            float retro = a.side.retro_gain * ((0.8869420289993286 * nv + 0.03344950079917908) * nv + 0.018632199615240097);
            float response = surface_lit_side_diffuse_environment(nv, roughness, a.side.presence) + retro;
            float grazing = surface_lit_side_grazing(a.side, nv);
            float3 side_illumination = env_specular + (irradiance - env_specular) * a.side.shape;
            lit += ((irradiance * diffuse * a.occlusion * response + env_specular * f0) * (1.0 - grazing)
                + side_illumination * a.side.rgb * grazing) * frame.environment.y;
            diffuse_coefficient += irradiance * a.occlusion * response * (1.0-grazing) * frame.environment.y;
            non_diffuse += (env_specular*f0*(1.0-grazing) + side_illumination*a.side.rgb*grazing) * frame.environment.y;
        } else {
            lit += (irradiance * diffuse * a.occlusion + env_specular * f0) * frame.environment.y;
            diffuse_coefficient += irradiance * a.occlusion * frame.environment.y;
            non_diffuse += env_specular * f0 * frame.environment.y;
        }
        if (a.retro_rgb.w != 0.0) {
            float nv = saturate(dot(n,v));
            float remain = surface_lit_side_enabled(a.side) ? 1.0-surface_lit_side_grazing(a.side,nv) : 1.0;
            lit += irradiance * diffuse * a.occlusion * surface_lit_rgb_retro_environment(a,nv)
                * (remain * frame.environment.y);
            diffuse_coefficient += irradiance * a.occlusion * surface_lit_rgb_retro_environment(a,nv)
                * (remain * frame.environment.y);
        }
        if (any(a.scatter_transmittance > 0.0)) {
            lit += sh_irradiance(-n) * a.scatter_transmittance * diffuse * a.occlusion * (1.0 - f0) * frame.environment.y;
            diffuse_coefficient += sh_irradiance(-n) * a.scatter_transmittance * a.occlusion * (1.0-f0) * frame.environment.y;
        }
    }
}

/** @brief 同帧工作台照明的 C 系数与独立项；C=surface_lit_diffuse(a)，其余材质值保持实际 a。
 * @param[in] s 当前样本的几何与视线，使用实际 frame 灯光和环境输入。
 * @param[in] a 已准备的材质值；F0 与有色高光保持其对实际颜色的依赖。
 * @param[in] scene 是否使用已有的场景颜色透射消费者。
 * @return combined 保持原表达式；其余分量只提取显式 C 因子，不除 C 或减最终 HDR。
 * @note 这些是同帧工作台照明分量，不声明原游戏整帧灯光、SG 或屏幕扩散已实现。
 */
SurfaceLitLightingComponents surface_lit_lighting_components(Surface s, SurfaceLitAttributes a, bool scene) {
    if (!a.material_valid) discard;
    float3 n = normalize(a.normal), v = s.view_dir, diffuse = surface_lit_diffuse(a), f0 = surface_lit_f0(a);
    float roughness = surface_lit_raster_roughness(a);
    float3 lit = 0.0;
    float3 diffuse_coefficient=0.0, non_diffuse=0.0;
    for (uint i = 0u; i < frame.light_count.x; i += 1u) {
        LightGpu light = lights[i];
        float3 l;
        float attenuation;
        scene_light_sample(light, s.world_position, l, attenuation);
        surface_lit_accumulate_direct_components(lit, a, n, v, l, diffuse, roughness, f0,
            light.radiance.xyz, attenuation, diffuse_coefficient, non_diffuse);
    }
    const uint map_spot_count = scene_map_spot_light_count();
    for (uint i = 0u; i < map_spot_count; ++i) {
        const MapSpotLightGpu light = map_spot_lights[i];
        float3 direction;
        float attenuation, projected_cosine;
        scene_map_spot_light_sample(light, s.world_position, n, direction, attenuation, projected_cosine);
        if (attenuation > 0.0) {
            surface_lit_accumulate_direct_components(lit, a, n, v, direction, diffuse, roughness, f0,
                light.radiance_cone_offset.xyz, attenuation, diffuse_coefficient, non_diffuse, projected_cosine);
        }
    }
    surface_lit_accumulate_environment_components(lit,a,n,v,diffuse,roughness,f0,
        diffuse_coefficient,non_diffuse);
    float3 baked = scene_baked_irradiance(s.baked_sample, s.world_position, n) * a.occlusion;
#ifdef QCODEX_MAP_SURFACE_LIGHTMAP
    // 方向纹理以原接收面的切线系解码；材质法线用于计算照度。
    const float3 chart = scene_surface_lightmap_irradiance(s.baked_sample, s.lightmap_uv, n, s.world_normal,
        s.world_tangent);
    baked += scene_sky_irradiance(s.world_position, n, s.world_normal * (s.front_facing ? 1.0 : -1.0),
        a.occlusion, chart, false, 0u);
#elif defined(QCODEX_MAP_BAKED_VOLUME_SKY)
    // 静态模型的区内烘焙体与天空接光使用同一原照度倍率。
    baked = scene_sky_irradiance(s.world_position, n, s.world_normal * (s.front_facing ? 1.0 : -1.0),
        a.occlusion, baked * frame.map_environment_gain.y, true, s.baked_sample);
#endif
#ifdef QCODEX_MAP_REFLECTION_PROBES
    const float3 geometric_normal = s.world_normal * (s.front_facing ? 1.0 : -1.0);
    const float3 map_reflection = scene_map_reflection(s.world_position, n, geometric_normal, v, roughness, f0,
        s.baked_sample, baked);
    lit += map_reflection;
    non_diffuse += map_reflection;
#endif
    diffuse_coefficient += baked;
    lit += diffuse * baked;
    if (a.coverage >= 1.0 && all(a.transmittance <= 0.0)) {
        SurfaceLitLightingComponents result = {lit + a.emissive, diffuse_coefficient, non_diffuse + a.emissive};
        return result;
    }
    float energy = surface_lit_transmission_energy(a, dot(n,v), roughness, f0);
    float3 trans = surface_lit_transmission(a, dot(n, v), energy), background = 0.0;
    if (scene) background = scene_sample(scene_uv(s.world_position));
    else if (frame.environment.y > 0.0) {
        float3 k = refract(-v, n, 1.0 / surface_lit_ior(a));
        float3 direction = dot(k, k) > 0.0 ? k : -v;
        background = scene_specular_environment(direction, roughness) * frame.environment.y;
    }
    SurfaceLitLightingComponents result = {lit * a.coverage + background * trans + a.emissive,
        diffuse_coefficient * a.coverage, non_diffuse * a.coverage + background * trans + a.emissive};
    return result;
}

uint engine_coverage(float opacity, float opacity_ddx, float opacity_ddy, float cutoff) {
    uint count = max(frame.light_count.z, 1u), mask = 0u;
    for (uint i = 0u; i < min(count, 32u); i += 1u) {
        float2 offset = engine_sample_offset(count, i);
        if (opacity + offset.x * opacity_ddx + offset.y * opacity_ddy >= cutoff) mask |= 1u << i;
    }
    return mask;
}
float2 engine_sample_offset(uint count, uint i) {
    if (count == 2u) return i == 0u ? float2(0.25, 0.25) : float2(-0.25, -0.25);
    if (count == 4u) {
        switch (i) {
        case 0u: return float2(-0.125, -0.375);
        case 1u: return float2(0.375, -0.125);
        case 2u: return float2(-0.375, 0.125);
        default: return float2(0.125, 0.375);
        }
    }
    return 0.0;
}

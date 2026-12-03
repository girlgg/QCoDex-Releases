typedef qcm_EyeAttributes SurfaceEyeAttributes;
typedef SurfaceEyeAttributes MaterialAttributes;

qcm_EyeBasis qcm_eye_source_basis(Surface s);
qcm_EyeAttributes qcm_eye_evaluate_with_basis(Surface s, float source_roughness, qcm_EyeBasis basis);
SurfaceEyeAttributes eye_current_evaluate_material(Surface s) {
#ifdef QCODEX_MATERIAL_RAY_STAGE
    // A ray has no pixel footprint; native base r4 is retained as a fourth
    // power, without importing a capture's derivative or a compute quad.
    precise float roughness = sqrt(sqrt(8.099999604382901e-7));
#else
    precise float3 n = s.world_normal * select(s.front_facing, 1.0, -1.0);
    precise float roughness = qcm_eye_roughness(n, params.derivative_scale);
#endif
    return qcm_eye_evaluate_with_basis(s, roughness, qcm_eye_source_basis(s));
}

// Current PS d7add8: the material distribution at %2683..2708 uses true
// Sqrt and an upper cap. It must not inherit PS592809's integer bit sqrt.
// Incoming directions and flux units belong to the workbench integrator.
float eye_current_distribution(float roughness, float nh, float nv, float nl) {
    precise float r = max(roughness, 0.029999999329447746);
    precise float r2 = r * r;
    precise float r4 = r2 * r2;
    precise float nh2 = nh * nh;
    precise float denominator = r4 * nh2 + (1.0 - nh2);
    precise float inverse_r4 = 1.0 - r4;
    precise float view = sqrt((nv * nv) * inverse_r4 + r4) * abs(nl);
    precise float light = sqrt((abs(nl) * abs(nl)) * inverse_r4 + r4) * nv;
    precise float visibility = light + view;
    precise float divisor = max((denominator * denominator * 2.0) * visibility, asfloat(0x00800000u));
    return min((1.0 / divisor) * r4, 65504.0);
}

float3 eye_current_specular(float3 n, float3 v, float3 l, SurfaceEyeAttributes a) {
    precise float nl = saturate(dot(n, l));
    precise float nv = saturate(dot(n, v));
    precise float3 sum = v + l;
    precise float magnitude = dot(sum, sum);
    if (nl == 0.0 || magnitude <= 0.0) {
        return 0.0;
    }
    precise float3 h = sum * rsqrt(magnitude);
    precise float distribution = eye_current_distribution(a.roughness, dot(n, h), nv, nl);
    // %2709..2721 at zero analytic lamp width. The source bit reciprocal
    // correction is retained; p * bit_rcp(p) is not silently replaced by 1.
    precise float r = max(a.roughness, 0.029999999329447746);
    precise float r2 = r * r;
    precise float r4 = r2 * r2;
    precise float p = asfloat(int(float(asint(r4)) * 0.748924970626831 + 267468320.0));
    precise float correction = p * asfloat(2129859010 - asint(p));
    // /PI is the workbench's directional-flux measure adapter, not a
    // recovered claim about the native light descriptor's upstream units.
    return qcm_eye_fresnel(dot(v, h), a.fresnel_fit) * (distribution * correction * nl / PI);
}

/** @brief 当前 Eye 工作台响应的原总值及显式原色 C 的 K、独立项 N；不除 C 或相减 HDR。 */
struct EyeCurrentLightingComponents {
    float3 combined;
    float3 diffuse_coefficient;
    float3 non_diffuse;
};

/** @brief 只提取已有方向响应中的显式 albedo 因子；combined 保留旧乘加次序。 */
EyeCurrentLightingComponents eye_current_response_components(Surface s, SurfaceEyeAttributes a, float3 l) {
    precise float3 f = qcm_eye_fresnel(dot(s.view_dir, a.outer_normal), a.fresnel_fit);
    precise float3 view_energy = 1.0 - qcm_eye_fresnel(dot(s.view_dir, a.geometric_normal), a.fresnel_fit);
    // Current PS %2406..2584 retains the sclera/iris directional response.
    // Its angular coefficient already includes the incoming direction.
    precise float3 direct = qcm_eye_direct(l, view_energy, a);
    precise float3 diffuse = direct * a.albedo * (1.0 - f) / PI;
    precise float3 specular = eye_current_specular(a.outer_normal, s.view_dir, l, a);
    EyeCurrentLightingComponents result;
    result.combined = (diffuse + specular) * params.instance_radiance_scale;
    result.diffuse_coefficient = (direct * (1.0 - f) / PI) * params.instance_radiance_scale;
    result.non_diffuse = specular * params.instance_radiance_scale;
    return result;
}

float3 eye_current_response(Surface s, SurfaceEyeAttributes a, float3 l) {
    return eye_current_response_components(s, a, l).combined;
}

float engine_opacity(SurfaceEyeAttributes a) {
    return 1.0;
}
uint engine_coverage(float opacity, float dx, float dy, float cutoff) {
    return opacity >= cutoff ? 0xffffffffu : 0u;
}
float3 engine_debug(Surface s, SurfaceEyeAttributes a, float mode) {
    if (mode == 1.0) {
        return a.albedo;
    }
    if (mode == 2.0) {
        return a.outer_normal * 0.5 + 0.5;
    }
    if (mode == 3.0) {
        return a.roughness;
    }
    if (mode == 4.0) {
        return qcm_eye_f0(a.fresnel_fit);
    }
    if (mode == 5.0) {
        return 1.0;
    }
    return a.emissive;
}
/** @brief 同一帧真实预览光源与环境的 K/N；原发光只归独立项，signed scattering LUT 不夹零。 */
EyeCurrentLightingComponents eye_current_lighting_components(Surface s, SurfaceEyeAttributes a) {
    precise float3 lit = 0.0;
    precise float3 coefficient = 0.0;
    precise float3 non_diffuse = 0.0;
    for (uint i = 0u; i < frame.light_count.x; ++i) {
        LightGpu light = lights[i];
        precise float3 l = normalize(light.source.xyz);
        precise float attenuation = 1.0;
        if (light.source.w > 0.5) {
            precise float3 delta = light.source.xyz - s.world_position;
            precise float distance_squared = max(dot(delta, delta), 0.0001);
            l = delta * rsqrt(distance_squared);
            attenuation = max(length(cross(light.axis_u.xyz, light.axis_v.xyz)), 0.0001) / distance_squared;
        }
        EyeCurrentLightingComponents response = eye_current_response_components(s, a, l);
        lit += response.combined * light.radiance.xyz * attenuation;
        coefficient += response.diffuse_coefficient * light.radiance.xyz * attenuation;
        non_diffuse += response.non_diffuse * light.radiance.xyz * attenuation;
    }
    if (frame.environment.y > 0.0) {
        uint width, height, levels;
        environment_specular.GetDimensions(0u, width, height, levels);
        precise float3 f = qcm_eye_fresnel(dot(s.view_dir, a.outer_normal), a.fresnel_fit);
        precise float3 reflection = reflect(-s.view_dir, a.outer_normal);
        precise float3 reflected = environment_specular.SampleLevel(environment_sampler,
            latlong(reflection), a.roughness * max(float(levels) - 1.0, 0.0)).rgb;
        precise float3 view_energy = 1.0 - qcm_eye_fresnel(dot(s.view_dir, a.geometric_normal), a.fresnel_fit);
        precise float3 ambient = qcm_eye_ambient(sh_irradiance(a.diffuse_normal), s.view_dir, view_energy, a);
        lit += (ambient * a.albedo * (1.0 - f) + reflected * f)
            * (frame.environment.y * params.instance_radiance_scale);
        coefficient += (ambient * (1.0 - f)) * (frame.environment.y * params.instance_radiance_scale);
        non_diffuse += (reflected * f) * (frame.environment.y * params.instance_radiance_scale);
    }
    EyeCurrentLightingComponents result;
    result.combined = lit + a.emissive * params.instance_radiance_scale;
    result.diffuse_coefficient = coefficient;
    result.non_diffuse = non_diffuse + a.emissive * params.instance_radiance_scale;
    return result;
}

float3 engine_shade(Surface s, SurfaceEyeAttributes a, bool scene) {
    return eye_current_lighting_components(s, a).combined;
}

MaterialSurfaceResponse eye_current_path_response(Surface s, MaterialAttributes a) {
    MaterialSurfaceResponse response = (MaterialSurfaceResponse)0;
    response.normal = a.outer_normal;
    response.diffuse = a.albedo;
    response.f0 = qcm_eye_f0(a.fresnel_fit);
    response.roughness = a.roughness;
    response.occlusion = 1.0;
    response.emission = a.emissive * params.instance_radiance_scale;
    return response;
}
float eye_current_path_back_probability(MaterialAttributes a) {
    // The inner diffuse normal can differ from the outer proposal normal.
    return 0.5;
}

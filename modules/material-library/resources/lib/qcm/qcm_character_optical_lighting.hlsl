// requires: qcm_thin_lighting, qcm_native_light, qcm_thin_surface, qcm_oit
// Own32ac/3c162 material kernels. Source eligibility belongs to the two
// independent provider profiles. No native frame/instance/light is supplied.

// The actual own front diffuse expression uses raw NL, not saturate(NL),
// inside its fitted power leaf. Clamping the light measure belongs downstream.
/** @brief 自身前向粗糙漫反射数值核；固定幂调用保留已有编译器静态数值策略，不声明原 GPU 测量。 */
float qcm_character_optical_diffuse(float raw_nl, float abs_nv, float roughness,
    float vh, float abs_nh) {
    qcm_NativeRoughDiffuseTerms terms = qcm_native_rough_diffuse_terms(roughness, abs_nh);
    precise float shaped = terms.numerator * terms.fit;
    precise float quotient = shaped / terms.denominator;
    precise float angular = (vh * vh) * quotient;
    precise float first = (1.0 - qcm_cached_power5(1.0 - raw_nl)) * asfloat(0x3f866666u);
    precise float second = 1.0 - qcm_cached_power5(asfloat(0x3f7fff58u) - abs_nv);
    precise float base = first * second;
    precise float correction = (angular - base) * roughness;
    precise float offset = terms.square * asfloat(0x3ec28f5cu);
    return (base + offset) + correction;
}

// Own3c16215069..15074. Its auxiliary RGB input5560..62 is NOT transmission5563..65.
// The qualified x16-clear local arm supplies its proven original literal0.
/** @brief 自身背向粗糙度；输入保留前向粗糙度和已解码反射率绿色通道，不做光滑度往返。 */
float qcm_character_optical_back_roughness(float3 auxiliary_rgb, float front_roughness,
    float reflectance_green) {
    precise float luminance = dot(auxiliary_rgb,
        float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    precise float scaled = reflectance_green * asfloat(0x40968520u);
    precise float shifted = scaled + asfloat(0x3edb1bbdu);
    precise float shape = front_roughness * shifted;
    return saturate(luminance + shape);
}

/** @brief PS32ACD 的局部侧响应，使用 R93.y 色、R87.x 色权重与 R78.r 幅度。 */
float4 qcm_character_optical_side(float3 color, uint4 r86, uint4 r87, uint4 r93, float sampled_amount) {
    precise float luminance = dot(color, float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    precise float3 normalized = 1.0;
    if (luminance > asfloat(0x33ff8cf1u)) {
        normalized = saturate((1.0 / luminance) * color);
    }
    precise float3 side_color = qcm_thin_surface_packed3(r93.y);
    precise float weight = float(r87.x >> 24u) * asfloat(0x3b808081u);
    precise float amount = float(r86.z >> 24u) * asfloat(0x3b808081u);
    return float4(side_color + (normalized - side_color) * weight, amount * sampled_amount);
}

// Finite incoming-direction kernel. Actual WB light sampling/measure replaces
// native analytic lamp integration; no native cap/width/current row is defaulted.
// The own true-Sqrt/capped DV and original3.4 Fresnel remain material responses.
/** @brief 给实际工作台入射方向计算自身前向响应；native 灯宽及场景可见性不由常量补齐。 */
qcm_ThinLightingResponse qcm_character_optical_front(float3 n, float3 v, float3 l,
    float roughness, float3 f0, float ao, float view_multiscatter, float2 light_rg, float4 side,
    float film_parameter, Texture2D<float4> film_texture, SamplerState film_sampler) {
    qcm_ThinLightingResponse result = (qcm_ThinLightingResponse)0;
    precise float raw_nl = dot(l, n);
    precise float nl = saturate(raw_nl);
    precise float raw_nv = dot(n, v);
    precise float nv = saturate(raw_nv);
    precise float3 sum = l + v;
    precise float length_squared = dot(sum, sum);
    if (nl <= 0.0 || length_squared <= 0.0) { return result; }
    precise float3 half_vector = sum * rsqrt(length_squared);
    precise float vh = dot(v, half_vector);
    precise float nh = abs(dot(n, half_vector));
    precise float diffuse = qcm_character_optical_diffuse(raw_nl, abs(raw_nv), roughness, vh, nh);
    precise float3 specular_n = normalize(n);
    precise float specular_nh = dot(specular_n, half_vector);
    precise float distribution = qcm_native_distribution(roughness, specular_nh * specular_nh,
        nv, abs(raw_nl));
    precise float3 fresnel = qcm_thin_native_fresnel(vh, f0);
    precise float3 energy = light_rg.x * f0 + light_rg.y;
    if (film_parameter > 0.0) {
        // PS22F25 applies separate half-vector and incident-angle lookups.
        precise float3 fresnel_film = film_texture.SampleLevel(film_sampler, float2(film_parameter, abs(vh)), 0.0).rgb;
        precise float3 energy_film = film_texture.SampleLevel(film_sampler, float2(film_parameter, raw_nl), 0.0).rgb;
        fresnel = saturate(fresnel + qcm_oit_film_delta(f0, fresnel_film));
        energy = saturate(energy + qcm_oit_film_delta(f0, energy_film));
    }
    precise float3 single = distribution * fresnel;
    precise float3 multi = (view_multiscatter * f0) * single;
    precise float3 specular = single + multi;
    precise float remainder = 1.0 - max(energy.x, max(energy.y, energy.z));
    precise float inverse_ao = asfloat(2129859010 - asint(1.0 - ao));
    precise float directional = saturate((nl * nl) * inverse_ao) * nl;
    result.diffuse = (remainder * diffuse) * directional;
    result.specular = specular * directional;
    if (side.w > 0.0) {
        precise float weight = qcm_cached_power5(1.0 - vh) * side.w;
        precise float remain = 1.0 - weight;
        result.diffuse *= remain;
        result.specular = (specular * remain + side.rgb * weight) * directional;
    }
    return result;
}

// Own3c162 back response is separate and has no ordinary front Fresnel term.
// Its source bit22 selects the back distribution/specular bucket; its clear arm retains diffuse transmission;
// no B81/F0DF/other PS back programme or Lambert branch grants this input domain.
/** @brief 自身负 NL 背光响应；当前文件 bit22 将其分布响应保留在 specular 累积通道。 */
qcm_ThinLightingResponse qcm_character_optical_back(float3 n, float3 v, float3 l,
    float back_roughness, float3 f0, float3 transmission, float2 back_rg, bool use_distribution) {
    qcm_ThinLightingResponse result = (qcm_ThinLightingResponse)0;
    precise float back_cosine = saturate(-dot(l, n));
    if (!use_distribution) {
        // Own C8.y22-clear path keeps first=1, second=0, energy=1.
        result.diffuse = transmission * back_cosine;
        return result;
    }
    precise float nv = saturate(dot(n, v));
    precise float3 sum = l - v;
    precise float length_squared = dot(sum, sum);
    if (back_cosine <= 0.0 || length_squared <= 0.0) { return result; }
    precise float3 half_vector = sum * rsqrt(length_squared);
    precise float3 specular_n = -normalize(n);
    precise float nh = dot(specular_n, half_vector);
    precise float distribution = qcm_native_distribution(back_roughness, nh * nh, nv, back_cosine);
    precise float3 energy = back_rg.x * f0 + back_rg.y;
    precise float remainder = 1.0 - max(energy.x, max(energy.y, energy.z));
    precise float inverse_cosine = 1.0 / max(back_cosine, asfloat(0x3a83126fu));
    precise float3 angular = qcm_thin_surface_transmission(transmission, inverse_cosine);
    precise float response = remainder * back_cosine;
    precise float3 transmitted = angular * response;
    result.specular = transmitted * distribution;
    return result;
}

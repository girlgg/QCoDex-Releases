// Shared file-local eye Fresnel and derivative roughness arithmetic.
float3 qcm_eye_f0(float h) {
    precise float h2 = h * h;
    precise float h3 = h2 * h;
    // Original float32 literals, PS 1065-1084.
    return float3(0.020020000636577606, 0.019950000569224358, 0.01964000053703785)
        + h * float3(-0.0033100000582635403, -0.0007800000021234155, 0.016119999811053276)
        + h2 * float3(0.13527999818325043, 0.17281000316143036, 0.1985200047492981)
        - h3 * float3(0.08595000207424164, 0.12687000632286072, 0.18121999502182007);
}

float3 qcm_eye_fresnel(float cosine, float h) {
    precise float c = saturate(cosine);
    precise float3 q1 = exp2((float3(-8.520000457763672, -8.34000015258789, -8.220000267028809)
        - c * float3(1.5800000429153442, 2.069999933242798, 2.2699999809265137)) * c);
    precise float3 q2 = exp2((float3(-7.039999961853027, -7.179999828338623, -7.110000133514404)
        - c * float3(2.759999990463257, 1.75, 0.8899999856948853)) * c);
    precise float3 f0 = qcm_eye_f0(h);
    return f0 + lerp(q1, q2, h * h) * (((float3)(1.0)) - f0);
}

float qcm_eye_roughness(float3 n, float derivative_scale) {
    // PS 2330-2366. cb2[13].z is an explicit preview input, not a captured
    // material value. ddx/ddy supply the renderer's pixel derivatives.
    precise float3 delta = abs(ddx_coarse(n)) + abs(ddy_coarse(n));
    precise float3 filtered = normalize(n + delta * derivative_scale * 0.3535533845424652);
    precise float r4 = max(8.099999604382901e-7 - (dot(filtered, n) - 1.0) * 0.013571701943874359, 0.0);
    return sqrt(sqrt(r4));
}

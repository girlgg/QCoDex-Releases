// requires: qcm_eye_types
// Numerical LUTs are source inputs and remain enabled with material texture display off.
// All three native t99 lookups share these coordinates (PS2693/3402/3774).
// The original signed R16_FLOAT lookup result is not saturated. Only the
// undefined zero-length XY direction gets an explicit numerical guard.
float3 qcm_eye_scatter(float3 d, float3 view_energy, qcm_EyeAttributes a) {
    precise float2 xy = float2(dot(d, a.axis_a), dot(d, a.axis_b));
    precise float2 u = xy / max(length(xy), 1e-6);
    precise float2 p = a.scatter_plane;
    precise float3 uvw = float3(0.5 - p.x * u.x + p.y * u.y, 2.0 * abs(p.x * u.y + p.y * u.x), 0.30940189957618713 + 0.6788792610168457 * dot(d, -a.axis_c));
    precise float irradiance = irradiance_texture.SampleLevel(irradiance_sampler, uvw, 0.0).r;
    precise float b = dot(d, -a.axis_b);
    precise float t = saturate(abs(b));
    precise float g = pow(saturate(1.0 - (a.iris_uv.y - 0.5) * 2.5 * sign(b)), 8.0);
    precise float k = 1.0 + t * t * (3.0 - 2.0 * t) * (1.0 - a.sclera_weight) * (g - 1.0);
    return irradiance * k * view_energy;
}

// PS2649-2831/3359-3540: colored sclera and iris lobes already include
// their angular response; no extra Lambert N.L multiplies this coefficient.
float3 qcm_eye_direct(float3 d, float3 view_energy, qcm_EyeAttributes a) {
    precise float3 z = -a.axis_c;
    precise float3 boundary = float3(0.4000000059604645, 0.3499999940395355, 0.30000001192092896);
    precise float3 cap = float3(1.2000000476837158, 1.0499999523162842, 0.9000000357627869);
    precise float3 low_scale = float3(0.9462815523147583, 1.4228657484054565, 2.2738847732543945);
    precise float3 high_scale = float3(0.9689923524856567, 0.976085901260376, 0.9823183417320251);
    precise float3 nd = max(((float3)(dot(d, a.geometric_normal))), -boundary);
    precise float3 q = nd + boundary;
    precise float3 low = low_scale * (cap - nd) * q * q * q;
    precise float3 sclera = select(nd < boundary, low, high_scale * nd);
    precise float3 tangent = cross(cross(a.geometric_normal, z), a.geometric_normal);
    sclera += saturate(dot(d, tangent)) * a.edge_weight * float3(0.14000000059604645, 0.10000000149011612, 0.07000000029802322);
    precise float3 blend = float3(0.6499999761581421, 0.550000011920929, 0.15000000596046448);
    precise float divisor = max(0.5 * (dot(d, z) + 1.0), 0.000009999999747378752);
    precise float3 wrap = ((float3)(0.0));
    for (uint channel = 0u; channel < 3u; channel++) {
        precise float3 n = normalize(lerp(a.iris_normal, z, blend[channel]));
        wrap[channel] = clamp((dot(d, n) + 1.0) / divisor - 1.0, 0.0, 2.0);
    }
    return lerp(qcm_eye_scatter(d, view_energy, a) * wrap, sclera, a.sclera_weight);
}

float3 qcm_eye_ambient(float3 input, float3 v, float3 view_energy, qcm_EyeAttributes a) {
    precise float3 irradiance = input * lerp(((float3)(1.0)), qcm_eye_scatter(v, view_energy, a), 1.0 - a.sclera_weight);
    precise float3 numerator = irradiance * float3(0.6489999890327454, 0.5750000476837158, 0.5789999961853027);
    precise float3 denominator = max(irradiance * float3(0.5789999961853027, 0.5630000233650208, 0.574999988079071), ((float3)(0.000009999999747378752)));
    return irradiance * lerp(((float3)(1.0)), numerator / denominator, a.sclera_weight);
}

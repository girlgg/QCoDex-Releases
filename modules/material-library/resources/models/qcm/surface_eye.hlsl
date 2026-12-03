typedef qcm_EyeAttributes SurfaceEyeAttributes;
// Complete value records and forward-used model/master declarations.

struct EyeSgLobe {
    float3 direction;
    float lambda;
    float3 radiance;
    float auxiliary_distance;
};
float3 qcm_eye_f0(float h);
float3 qcm_eye_fresnel(float cosine, float h);
float qcm_eye_roughness(float3 n, float derivative_scale);
float surface_eye_native_sqrt(float x);
float surface_eye_native_rcp(float x);
float surface_eye_native_pow075(float x);
float3 surface_eye_specular(float3 n, float3 v, float3 l, SurfaceEyeAttributes a);
float3 qcm_eye_scatter(float3 d, float3 view_energy, SurfaceEyeAttributes a);
float3 qcm_eye_direct(float3 d, float3 view_energy, SurfaceEyeAttributes a);
float3 qcm_eye_ambient(float3 input, float3 v, float3 view_energy, SurfaceEyeAttributes a);
EyeSgLobe EyeSgLobe_make(float3 direction, float lambda, float3 radiance, float auxiliary_distance);
float3 surface_eye_sg_extra(Surface s, SurfaceEyeAttributes a, EyeSgLobe input, float3 r, float3 t1, float3 t2, float2 axis_lambda, float amplitude);
float3 surface_eye_sg_probe(Surface s, SurfaceEyeAttributes a);
float engine_opacity(SurfaceEyeAttributes a);
float3 surface_eye_preview_incoming_diffuse(Surface s, SurfaceEyeAttributes a);
float3 engine_debug(Surface s, SurfaceEyeAttributes a, float mode);
float3 engine_shade(Surface s, SurfaceEyeAttributes a, bool scene);
uint engine_coverage(float opacity, float ddx, float ddy, float cutoff);
uint surface_eye_texture_levels(Texture2D<float4> image) { uint w,h,levels; image.GetDimensions(0u,w,h,levels); return levels; }
// PS 592809ef eye-specific surface response. Material-local F0, Fresnel fit
// and geometric-normal roughness are original formulas.
// The original iris LUT and direct/ambient scatter coefficients are retained.
// Lights, visibility and SH/environment inputs below are preview scene data.



typedef SurfaceEyeAttributes MaterialAttributes;







// Original PS bit kernels, not analytic replacements (2941-2998).
float surface_eye_native_sqrt(float x) {
    return asfloat((asint(x) >> 1u) + 532487669);
}
float surface_eye_native_rcp(float x) {
    return asfloat(2129859010 - asint(x));
}
float surface_eye_native_pow075(float x) {
    return asfloat(int(float(asint(x)) * 0.748924970626831 + 267468320.0));
}

float3 surface_eye_specular(float3 n, float3 v, float3 l, SurfaceEyeAttributes a) {
    precise float nl = saturate(dot(n, l));
    if (nl == 0.0) { return ((float3)(0.0)); }
    precise float nv = saturate(dot(n, v));
    precise float3 h0_sum = l + v;
    precise float3 h0 = h0_sum / max(length(h0_sum), 1e-6);
    precise float3 reflection = reflect(-v, n);
    precise float3 representative = reflection;
    if (dot(l, reflection) <= params.light_shape_threshold) {
        precise float3 transverse = cross(cross(l, reflection), l);
        precise float3 tangent = transverse / max(length(transverse), 1e-6);
        representative = params.light_shape_threshold * l + params.light_transverse_coefficient * tangent;
    }
    // No normalize(Lrep) before constructing Hrep on this native main-light
    // path. Zero-vector guards are preview numerical policy.
    precise float3 sum = representative + v;
    precise float3 h = sum / max(length(sum), 1e-6);
    precise float r = max(1.0 - params.light_smoothness_scale * (1.0 - a.roughness), 0.029999999329447746);
    precise float r2 = r * r;
    precise float a2 = r2 * r2;
    precise float nh = dot(normalize(n), h);
    precise float nh2 = nh * nh;
    precise float q = a2 * nh2 + (1.0 - nh2);
    precise float nv2 = nv * nv;
    precise float nl2 = nl * nl;
    precise float visibility = nl * surface_eye_native_sqrt(a2 + (1.0 - a2) * nv2)
        + nv * surface_eye_native_sqrt(a2 + (1.0 - a2) * nl2);
    precise float denominator = max(2.0 * q * q * visibility, 1.1754943508222875e-38);
    precise float p = surface_eye_native_pow075(a2);
    precise float correction = p * surface_eye_native_rcp(p + 0.3758920133113861 * params.light_width_term);
    return qcm_eye_fresnel(dot(v, h0), a.fresnel_fit) * (a2 / denominator * correction * nl);
}




EyeSgLobe EyeSgLobe_make(float3 direction, float lambda, float3 radiance, float auxiliary_distance) { EyeSgLobe result_struct = {direction, lambda, radiance, auxiliary_distance}; return result_struct; }

// Native additional-lobe response (PS4547-4796). Probe inputs are explicit
// scene parameters; this is not recovery of an original descriptor population.
float3 surface_eye_sg_extra(Surface s, SurfaceEyeAttributes a, EyeSgLobe input, float3 r, float3 t1, float3 t2, float2 axis_lambda, float amplitude) {
    precise float3 d = input.direction;
    precise float lambda = input.lambda;
    if (params.probe_local_correction > 0.5) {
        precise float3 delta = d * input.auxiliary_distance;
        precise float3 offset = params.probe_center - s.world_position + delta;
        precise float3 target_direction = offset / max(length(offset), 1e-6);
        precise float t = 0.5 + 0.4000000059604645 * saturate((lambda - 4.0) * 0.008064515888690948);
        precise float3 mixed = lerp(d, target_direction, t);
        d = mixed / max(length(mixed), 1e-6);
        precise float ratio = max(length(offset), 0.0010000000474974513) / max(length(delta), 0.0010000000474974513);
        lambda *= min(max(ratio * ratio, select(lambda > 4.0, 0.0010000000474974513, 1.0)), 4.0);
    }
    precise float3 u = d * lambda + a.outer_normal * 2.132999897003174;
    precise float u_length = length(u);
    precise float3 m = u / max(u_length, 0.0000009999999974752427);
    precise float sg_amplitude = exp2((u_length - lambda - 2.132999897003174) * 1.4426950216293335);
    precise float base_lambda = u_length * 0.5;
    precise float2 sums = ((float2)(base_lambda)) + axis_lambda;
    precise float2 lxy = base_lambda * axis_lambda / max(sums, ((float2)(0.0000009999999974752427)));
    precise float normalization = 3.1415927410125732 / sqrt(max(sums.x * sums.y, 0.00000000999999993922529));
    precise float2 projections = float2(dot(m, t1), dot(m, t2));
    precise float gaussian = exp2(-dot(lxy, projections * projections) * 1.4426950216293335);
    return sg_amplitude * amplitude * input.radiance * normalization * saturate(dot(r, m)) * gaussian;
}

float3 surface_eye_sg_probe(Surface s, SurfaceEyeAttributes a) {
    precise float3 n = a.outer_normal;
    precise float3 v = s.view_dir;
    precise float nv = saturate(dot(n, v));
    precise float4 rough_coeff = sample_sg_roughness_level(float2(saturate(a.roughness * a.roughness), 0.5), 0.0);
    float3 directions[6] = {float3(1.0, 0.0, 0.0), float3(-1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, -1.0, 0.0), float3(0.0, 0.0, 1.0), float3(0.0, 0.0, -1.0)};
    float3 coefficients[6] = {params.probe_px, params.probe_nx, params.probe_py, params.probe_ny, params.probe_pz, params.probe_nz};
    precise float3 sum = ((float3)(0.0));
    for (uint i = 0u; i < 6u; i++) {
        precise float3 d = directions[i];
        precise float4 angular = sample_sg_angular_level(float3(0.5 + 0.5 * dot(n,d), 0.5 + 0.5 * dot(v,d), nv), 0.0);
        // Signed RGBA SVD coefficients are combined before clamping.
        sum += coefficients[i] * max(dot(angular, rough_coeff), 0.0);
    }
    precise float3 r = normalize(reflect(-v,n));
    precise float r2 = a.roughness * a.roughness;
    precise float a2 = max(r2 * r2, 0.000009999999747378752);
    precise float material_lambda = 2.0 / a2;
    precise float3 t1_raw = cross(n,r);
    if (dot(t1_raw,t1_raw) < 0.0000009999999974752427) {
        t1_raw = select(abs(r.z) < 0.9990000128746033, cross(float3(0.0, 0.0, 1.0),r), cross(float3(0.0, 1.0, 0.0),r));
    }
    precise float3 t1 = normalize(t1_raw);
    precise float3 t2 = normalize(cross(r,t1));
    precise float nv_safe = max(dot(v,n), 0.00009999999747378752);
    precise float2 axis_lambda = float2(material_lambda / (8.0 * nv_safe * nv_safe), material_lambda * 0.125);
    precise float amplitude = 0.34431084990501404 / a2;
    EyeSgLobe extras[4] = {EyeSgLobe_make(params.probe_lobe0_direction,params.probe_lobe0_lambda,params.probe_lobe0_radiance,params.probe_lobe0_distance), EyeSgLobe_make(params.probe_lobe1_direction,params.probe_lobe1_lambda,params.probe_lobe1_radiance,params.probe_lobe1_distance), EyeSgLobe_make(params.probe_lobe2_direction,params.probe_lobe2_lambda,params.probe_lobe2_radiance,params.probe_lobe2_distance), EyeSgLobe_make(params.probe_lobe3_direction,params.probe_lobe3_lambda,params.probe_lobe3_radiance,params.probe_lobe3_distance)};
    for (uint i = 0u; i < 4u; i++) {
        sum += surface_eye_sg_extra(s,a,extras[i],r,t1,t2,axis_lambda,amplitude);
    }
    precise float visibility_a2 = max(r2 * r2, 0.02083333395421505);
    precise float nr = saturate(dot(n,r));
    precise float vr = 1.0 / max(sqrt(nr * nr * (1.0 - visibility_a2) + visibility_a2) + nr, 0.0010000000474974513);
    precise float vv = 1.0 / max(sqrt(nv * nv * (1.0 - visibility_a2) + visibility_a2) + nv, 0.0010000000474974513);
    return max(sum * vr * vv, ((float3)(0.0))) * abs(params.probe_scale) * params.probe_exposure_scale;
}

float engine_opacity(SurfaceEyeAttributes a) { return 1.0; }

// Independent incoming diffuse endpoints of PS592809 (5606-5614), before
// Cd or terminal entity/sqrtCd multiplication. Directions, radiances and SH
// are declared renderer preview inputs; the native t99 scattering response
// and outer/inner normals remain material formulas. This does not restore
// the game's actual light/probe/visibility population.
float3 surface_eye_preview_incoming_diffuse(Surface s, SurfaceEyeAttributes a) {
    precise float3 view_energy = ((float3)(1.0)) - qcm_eye_fresnel(dot(s.view_dir, a.geometric_normal), a.fresnel_fit);
    precise float3 direct = ((float3)(0.0));
    for (uint i = 0u; i < frame.light_count.x; i += 1u) {
        LightGpu light = lights[i];
        precise float3 l = normalize(light.source.xyz);
        precise float attenuation = 1.0;
        if (light.source.w > 0.5) {
            precise float3 delta = light.source.xyz - s.world_position;
            precise float distance_squared = max(dot(delta, delta), 0.0001);
            l = delta * rsqrt(distance_squared);
            attenuation = max(length(cross(light.axis_u.xyz, light.axis_v.xyz)), 0.0001) / distance_squared;
        }
        direct += qcm_eye_direct(l, view_energy, a) * light.radiance.xyz * attenuation;
    }
    precise float3 ambient = ((float3)(0.0));
    if (frame.environment.y > 0.0 || params.reflection_sg > 0.5) {
        ambient = qcm_eye_ambient(sh_irradiance(a.diffuse_normal), s.view_dir, view_energy, a) * frame.environment.y;
    }
    precise float3 f_outer = qcm_eye_fresnel(dot(s.view_dir, a.outer_normal), a.fresnel_fit);
    return (((float3)(1.0)) - f_outer) * (ambient + direct);
}

float3 engine_debug(Surface s, SurfaceEyeAttributes a, float mode) {
    if (mode == 1.0) { return a.albedo; }
    if (mode == 2.0) { return a.outer_normal * 0.5 + 0.5; }
    if (mode == 3.0) { return ((float3)(a.roughness)); }
    if (mode == 4.0) { return qcm_eye_f0(a.fresnel_fit); }
    if (mode == 5.0) { return ((float3)(1.0)); }
    return a.emissive;
}

float3 engine_shade(Surface s, SurfaceEyeAttributes a, bool scene) {
    precise float3 v = s.view_dir;
    precise float3 view_energy = ((float3)(1.0)) - qcm_eye_fresnel(dot(v, a.geometric_normal), a.fresnel_fit);
    precise float3 f = qcm_eye_fresnel(dot(v, a.outer_normal), a.fresnel_fit);
    precise float3 lit = ((float3)(0.0));
    for (uint i = 0u; i < frame.light_count.x; i += 1u) {
        LightGpu light = lights[i];
        precise float3 l = normalize(light.source.xyz);
        precise float attenuation = 1.0;
        if (light.source.w > 0.5) {
            precise float3 delta = light.source.xyz - s.world_position;
            precise float distance_squared = max(dot(delta, delta), 0.0001);
            l = delta * rsqrt(distance_squared);
            attenuation = max(length(cross(light.axis_u.xyz, light.axis_v.xyz)), 0.0001) / distance_squared;
        }
        precise float3 diffuse = qcm_eye_direct(l, view_energy, a) * (((float3)(1.0)) - f) * a.albedo;
        lit += (diffuse + surface_eye_specular(a.outer_normal, v, l, a)) * light.radiance.xyz * attenuation;
    }
    if (frame.environment.y > 0.0 || params.reflection_sg > 0.5) {
        precise float3 reflection = reflect(-v, a.outer_normal);
        precise float level_count = float(surface_eye_texture_levels(environment_specular));
        precise float3 env = environment_specular.SampleLevel(environment_sampler, latlong(reflection), a.roughness * max(level_count - 1.0, 0.0)).rgb;
        precise float3 ambient = qcm_eye_ambient(sh_irradiance(a.diffuse_normal), v, view_energy, a);
        precise float3 reflected = env * frame.environment.y;
        if (params.reflection_sg > 0.5) { reflected = surface_eye_sg_probe(s,a); }
        lit += ambient * a.albedo * (((float3)(1.0)) - f) * frame.environment.y + reflected * f;
    }
    // Native t11 instance +4 scales the complete ordinary colour path,
    // including direct/probe specular and iris radiance (PS5627-5633).
    return (lit + a.emissive) * params.instance_radiance_scale;
}

uint engine_coverage(float opacity, float ddx, float ddy, float cutoff) {
    return select(opacity >= cutoff, 0xffffffffu, 0u);
}
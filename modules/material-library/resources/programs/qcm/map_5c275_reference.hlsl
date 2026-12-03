// Exact program IO and complete value records.
struct fivec_vertex_input {
    [[vk::location(0)]] float3 position : TEXCOORD0; [[vk::location(3)]] float4 texcoords : TEXCOORD3;
    [[vk::location(4)]] float4 color : TEXCOORD4; [[vk::location(9)]] float4 instance0 : TEXCOORD9;
    [[vk::location(10)]] float4 instance1 : TEXCOORD10; [[vk::location(11)]] float4 instance2 : TEXCOORD11;
    [[vk::location(12)]] float4 instance3 : TEXCOORD12; [[vk::location(19)]] float4 raw_q : TEXCOORD19;
};
struct fivec_vertex_output {
    float4 clip_position : SV_Position;
    [[vk::location(0)]] sample float3 world_position : TEXCOORD0;
    [[vk::location(1)]] sample float3 raw_normal : TEXCOORD1;
    [[vk::location(2)]] sample float4 raw_tangent : TEXCOORD2;
    [[vk::location(3)]] sample float2 primary_uv : TEXCOORD3;
    [[vk::location(4)]] sample float4 color : TEXCOORD4;
    [[vk::location(5)]] float3 pre_uv_alpha : TEXCOORD5;
    [[vk::location(6)]] sample float3 selfvis_direction : TEXCOORD6;
    [[vk::location(7)]] nointerpolation float pose_scale : TEXCOORD7;
    [[vk::location(8)]] nointerpolation float pose_valid : TEXCOORD8;
};
struct fivec_fragment_output { [[vk::location(0)]] float4 color : SV_Target0; uint coverage : SV_Coverage; };
bool fivec_finite(float x);
bool fivec_pose_valid(float4x4 m);
qcm_5c275_raw fivec_raw();
fivec_vertex_output fivec_vertex(fivec_vertex_input input);
Surface fivec_surface(fivec_vertex_output input, bool front);
qcm_5c275_local fivec_local(Surface s);
float3 fivec_normal(Surface s, qcm_5c275_local c);
bool fivec_policy_valid(Surface s);
uint fivec_coverage(Surface s);
float fivec_filtered_roughness(Surface s, qcm_5c275_local c);
SurfaceLitAttributes evaluate_material(Surface s);
float3 fivec_fresnel(float3 f0, float vh);
float fivec_energy(qcm_5c275_local c, float cosine);
qcm_5c275_buckets fivec_light_response(qcm_5c275_local c, float3 n, float3 v, float3 l, float rough, float3 radiance);
qcm_5c275_buckets fivec_direct(qcm_5c275_local c, float3 n, float3 v, float3 l, float rough, float3 radiance);
qcm_5c275_buckets fivec_area(qcm_5c275_local c, float3 n, float3 v, float3 position, float rough, LightGpu light);
float3 fivec_lighting(Surface s, qcm_5c275_local c);
fivec_fragment_output fivec_fragment(fivec_vertex_output input, bool front : SV_IsFrontFace);
fivec_fragment_output fivec_wireframe(fivec_vertex_output input, bool front : SV_IsFrontFace);
uint map_5c275_reference_texture_levels(Texture2D<float4> image) { uint w,h,levels; image.GetDimensions(0u,w,h,levels); return levels; }
// Own PS5c275 main5 Opaque/NoCull/noWrite + ae58/5b49 pre0 write.
// StaticReferencePose / UnitDistance / NoWeather / NoNativeProfileVolume /
// NoGlint / NoScreen / CachedLightingReferenceLOD0 / NativeSamplerReference /
// NoDitherEngineSamples / AnalyticLightingReference / SingleOpaqueHDRComposition.
// Original runtime writers, LUTs, MRT alpha0 and compositor are not recovered.



bool fivec_finite(float x) { return x == x && abs(x) <= 3.402823466e+38; }
bool fivec_pose_valid(float4x4 m) {
    precise float3 x = engine_column4(m, 0u).xyz; precise float3 y = engine_column4(m, 1u).xyz; precise float3 z = engine_column4(m, 2u).xyz;
    precise float a = dot(x, x); precise float b = dot(y, y); precise float c = dot(z, z);
    return all(engine_column4(m, 0u) == engine_column4(m, 0u)) && all(engine_column4(m, 1u) == engine_column4(m, 1u)) && all(engine_column4(m, 2u) == engine_column4(m, 2u)) && all(engine_column4(m, 3u) == engine_column4(m, 3u))
        && all(abs(engine_column4(m, 0u)) <= ((float4)(3.402823466e+38))) && all(abs(engine_column4(m, 1u)) <= ((float4)(3.402823466e+38)))
        && all(abs(engine_column4(m, 2u)) <= ((float4)(3.402823466e+38))) && all(abs(engine_column4(m, 3u)) <= ((float4)(3.402823466e+38)))
        && fivec_finite(a) && fivec_finite(b) && fivec_finite(c)
        && a > 0.0 && b > 0.0 && c > 0.0 && abs(a - b) <= a * 0.00001 && abs(a - c) <= a * 0.00001
        && abs(dot(x, y)) <= a * 0.00001 && abs(dot(x, z)) <= a * 0.00001 && abs(dot(y, z)) <= a * 0.00001
        && dot(cross(x, y), z) > 0.0 && all(float3(engine_column4(m, 0u).w, engine_column4(m, 1u).w, engine_column4(m, 2u).w) == ((float3)(0.0))) && engine_column4(m, 3u).w == 1.0;
}
qcm_5c275_raw fivec_raw() {
    uint4 raw_words[10] = {params.constant_registers[85], params.constant_registers[86], params.constant_registers[87], params.constant_registers[88], params.constant_registers[89], params.constant_registers[90], params.constant_registers[91], params.constant_registers[92], params.constant_registers[93], params.constant_registers[95]}; return qcm_5c275_raw_make(raw_words);
}
fivec_vertex_output fivec_vertex(fivec_vertex_input input) {
    uint packed = uint(input.raw_q.x) | (uint(input.raw_q.y) << 16u);
    qcm_5c275_qframe source = qcm_5c275_qframe_decode(packed);
    float4x4 instance = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    float4x4 model = mul(frame.model, instance); precise float scale = length(engine_column4(model, 0u).xyz);
    bool valid = fivec_pose_valid(frame.model) && fivec_pose_valid(instance) && fivec_pose_valid(model) && params.reference_pose == 1u;
    float3x3 rotation = engine_columns3(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0));
    if (valid) { rotation = engine_columns3(engine_column4(model, 0u).xyz / scale, engine_column4(model, 1u).xyz / scale, engine_column4(model, 2u).xyz / scale); }
    precise float4 world = mul(model, float4(input.position, 1.0));
    fivec_vertex_output result = (fivec_vertex_output)0;
    result.clip_position = mul(frame.view_projection, world); result.world_position = world.xyz;
    result.raw_normal = mul(rotation, source.normal);
    result.raw_tangent = float4(mul(rotation, source.tangent), source.handedness);
    result.primary_uv = input.texcoords.xy;
    // Generic Source ARGB codec is A,R,G,B. Own VS literal z/w are1.
    precise float alpha = select((params.constant_registers[8].x & 0x08000000u) != 0u, 1.0, input.color.x);
    precise float red = select((params.constant_registers[8].z & 0x00400000u) != 0u, 1.0, input.color.y);
    result.color = float4(alpha, red, 1.0, 1.0);
    // UnitDistance is an explicit external fade leaf1; C8 fade21/22 raw
    // controls remain typed and byte gated, not cleared by the author.
    result.pre_uv_alpha = float3(qcm_5c275_pre_uv(input.texcoords.xy, fivec_raw()), alpha * params.reference_distance);
    result.selfvis_direction = mul(rotation, source.normal);
    result.pose_scale = scale; result.pose_valid = select(valid, 1.0, 0.0);
    return result;
}
Surface fivec_surface(fivec_vertex_output input, bool front) {
    float2 source_uv_layers[4] = {input.pre_uv_alpha.xy, input.primary_uv, ((float2)(0.0)), ((float2)(0.0))};
    float4 source_normal_transforms[3] = {(float4)0, (float4)0, (float4)0};
    float4 source_material_values[8] = {float4(input.selfvis_direction, input.pose_valid), float4(input.pre_uv_alpha, 0.0), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0))};
    return engine_stage_surface(input.world_position, input.raw_normal, input.raw_tangent, input.primary_uv, source_uv_layers, source_normal_transforms, source_material_values, input.color, normalize(frame.camera_exposure.xyz - input.world_position), front, engine_columns3(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0)), input.pose_scale);
}
qcm_5c275_local fivec_local(Surface s) {
    qcm_5c275_raw raw = fivec_raw(); precise float2 uv = qcm_5c275_main_uv(s.uv, raw);
    // Own ordinal0 eager T81.R*COLOR.x read; base count1 commits weight1.
    precise float gate = sample_l0_gate(s.uv).r * s.color.x;
    precise float tint = 1.0;
    if ((raw.w[0].x & 4096u) != 0u) { tint = sample_l0_tint(uv).r; }
    qcm_5c275_local c = qcm_5c275_local_decode(raw, sample_l0_color(uv), sample_l0_normal(uv), tint, sample_l0_mfp(uv));
    // Retain the eager gate as an independent carrier, not an opacity weight.
    c.eager_gate = gate;
    return c;
}
float3 fivec_normal(Surface s, qcm_5c275_local c) {
    precise float face_sign = select(s.front_facing, 1.0, -1.0);
    precise float3 n = s.world_normal * face_sign;
    precise float tangent_sign = select(!s.front_facing && (params.constant_registers[8].y & 4096u) != 0u, -1.0, 1.0);
    precise float3 t = s.world_tangent.xyz * tangent_sign;
    precise float3 b = cross(s.world_normal, s.world_tangent.xyz) * (s.world_tangent.w * tangent_sign);
    precise float3 local_n = normalize(float3(c.normal_xy, 1.0 - qcm_5c275_bits(0x3f19999au) * dot(c.normal_xy, c.normal_xy)));
    return normalize(t * local_n.x + b * local_n.y + n * local_n.z);
}
bool fivec_policy_valid(Surface s) {
    return params.layer_count == 1u && params.clock == 0.0 && params.reference_pose == 1u
        && all(params.reference_frame == ((uint4)(0u))) && params.reference_distance == 1.0
        && all(params.reference_weather == ((float4)(0.0))) && params.reference_profile == 0u
        && params.reference_glint == 0u && all(params.reference_screen == float4(0.0, 1.0, 0.0, 0.0))
        && params.reference_cached_lod == 0.0 && params.reference_sampler == 1u
        && all(params.reference_coverage == float4(1.0, 1.0, 0.501960813999176, 0.000001))
        && params.reference_lighting == 1u && params.reference_composition == 1u
        && all(params.reference_selfvis == float4(1.0, 1.0, 0.0, 1.0))
        && params.reference_lgv == 2097151u && params.reference_normal_derivatives == 1.0
        && (params.constant_registers[8].y & 4194304u) == 0u && s.material_values[0].w == 1.0;
}
uint fivec_coverage(Surface s) {
    precise float2 uv = s.material_values[1].xy;
    precise float2 dx = ddx_fine(uv) * params.reference_coverage.x;
    precise float2 dy = ddy_fine(uv) * params.reference_coverage.x;
    precise float width = max(sqrt(max(dot(dx * params.reference_coverage.y, dx * params.reference_coverage.y),
        dot(dy * params.reference_coverage.y, dy * params.reference_coverage.y))), params.reference_coverage.w);
    // NoDitherEngineSamples is a named finite replacement of CB2 packed
    // integer offsets/T35 pattern: engine's four 1/4-sample positions.
    precise float2 u0 = uv + dx * (-0.125) + dy * (-0.375);
    precise float2 u1 = uv + dx * 0.375 + dy * (-0.125);
    precise float2 u2 = uv + dx * (-0.375) + dy * 0.125;
    precise float2 u3 = uv + dx * 0.125 + dy * 0.375;
    precise float4 samples = float4(sample_l0_coverage_grad(u0, dx, dy).r, sample_l0_coverage_grad(u1, dx, dy).r, sample_l0_coverage_grad(u2, dx, dy).r, sample_l0_coverage_grad(u3, dx, dy).r);
    uint mask = qcm_5c275_coverage_mask(samples, width, s.material_values[1].z, params.reference_coverage.z);
    if (frame.light_count.z <= 1u) { return select(mask != 0u, 0xffffffffu, 0u); }
    if (frame.light_count.z == 4u) { return mask; }
    return 0u;
}
float fivec_filtered_roughness(Surface s, qcm_5c275_local c) {
    // Own PS %7945..7986. CB2[12].z is named1; native fast-math
    // and dynamic glint/weather roughness modifiers remain finite policies.
    precise float face_sign = select(s.front_facing, 1.0, -1.0);
    precise float3 n = normalize(s.world_normal * face_sign);
    precise float3 derivative = (abs(ddy_coarse(n)) + abs(ddx_coarse(n))) * (params.reference_normal_derivatives * 0.3535533845424652);
    precise float3 shifted = normalize(derivative + n);
    precise float rough = max(1.0 - c.gloss, 0.029999999329447746); precise float square = rough * rough;
    precise float operand = max(square * square - (dot(shifted, n) - 1.0) * 0.013571701943874359, 0.0);
    if (operand == 0.0) { return 0.0; }
    return exp2(log2(operand) * 0.25);
}
SurfaceLitAttributes evaluate_material(Surface s) {
    qcm_5c275_local c = fivec_local(s); precise float3 normal = fivec_normal(s, c);
    // Required shader-loader interface / debug projection. Actual production
    // output uses the own private buckets below, not engine_shade/evaluate_lighting.
    return SurfaceLitAttributes_make(c.rgb, c.reflectivity, c.gloss, normal, true, c.ao, c.emissive, c.opacity,
        ((float3)(0.0)), 1.0, ((float3)(0.0)), ((float3)(0.0)), ((float3)(0.0)), ((float4)(0.0)), float4(qcm_5c275_f0(c), 1.0),
        SurfaceLitSide_make(c.latent_side, c.shape, c.amount, c.presence, c.retro, true));
}
float3 fivec_fresnel(float3 f0, float vh) {
    // AnalyticLightingReference: authored replacement of external native LUT.
    precise float x = 1.0 - qcm_5c275_sat(vh); precise float x2 = x * x; precise float x5 = x2 * x2 * x;
    return f0 + (((float3)(1.0)) - f0) * x5;
}
float fivec_energy(qcm_5c275_local c, float cosine) {
    // Named LUT replacement, not a claim that native energy equals absNoL.
    precise float3 response = fivec_fresnel(qcm_5c275_f0(c), abs(cosine));
    return 1.0 - max(response.x, max(response.y, response.z));
}
qcm_5c275_buckets fivec_light_response(qcm_5c275_local c, float3 n, float3 v, float3 l, float rough, float3 radiance) {
    precise float nl_signed = dot(n, l); precise float nl = qcm_5c275_sat(nl_signed); precise float back_cos = qcm_5c275_sat(-nl_signed);
    precise float nv = max(abs(dot(n, v)), 0.000001); precise float3 sum = v + l;
    precise float3 h = n; if (dot(sum, sum) > 0.0) { h = normalize(sum); }
    precise float nh = max(dot(n, h), 0.0); precise float vh = qcm_5c275_sat(dot(v, h));
    precise float3 f = fivec_fresnel(qcm_5c275_f0(c), vh);
    precise float alpha = max(rough * rough, 0.000001); precise float a2 = alpha * alpha;
    precise float denominator = nh * nh * (a2 - 1.0) + 1.0;
    precise float distribution = a2 / max(3.1415927410125732 * denominator * denominator, 0.00000001);
    precise float k = (rough + 1.0) * (rough + 1.0) * 0.125;
    precise float geometry = (nv / (nv * (1.0 - k) + k)) * (nl / max(nl * (1.0 - k) + k, 0.00000001));
    precise float angular = qcm_5c275_angular_direct(n, v, l, h, rough, c.presence);
    precise float3 front = (((float3)(1.0)) - f) * (nl * angular * c.ao / 3.1415927410125732);
    // Own clear22 direct %13287..13299: true material Cd-dependent
    // Burley feeds D; no extra Cd here. Per-light original energy service
    // is replaced by the named analytic energy leaf at this light angle.
    precise float energy = fivec_energy(c, abs(nl_signed));
    precise float3 back = qcm_5c275_burley(c, params.constant_registers[8]) * (energy * back_cos);
    precise float3 d = (front + back) * radiance;
    precise float3 spec = distribution * geometry * f * (nl / max(4.0 * nv * nl, 0.00000001)) * radiance;
    return qcm_5c275_buckets_make(d, spec);
}
qcm_5c275_buckets fivec_direct(qcm_5c275_local c, float3 n, float3 v, float3 l, float rough, float3 radiance) {
    qcm_5c275_buckets response = fivec_light_response(c, n, v, l, rough, radiance);
    // Own %13336..13356: distinct per-light bucket caps BEFORE opacity
    // and accumulation. These are independent of the later sqrtCd caps.
    return qcm_5c275_buckets_make(min(response.diffuse, ((float3)(32255.0))) * c.opacity,
        min(response.specular, ((float3)(32255.0))) * c.opacity);
}
qcm_5c275_buckets fivec_area(qcm_5c275_local c, float3 n, float3 v, float3 position, float rough, LightGpu light) {
    // Own native area Burley D route is preserved in each quadrature ray.
    // Native integratedBack/visibility/response tables are replaced by a
    // named four-point rectangle reference, not a borrowed area formula.
    qcm_5c275_buckets result = qcm_5c275_buckets_make(((float3)(0.0)), ((float3)(0.0)));
    for (uint corner = 0u; corner < 4u; corner++) {
        precise float u = select((corner & 1u) != 0u, 0.5, -0.5); precise float w = select((corner & 2u) != 0u, 0.5, -0.5);
        precise float3 delta = light.source.xyz + light.axis_u.xyz * u + light.axis_v.xyz * w - position;
        precise float len2 = dot(delta, delta);
        if (len2 > 0.0) {
            qcm_5c275_buckets contribution = fivec_light_response(c, n, v, delta * rsqrt(len2), rough, light.radiance.rgb * (0.25 / max(len2, 0.000001)));
            result.diffuse += contribution.diffuse; result.specular += contribution.specular;
        }
    }
    // Own %14535..14555: cap the integrated emitter response, then O,
    // rather than capping each reference quadrature ray separately.
    return qcm_5c275_buckets_make(min(result.diffuse, ((float3)(32255.0))) * c.opacity,
        min(result.specular, ((float3)(32255.0))) * c.opacity);
}
float3 fivec_lighting(Surface s, qcm_5c275_local c) {
    precise float3 n = fivec_normal(s, c); precise float3 v = s.view_dir; precise float rough = fivec_filtered_roughness(s, c);
    precise float nv = qcm_5c275_sat(dot(n, v));
    qcm_5c275_buckets split = qcm_5c275_buckets_make(((float3)(0.0)), ((float3)(0.0)));
    if (frame.environment.y > 0.0) {
        // FiniteSHReference / EmptyLGV / unit visibility amplitudes. The
        // actual rawQ direction is retained; native optional SELFVIS descriptor
        // and spatial writers are not inferred from metadata.
        precise float3 incoming_front = sh_irradiance(n);
        precise float3 incoming_back = sh_irradiance(-n);
        precise float level_max = min(max(frame.environment.z, 0.0), float(map_5c275_reference_texture_levels(environment_specular) - 1u));
        precise float3 incoming_spec = environment_specular.SampleLevel(environment_sampler, latlong(reflect(-v, n)), rough * level_max).rgb;
        precise float energy = fivec_energy(c, nv); precise float grazing = qcm_5c275_grazing(c, nv);
        precise float angular = qcm_5c275_angular_environment(nv, rough, c.presence);
        precise float3 transmittance = qcm_5c275_burley(c, params.constant_registers[8]);
        // Own ordered %12800..12832 / %12887..12907, including both O
        // occurrences. Original O=1 remains independent from T72.B AO.
        precise float3 factor = transmittance * ((1.0 - grazing) * energy);
        precise float3 weight = ((float3)(1.0)) + c.opacity * (factor - ((float3)(1.0)));
        precise float3 back = (incoming_back * weight) * c.opacity;
        // Own %12800/%12801 then %12856..12860: side, existing
        // analytic energy loss, O, angular, incoming front in that order.
        precise float front_energy = (1.0 - grazing) * energy;
        precise float front_opacity = front_energy * c.opacity;
        precise float front_angular = front_opacity * angular;
        precise float3 front = incoming_front * (c.ao * front_angular);
        split.diffuse = (front + back) * frame.environment.y;
        split.specular = incoming_spec * qcm_5c275_f0(c) * frame.environment.y;
    }
    for (uint i = 0u; i < frame.light_count.x; i++) {
        LightGpu light = lights[i]; qcm_5c275_buckets contribution = (qcm_5c275_buckets)0;
        if (light.source.w > 0.5) { contribution = fivec_area(c, n, v, s.world_position, rough, light); }
        else {
            precise float len2 = dot(light.source.xyz, light.source.xyz); if (len2 <= 0.0) { continue; }
            contribution = fivec_direct(c, n, v, light.source.xyz * rsqrt(len2), rough, light.radiance.rgb);
        }
        split.diffuse += contribution.diffuse; split.specular += contribution.specular;
    }
    return qcm_5c275_merge(qcm_5c275_diffuse(c), split) + c.emissive;
}
fivec_fragment_output fivec_fragment(fivec_vertex_output input, bool front : SV_IsFrontFace) {
    Surface s = fivec_surface(input, front); qcm_5c275_local c = fivec_local(s); uint mask = fivec_coverage(s);
    // Own main eager %4508/%4509 T74 rawUV read at explicit referenceLOD0.
    // NoNativeProfileVolume makes its profile blend consumer inactive; it is
    // still an input duty, independent of NoWeather and the paired prepass.
    precise float cached = sample_l0_coverage_level(s.uv, params.reference_cached_lod).r;
    precise float3 color = fivec_lighting(s, c);
    if (!fivec_policy_valid(s) || mask == 0u || !fivec_finite(cached) || !fivec_finite(c.eager_gate)
        || !all(color == color) || any(abs(color) > ((float3)(3.402823466e+38)))) { discard; }
    fivec_fragment_output result = (fivec_fragment_output)0; precise float mode = frame.environment.w;
    result.color = float4(engine_highlight(select(mode >= 1.0 && mode <= 6.0, engine_debug(s, evaluate_material(s), mode), color)), 1.0);
    result.coverage = mask; return result;
}
fivec_fragment_output fivec_wireframe(fivec_vertex_output input, bool front : SV_IsFrontFace) {
    Surface s = fivec_surface(input, front); qcm_5c275_local c = fivec_local(s); uint mask = fivec_coverage(s);
    precise float cached = sample_l0_coverage_level(s.uv, params.reference_cached_lod).r;
    precise float3 color = fivec_lighting(s, c);
    if (!fivec_policy_valid(s) || mask == 0u || !fivec_finite(cached) || !fivec_finite(c.eager_gate)
        || !all(color == color) || any(abs(color) > ((float3)(3.402823466e+38)))) { discard; }
    fivec_fragment_output result = (fivec_fragment_output)0; result.color = float4(engine_highlight(color), 1.0); result.coverage = mask; return result;
}
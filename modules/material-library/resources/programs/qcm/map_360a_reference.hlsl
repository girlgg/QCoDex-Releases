// Exact program IO and complete value records.
struct threesixtya_vertex_input {
    [[vk::location(0)]] float3 position : TEXCOORD0; [[vk::location(3)]] float4 texcoords : TEXCOORD3;
    [[vk::location(4)]] float4 color : TEXCOORD4; [[vk::location(9)]] float4 instance0 : TEXCOORD9;
    [[vk::location(10)]] float4 instance1 : TEXCOORD10; [[vk::location(11)]] float4 instance2 : TEXCOORD11;
    [[vk::location(12)]] float4 instance3 : TEXCOORD12; [[vk::location(19)]] float4 raw_q : TEXCOORD19;
};
struct threesixtya_vertex_output {
    float4 clip_position : SV_Position;
    [[vk::location(0)]] float3 world_position : TEXCOORD0; [[vk::location(1)]] float3 raw_normal : TEXCOORD1;
    [[vk::location(2)]] float4 raw_tangent : TEXCOORD2; [[vk::location(3)]] float2 primary_uv : TEXCOORD3;
    [[vk::location(4)]] float4 color : TEXCOORD4; [[vk::location(5)]] float3 selfvis_direction : TEXCOORD5;
    [[vk::location(6)]] nointerpolation float pose_scale : TEXCOORD6;
    [[vk::location(7)]] nointerpolation float pose_valid : TEXCOORD7;
};
struct threesixtya_fragment_output { [[vk::location(0)]] float4 color : SV_Target0; uint coverage : SV_Coverage; };
bool threesixtya_finite(float x);
bool threesixtya_pose_valid(float4x4 m);
qcm_360a_raw threesixtya_raw();
threesixtya_vertex_output threesixtya_vertex(threesixtya_vertex_input input);
Surface threesixtya_surface(threesixtya_vertex_output input, bool front);
qcm_360a_local threesixtya_local(Surface s);
float3 threesixtya_normal(Surface s, qcm_360a_local c);
bool threesixtya_policy_valid(Surface s);
uint threesixtya_coverage(Surface s);
float threesixtya_filtered_roughness(Surface s, qcm_360a_local c);
SurfaceLitAttributes evaluate_material(Surface s);
float3 threesixtya_fresnel(float3 f0, float vh);
qcm_360a_buckets threesixtya_direct(qcm_360a_local c, float3 n, float3 v, float3 l, float rough, float3 radiance);
qcm_360a_buckets threesixtya_area(qcm_360a_local c, float3 n, float3 v, float3 position, float rough, LightGpu light);
float3 threesixtya_lighting(Surface s, qcm_360a_local c);
threesixtya_fragment_output threesixtya_fragment(threesixtya_vertex_output input, bool front : SV_IsFrontFace);
threesixtya_fragment_output threesixtya_wireframe(threesixtya_vertex_output input, bool front : SV_IsFrontFace);
uint map_360a_reference_texture_levels(Texture2D<float4> image) { uint w,h,levels; image.GetDimensions(0u,w,h,levels); return levels; }
// Own PS360a/VSeb02 + pre37a62/28975, finite paired reference.
// Original MRT alpha0/compositor, writers and tables remain explicitly unknown.



bool threesixtya_finite(float x) { return x == x && abs(x) <= 3.402823466e+38; }
bool threesixtya_pose_valid(float4x4 m) {
    precise float3 x = engine_column4(m, 0u).xyz; precise float3 y = engine_column4(m, 1u).xyz; precise float3 z = engine_column4(m, 2u).xyz;
    precise float a = dot(x, x); precise float b = dot(y, y); precise float c = dot(z, z);
    return all(engine_column4(m, 0u) == engine_column4(m, 0u)) && all(engine_column4(m, 1u) == engine_column4(m, 1u)) && all(engine_column4(m, 2u) == engine_column4(m, 2u)) && all(engine_column4(m, 3u) == engine_column4(m, 3u))
        && all(abs(engine_column4(m, 0u)) <= ((float4)(3.402823466e+38))) && all(abs(engine_column4(m, 1u)) <= ((float4)(3.402823466e+38)))
        && all(abs(engine_column4(m, 2u)) <= ((float4)(3.402823466e+38))) && all(abs(engine_column4(m, 3u)) <= ((float4)(3.402823466e+38)))
        && threesixtya_finite(a) && threesixtya_finite(b) && threesixtya_finite(c)
        && a > 0.0 && b > 0.0 && c > 0.0 && abs(a - b) <= a * 0.00001 && abs(a - c) <= a * 0.00001
        && abs(dot(x, y)) <= a * 0.00001 && abs(dot(x, z)) <= a * 0.00001 && abs(dot(y, z)) <= a * 0.00001
        && dot(cross(x, y), z) > 0.0 && all(float3(engine_column4(m, 0u).w, engine_column4(m, 1u).w, engine_column4(m, 2u).w) == ((float3)(0.0))) && engine_column4(m, 3u).w == 1.0;
}
qcm_360a_raw threesixtya_raw() {
    uint4 raw_words[10] = {params.constant_registers[85], params.constant_registers[86], params.constant_registers[87], params.constant_registers[88], params.constant_registers[89], params.constant_registers[90], params.constant_registers[91], params.constant_registers[92], params.constant_registers[93], params.constant_registers[95]}; return qcm_360a_raw_make(raw_words);
}
threesixtya_vertex_output threesixtya_vertex(threesixtya_vertex_input input) {
    uint packed = uint(input.raw_q.x) | (uint(input.raw_q.y) << 16u);
    qcm_360a_qframe source = qcm_360a_qframe_decode(packed);
    float4x4 instance = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    float4x4 model = mul(frame.model, instance);
    precise float scale = length(engine_column4(model, 0u).xyz);
    // Source/pose host gate is mandatory. This finite defensive gate rejects
    // a malformed normalization/placement instead of using a generic frame.
    bool valid = threesixtya_pose_valid(model) && params.reference_pose == 1u;
    float3x3 rot = engine_columns3(engine_column4(model, 0u).xyz / scale, engine_column4(model, 1u).xyz / scale, engine_column4(model, 2u).xyz / scale);
    precise float4 world = mul(model, float4(input.position, 1.0));
    threesixtya_vertex_output result_value = (threesixtya_vertex_output)0;
    result_value.clip_position = mul(frame.view_projection, world);
    result_value.world_position = world.xyz;
    result_value.raw_normal = mul(rot, source.normal);
    result_value.raw_tangent = float4(mul(rot, source.tangent), source.handedness);
    result_value.primary_uv = input.texcoords.xy;
    // Generic COLOR is [A,R,G,B]. Own prefix27 A and prefix22 R overrides.
    result_value.color = float4(select((params.constant_registers[8].x & 0x08000000u) != 0u, 1.0, input.color.x), select((params.constant_registers[8].z & 0x00400000u) != 0u, 1.0, input.color.y), input.color.zw);
    // Own rawQ normal, original inverse/forward native pose service replaced
    // by the validated reference rotation. No optional word45 mapping guessed.
    result_value.selfvis_direction = normalize(mul(rot, source.normal));
    result_value.pose_scale = scale; result_value.pose_valid = select(valid, 1.0, 0.0);
    return result_value;
}
Surface threesixtya_surface(threesixtya_vertex_output input, bool front) {
    float2 source_uv_layers[4] = {input.primary_uv, input.primary_uv, ((float2)(0.0)), ((float2)(0.0))};
    float4 source_normal_transforms[3] = {(float4)0, (float4)0, (float4)0};
    float4 source_material_values[8] = {float4(input.selfvis_direction, input.pose_valid), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0))};
    return engine_stage_surface(input.world_position, input.raw_normal, input.raw_tangent, input.primary_uv, source_uv_layers, source_normal_transforms, source_material_values, input.color, normalize(frame.camera_exposure.xyz - input.world_position), front, ((float3x3)0), input.pose_scale);
}
qcm_360a_local threesixtya_local(Surface s) {
    qcm_360a_raw raw = threesixtya_raw(); precise float2 uv = qcm_360a_main_uv(s.uv, raw);
    // First ordinal gate is eagerly read, but its weight never scales Cd.
    precise float gate = sample_l0_gate(s.uv).r;
    precise float coverage = sample_l0_coverage(uv).r;
    return qcm_360a_local_decode(raw, sample_l0_color(uv), sample_l0_normal(uv), sample_l0_side(uv), coverage);
}
float3 threesixtya_normal(Surface s, qcm_360a_local c) {
    precise float sign_face = select(s.front_facing, 1.0, -1.0);
    precise float3 n = s.world_normal * sign_face;
    precise float tb_sign = select(!s.front_facing && (params.constant_registers[8].y & 4096u) != 0u, -1.0, 1.0);
    precise float3 t = s.world_tangent.xyz * tb_sign;
    precise float3 b = cross(s.world_normal, s.world_tangent.xyz) * s.world_tangent.w * tb_sign;
    precise float3 local_n = normalize(float3(c.normal_xy, 1.0 - qcm_360a_bits(0x3f19999au) * dot(c.normal_xy, c.normal_xy)));
    return normalize(t * local_n.x + b * local_n.y + n * local_n.z);
}
bool threesixtya_policy_valid(Surface s) {
    return params.layer_count == 1u && params.clock == 0.0 && params.reference_projection == 1u
        && params.reference_lgv == 2097151u && all(params.reference_scene == ((uint4)(0u)))
        && all(params.reference_services == ((uint4)(0u))) && all(params.reference_screen == float4(0.0, 1.0, 0.0, 0.0))
        && all(params.reference_selfvis == float4(1.0, 1.0, 0.0, 1.0))
        && all(params.reference_category == float4(1.0, 0.0, 0.0, 0.0))
        && params.reference_normal_derivatives == 1.0 && s.material_values[0].w == 1.0;
}
uint threesixtya_coverage(Surface s) {
    // Own pre primaryUV: C85scale1; C89center1/scroll0/angle0/atlas1.
    precise float2 uv = qcm_360a_main_uv(s.uv, threesixtya_raw());
    precise float2 dx = ddx(uv) * params.reference_coverage.x;
    precise float2 dy = ddy(uv) * params.reference_coverage.x;
    precise float width = sqrt(max(dot(dx * params.reference_coverage.y, dx * params.reference_coverage.y), dot(dy * params.reference_coverage.y, dy * params.reference_coverage.y)));
    // Explicit FramePatternReference four offsets. Native CB2[7].w is unknown.
    precise float4 samples = float4(sample_l0_coverage_grad(uv - dx, dx, dy).r, sample_l0_coverage_grad(uv - dy, dx, dy).r, sample_l0_coverage_grad(uv + dx, dx, dy).r, sample_l0_coverage_grad(uv + dy, dx, dy).r);
    uint bits = qcm_360a_coverage_mask(samples, width, s.color.x, params.reference_coverage.z);
    if (frame.light_count.z <= 1u) { return select(bits != 0u, 0xffffffffu, 0u); }
    if (frame.light_count.z == 4u) { return bits; }
    return 0u;
}
float threesixtya_filtered_roughness(Surface s, qcm_360a_local c) {
    // Own %8704..8739 normal derivative filter, with named CB2[8].z=1.
    precise float3 n = normalize(s.world_normal);
    precise float3 derivative = (abs(ddx(n)) + abs(ddy(n))) * (params.reference_normal_derivatives * 0.3535533845424652);
    precise float3 shifted = normalize(n + derivative);
    precise float rough = max(1.0 - clamp(c.gloss, 0.0, 1.0), qcm_360a_bits(0x3cf5c28fu));
    precise float rough_squared = rough * rough;
    return pow(max(rough_squared * rough_squared - (dot(shifted, n) - 1.0) * qcm_360a_bits(0x3c5e5bd8u), 0.0), 0.25);
}
SurfaceLitAttributes evaluate_material(Surface s) {
    qcm_360a_local c = threesixtya_local(s); precise float3 n = threesixtya_normal(s, c);
    // Debug carrier adapter only. Private lighting below owns both buckets.
    return SurfaceLitAttributes_make(c.cd, c.reflectivity, c.gloss, n, true, c.ao, c.emissive, c.opacity,
        ((float3)(0.0)), 1.0, ((float3)(0.0)), ((float3)(0.0)), ((float3)(0.0)), ((float4)(0.0)), float4(qcm_360a_f0(c), 1.0),
        SurfaceLitSide_make(c.latent_side, c.shape, c.amount, c.presence, c.retro, true));
}
float3 threesixtya_fresnel(float3 f0, float vh) {
    precise float x = 1.0 - qcm_360a_sat(vh); precise float x2 = x * x; precise float x5 = x2 * x2 * x;
    return f0 + (((float3)(1.0)) - f0) * x5;
}
qcm_360a_buckets threesixtya_direct(qcm_360a_local c, float3 n, float3 v, float3 l, float rough, float3 radiance) {
    precise float nv = max(abs(dot(n, v)), 0.000001); precise float nl = max(dot(n, l), 0.0);
    precise float3 sum = v + l; precise float3 h = n; if (dot(sum, sum) > 0.0) { h = normalize(sum); }
    precise float nh = max(dot(n, h), 0.0); precise float vh = qcm_360a_sat(dot(v, h));
    precise float3 f = threesixtya_fresnel(qcm_360a_f0(c), vh);
    // FiniteAnalyticGGX replaces original lighting LUT/light table services.
    // Own local F0, gloss, AO, p0/presence, split D/S and late caps survive.
    precise float alpha = rough * rough; precise float a2 = alpha * alpha;
    precise float denom = nh * nh * (a2 - 1.0) + 1.0;
    precise float distribution = a2 / max(3.1415927410125732 * denom * denom, 0.00000001);
    precise float k = (rough + 1.0) * (rough + 1.0) * 0.125;
    precise float geometry = (nv / (nv * (1.0 - k) + k)) * (nl / max(nl * (1.0 - k) + k, 0.00000001));
    precise float angular = qcm_360a_angular_direct(n, v, l, h, rough, c.presence);
    precise float3 d = (((float3)(1.0)) - f) * (nl * angular * c.ao / 3.1415927410125732) * radiance;
    precise float3 spec = distribution * geometry * f * (nl / max(4.0 * nv * nl, 0.00000001)) * radiance;
    return qcm_360a_buckets_make(d, spec);
}
qcm_360a_buckets threesixtya_area(qcm_360a_local c, float3 n, float3 v, float3 position, float rough, LightGpu light) {
    // FiniteRectReference integrates four authored point samples. Native
    // area emitter tables/angular widths are unknown, not donor area math.
    qcm_360a_buckets result = qcm_360a_buckets_make(((float3)(0.0)), ((float3)(0.0)));
    for(uint corner = 0u; corner < 4u; corner++) {
        precise float u = select((corner & 1u) != 0u, 0.5, -0.5); precise float w = select((corner & 2u) != 0u, 0.5, -0.5);
        precise float3 delta = light.source.xyz + light.axis_u.xyz * u + light.axis_v.xyz * w - position;
        precise float d2 = dot(delta, delta);
        if (d2 > 0.0) {
            qcm_360a_buckets contribution = threesixtya_direct(c, n, v, delta * rsqrt(d2), rough, light.radiance.rgb * (0.25 / max(d2, 0.000001)));
            result.diffuse += contribution.diffuse; result.specular += contribution.specular;
        }
    }
    return result;
}
float3 threesixtya_lighting(Surface s, qcm_360a_local c) {
    precise float3 n = threesixtya_normal(s, c); precise float3 v = s.view_dir;
    precise float rough = threesixtya_filtered_roughness(s, c); precise float nv = qcm_360a_sat(dot(n, v));
    precise float face = select(s.front_facing, 1.0, -1.0);
    precise float3 direction = normalize(s.material_values[0].xyz * face);
    precise float4 moment = qcm_360a_selfvis(normalize(s.world_normal * face), direction, params.reference_selfvis.xyz);
    qcm_360a_buckets split = qcm_360a_buckets_make(((float3)(0.0)), ((float3)(0.0)));
    if (frame.environment.y > 0.0) {
        // FiniteSHReference evaluates an authored incoming SH field with the
        // live own SELFVIS moments. It is not the native LGV/probe evaluator.
        precise float selfvis_gain = qcm_360a_sat(1.0 - min(1.0, qcm_360a_sat(dot(direction, normalize(s.world_normal * face))))) + 1.0;
        precise float3 incoming = sh_irradiance(n) * (selfvis_gain * max(moment.x + dot(moment.yzw, n), 0.0) * 0.25);
        precise float level_max = min(frame.environment.z, float(map_360a_reference_texture_levels(environment_specular) - 1u));
        precise float3 incoming_spec = environment_specular.SampleLevel(environment_sampler, latlong(reflect(-v, n)), rough * max(level_max, 0.0)).rgb;
        split.diffuse = incoming * (c.ao * qcm_360a_angular_environment(nv, rough, c.presence) * frame.environment.y);
        split.specular = incoming_spec * qcm_360a_f0(c) * frame.environment.y;
    }
    for(uint i = 0u; i < frame.light_count.x; i++) {
        LightGpu light = lights[i]; qcm_360a_buckets contribution = (qcm_360a_buckets)0;
        if (light.source.w > 0.5) { contribution = threesixtya_area(c, n, v, s.world_position, rough, light); }
        else {
            precise float len2 = dot(light.source.xyz, light.source.xyz);
            if (len2 <= 0.0) { continue; }
            contribution = threesixtya_direct(c, n, v, light.source.xyz * rsqrt(len2), rough, light.radiance.rgb);
        }
        split.diffuse += contribution.diffuse; split.specular += contribution.specular;
    }
    // ReferenceNoWeather keeps the eager raw-primary post T74 read.
    precise float post_mask = sample_l0_coverage_level(s.uv, 0.0).r;
    precise float weather = float(params.reference_services.x) * post_mask;
    split.diffuse += ((float3)(weather));
    return qcm_360a_merge(qcm_360a_diffuse(c), split) + c.emissive;
}
threesixtya_fragment_output threesixtya_fragment(threesixtya_vertex_output input, bool front : SV_IsFrontFace) {
    Surface s = threesixtya_surface(input, front);
    qcm_360a_local c = threesixtya_local(s); uint mask = threesixtya_coverage(s);
    precise float3 color = threesixtya_lighting(s, c);
    if (!threesixtya_policy_valid(s) || mask == 0u || !all(color == color) || any(abs(color) > ((float3)(3.402823466e+38)))) { discard; }
    threesixtya_fragment_output result = (threesixtya_fragment_output)0;
    precise float mode = frame.environment.w;
    result.color = float4(engine_highlight(select(mode >= 1.0 && mode <= 6.0, engine_debug(s, evaluate_material(s), mode), color)), 1.0);
    result.coverage = mask; return result;
}
threesixtya_fragment_output threesixtya_wireframe(threesixtya_vertex_output input, bool front : SV_IsFrontFace) {
    Surface s = threesixtya_surface(input, front); uint mask = threesixtya_coverage(s);
    precise float3 color = threesixtya_lighting(s, threesixtya_local(s));
    if (!threesixtya_policy_valid(s) || mask == 0u || !all(color == color) || any(abs(color) > ((float3)(3.402823466e+38)))) { discard; }
    threesixtya_fragment_output result = (threesixtya_fragment_output)0; result.color = float4(engine_highlight(color), 1.0); result.coverage = mask; return result;
}
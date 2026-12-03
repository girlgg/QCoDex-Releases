// requires: qcm_map_layers
// Raw packed primary Q with sample main and centre preparation interpolation.
struct qcm_map_source_input {
    [[vk::location(0)]] float3 position : POSITION0;
    [[vk::location(3)]] float4 source_uv01 : TEXCOORD0;
    // Existing FF25 colour ABI is [A,R,G,B].
    [[vk::location(4)]] float4 source_argb : COLOR0;
    [[vk::location(9)]] float4 instance0 : TEXCOORD1;
    [[vk::location(10)]] float4 instance1 : TEXCOORD2;
    [[vk::location(11)]] float4 instance2 : TEXCOORD3;
    [[vk::location(12)]] float4 instance3 : TEXCOORD4;
    [[vk::location(19)]] float4 original_q : TEXCOORD5;
    [[vk::location(27)]] float4 source_basis0 : TEXCOORD6;
    [[vk::location(28)]] float4 source_basis1 : TEXCOORD7;
    [[vk::location(29)]] float4 source_basis2 : TEXCOORD8;
    [[vk::location(30)]] float4 source_scale : TEXCOORD9;
};
struct qcm_map_source_varyings {
    [[vk::ext_decorate(18)]] precise float4 clip_position : SV_Position;
    [[vk::location(0)]] sample float2 raw_uv : TEXCOORD0;
    [[vk::location(1)]] sample float3 raw_n : TEXCOORD1;
    [[vk::location(2)]] sample float4 raw_t : TEXCOORD2;
    [[vk::location(3)]] sample float3 world_position : TEXCOORD3;
    [[vk::location(4)]] linear float2 pre_uv : TEXCOORD4;
    [[vk::location(5)]] linear float pre_alpha : TEXCOORD5;
    [[vk::location(6)]] nointerpolation uint valid : TEXCOORD6;
};
struct qcm_map_source_qframe { float3 n; float4 t; };
bool qcm_map_source_finite(float x) { return (asuint(x) & 0x7f800000u) != 0x7f800000u; }
bool qcm_map_source_finite3(float3 x) { return all((asuint(x) & 0x7f800000u) != 0x7f800000u); }
bool qcm_map_source_finite4(float4 x) { return all((asuint(x) & 0x7f800000u) != 0x7f800000u); }
bool qcm_map_source_uv_domain(float2 x) {
    return all((asuint(x) & 0x7f800000u) != 0x7f800000u)
        && all(x >= -2147483648.0) && all(x <= 2147483520.0);
}
qcm_map_source_qframe qcm_map_source_decode_q(float2 split) {
    // Preserve the original small-Q arithmetic and handedness bit.
    uint word = uint(split.x) | (uint(split.y) << 16u);
    precise float a = float(word & 1023u) * asfloat(0x3ab53240u) + asfloat(0xbf3504f3u);
    precise float b = float((word >> 10u) & 1023u) * asfloat(0x3ab53240u) + asfloat(0xbf3504f3u);
    precise float c = float((word >> 20u) & 511u) * asfloat(0x3b355fa3u) + asfloat(0xbf3504f3u);
    precise float d = sqrt(1.0 - saturate(dot(float3(a, b, c), float3(a, b, c))));
    precise float4 q = float4(a, b, c, d);
    switch (word >> 30u) {
    case 0u: q = float4(d, a, b, c); break;
    case 1u: q = float4(a, d, b, c); break;
    case 2u: q = float4(a, b, d, c); break;
    default: break;
    }
    precise float yy = (q.y * 2.0) * q.y;
    precise float tx = (1.0 - yy) - (q.z * q.z) * 2.0;
    precise float nx = (q.w * q.y + q.z * q.x) * 2.0;
    precise float ty = (q.w * q.z + q.y * q.x) * 2.0;
    precise float ny = (q.y * 2.0) * q.z - q.w * (q.x * 2.0);
    precise float tz = q.z * (q.x * 2.0) - q.w * (q.y * 2.0);
    precise float nz = (1.0 - (q.x * 2.0) * q.x) - yy;
    qcm_map_source_qframe result;
    result.n = float3(nx, ny, nz);
    result.t = float4(tx, ty, tz, (word & 0x20000000u) != 0u ? -1.0 : 1.0); return result;
}
qcm_map_source_varyings qcm_map_source_vertex(qcm_map_source_input input, uint4 words,
    float4 uv, uint4 prefix, float external_fade) {
    float4x4 affine = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    float3x3 source_basis = engine_columns3(input.source_basis0.xyz, input.source_basis1.xyz, input.source_basis2.xyz);
    float2 split = input.original_q.xy;
    float alpha = (prefix.x & 0x08000000u) != 0u ? 1.0 : input.source_argb.x;
    bool valid = qcm_map_source_finite4(input.original_q) && all(split == floor(split))
        && all(split >= 0.0) && all(split <= 65535.0)
        && input.original_q.z == 0.0 && input.original_q.w == 0.0
        && qcm_map_source_finite3(input.position) && qcm_map_source_uv_domain(input.source_uv01.xy)
        && qcm_map_source_finite4(input.instance0) && qcm_map_source_finite4(input.instance1)
        && qcm_map_source_finite4(input.instance2) && qcm_map_source_finite4(input.instance3)
        && qcm_map_source_finite4(input.source_basis0) && input.source_basis0.w == 0.0
        && qcm_map_source_finite4(input.source_basis1) && input.source_basis1.w == 0.0
        && qcm_map_source_finite4(input.source_basis2) && input.source_basis2.w == 0.0
        && qcm_map_source_finite4(input.source_scale) && input.source_scale.x != 0.0
        && all(input.source_scale.yzw == 0.0)
        && qcm_map_source_finite3(engine_column3(frame.model_direction, 0u))
        && qcm_map_source_finite3(engine_column3(frame.model_direction, 1u))
        && qcm_map_source_finite3(engine_column3(frame.model_direction, 2u))
        && qcm_map_source_finite(alpha) && alpha >= 0.0 && alpha <= 1.0
        && qcm_map_source_finite(external_fade) && external_fade >= 0.0 && external_fade <= 1.0;
    // Position keeps its affine; normal/tangent keep the unscaled authored basis.
    precise float3x3 rotation = mul(frame.model_direction, source_basis);
    qcm_map_source_qframe q = qcm_map_source_decode_q(valid ? split : float2(0.0, 0.0));
    precise float4 world = mul(frame.model, mul(affine, float4(input.position, 1.0)));
    float2 pre = qcm_map_layer_static_uv(input.source_uv01.xy, uv, words);
    qcm_map_source_varyings output;
    output.clip_position = mul(frame.view_projection, world); output.raw_uv = input.source_uv01.xy;
    output.raw_n = mul(rotation, q.n); output.raw_t = float4(mul(rotation, q.t.xyz), q.t.w);
    output.world_position = world.xyz; output.pre_uv = pre;
    output.pre_alpha = alpha * external_fade; output.valid = valid ? 1u : 0u; return output;
}
Surface qcm_map_source_surface(qcm_map_source_varyings input, bool front) {
    float3 delta = frame.camera_exposure.xyz - input.world_position;
    bool good = input.valid == 1u && qcm_map_source_finite3(delta) && dot(delta, delta) > 0.0
        && qcm_map_source_finite3(input.raw_n) && dot(input.raw_n, input.raw_n) > 0.0
        && qcm_map_source_finite4(input.raw_t) && dot(input.raw_t.xyz, input.raw_t.xyz) > 0.0
        && qcm_map_source_uv_domain(input.raw_uv) && qcm_map_source_uv_domain(input.pre_uv)
        && qcm_map_source_finite(input.pre_alpha) && input.pre_alpha >= 0.0 && input.pre_alpha <= 1.0;
    float3 n = good ? input.raw_n : float3(0.0, 0.0, 1.0);
    float3 v = good ? delta : float3(0.0, 0.0, 1.0);
    float2 uv_layers[4] = {input.raw_uv, input.raw_uv, input.raw_uv, input.raw_uv};
    float4 normal_transforms[3] = {float4(1, 0, 0, 1), float4(1, 0, 0, 1), float4(1, 0, 0, 1)};
    float4 values[8] = {float4(input.raw_n, 0.0), input.raw_t,
        float4(input.pre_uv, input.pre_alpha, good ? 1.0 : 0.0),
        float4(0, 0, 0, 0), float4(0, 0, 0, 0), float4(0, 0, 0, 0), float4(0, 0, 0, 0), float4(0, 0, 0, 0)};
    float4 color = input.pre_alpha;
    return engine_stage_surface(input.world_position, normalize(n), input.raw_t, input.raw_uv,
        uv_layers, normal_transforms, values, color, normalize(v), front,
        float3x3(1, 0, 0, 0, 1, 0, 0, 0, 1), 1.0);
}

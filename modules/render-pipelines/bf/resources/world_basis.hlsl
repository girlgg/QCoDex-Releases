// 60b32245 根发射器。静态场仅包含已解析的单个轴对齐全局场。
#ifdef BF_WORLD_UPDATE
[[vk::binding(0, 0)]] cbuffer SimulationFrame {
    uint4 frame;
    uint4 simulation;
    uint4 batch;
    uint4 generation;
};
#else
[[vk::binding(0, 0)]] cbuffer SpawnFrame {
    uint4 frame;
    uint4 batch;
    uint4 generation;
};
#endif
[[vk::binding(1, 0)]] ByteAddressBuffer properties;
[[vk::binding(2, 0)]] RWByteAddressBuffer particles;

uint word(uint offset) {
    return properties.Load(batch.y * 1632 + offset);
}
float basisCurve(uint offset, float t) {
    float square = t * t;
    return dot(asfloat(properties.Load4(batch.y * 1632 + offset)), float4(square * t, square, t, 1));
}
float value(uint offset) {
    return asfloat(word(offset));
}
float3 vectorAt(uint offset) {
    return asfloat(properties.Load3(batch.y * 1632 + offset));
}
float noise(float x) {
    return frac(sin(x) * 43758.546875);
}
float nextAngle(float x) {
    return noise(x * 78.23300170898438);
}
// 463a74f5 %491..498 的 LegacyF32ToF16 向零截断。Vulkan PackHalf2x16
// 可能向更大绝对值舍入。以返回的半精度值比较并退回一格，符号位不变。
uint legacyHalf(float x) {
    uint bits = f32tof16(x);
    if (abs(f16tof32(bits)) > abs(x)) {
        bits -= 1u;
    }
    return bits;
}

float curve(uint offset, float t) {
    return saturate(basisCurve(offset, t));
}

// 60b32245 %171..327 与 463a74f5 %242..418 共用的球坐标采样及局部旋转。
[numthreads(64, 1, 1)]
void worldBasis(uint lane : SV_DispatchThreadID) {
#ifdef BF_WORLD_UPDATE
    if (lane >= word(372) || batch.z != 0x7fffffffu) {
        return;
    }
    uint slot = word(368) + lane;
#else
    if (lane >= batch.w || batch.z != 0x7fffffffu) {
        return;
    }
    uint slot = batch.x + lane;
#endif
    uint capacity = word(376);
    if (slot >= capacity) {
        slot -= capacity;
    }
    uint at = word(400) + slot * word(404);
    float3 a = vectorAt(0);
    float3 b = vectorAt(16);
    float3 c = vectorAt(32);
    float3 x = float3(a.x, b.x, c.x);
    float3 y = float3(a.y, b.y, c.y);
    float3 z = float3(a.z, b.z, c.z);
    uint h = ((slot + word(200)) ^ 0xa3c59ac3u) * 0x9e3779b9u;
    h = (h ^ (h >> 16)) * 0x9e3779b9u;
    h = (h ^ (h >> 16)) * 0x9e3779b9u;
    float seed = float(h) * 2.3283064365386963e-10;
    float phase = float(h) * 1.8215040142877115e-8;
    float r = noise(phase);
    float s = nextAngle(r);
    float t = nextAngle(s);
    float radius = lerp(value(540), value(544), r);
    float angle = lerp(value(548), value(552), s) * 0.01745329238474369;
    float azimuth = lerp(value(556), value(560), lerp(t, float(slot) / capacity, value(624))) * 0.01745329238474369;
    float planar = sin(angle) * radius;
    float3 offset = float3(planar * value(528) * cos(azimuth), radius * value(532) * cos(angle),
        planar * value(536) * sin(azimuth));
    float3 origin = float3(value(12), value(28), value(44));
    float3 position = float3(dot(a, offset), dot(b, offset), dot(c, offset)) + origin;
    float3 u = normalize(x);
    float3 v = normalize(y);
    float3 w = normalize(z);
    if (word(636) != 0) {
        float2 side = all(w.xz == 0) ? float2(0, 0) : normalize(float2(-w.z, w.x));
        u = float3(-side.x, 0, -side.y);
        v = float3(0, 1, 0);
        w = float3(side.y, 0, -side.x);
    }
    float3 turn;
    turn.x = nextAngle(t);
    turn.y = nextAngle(turn.x);
    turn.z = nextAngle(turn.y);
    float3 sn, cs;
    sincos(vectorAt(448) * 0.01745329238474369 * turn, sn, cs);
    float3 first = u * (cs.y * cs.z) + v * (cs.y * sn.z) - w * sn.y;
    float3 second = u * (sn.x * sn.y * cs.z - cs.x * sn.z)
        + v * (sn.x * sn.y * sn.z + cs.x * cs.z) + w * (sn.x * cs.y);
    float3 third = u * (cs.x * sn.y * cs.z + sn.x * sn.z)
        + v * (cs.x * sn.y * sn.z - sn.x * cs.z) + w * (cs.x * cs.y);
#ifdef BF_WORLD_UPDATE
    float4 oldPosition = asfloat(particles.Load4(at + 48));
    if (oldPosition.w <= 0) {
        return;
    }
    float4 oldX = asfloat(particles.Load4(at));
    float4 oldY = asfloat(particles.Load4(at + 16));
    float4 oldZ = asfloat(particles.Load4(at + 32));
    float progress = (value(204) - oldPosition.w) / value(204);
    float life = oldPosition.w;
    if (word(616) == 0) {
        float duration = max(lerp(value(612), 1.0, noise(phase + 10377.9208984375)), 1e-5);
        life -= (1.0 / duration) * asfloat(batch.x);
    }
    float3 center = position;
    if (word(620) == 0) {
        first = normalize(oldX.xyz);
        second = normalize(oldY.xyz);
        third = normalize(oldZ.xyz);
        center = oldPosition.xyz;
    }
    float scale = lerp(value(592), 1.0, noise(phase + 25122.416015625)) * value(428) * curve(596, progress);
    float weight = lerp(value(628), 1.0, nextAngle(position.x + seed)) * value(432);
    float fade = lerp(value(568), 1.0, noise(phase + 512.0009765625)) * value(564);
    if (value(572) > 0) {
        fade *= saturate(value(572) * progress);
    }
    fade *= curve(576, progress);
    particles.Store4(at, asuint(float4(first * length(oldX.xyz), oldX.w)));
    particles.Store4(at + 16, asuint(float4(second * length(oldY.xyz), oldY.w)));
    particles.Store4(at + 32, asuint(float4(third * length(oldZ.xyz), oldZ.w)));
    particles.Store4(at + 48, asuint(float4(center, life)));
    particles.Store2(at + 64, uint2(legacyHalf(scale) | (legacyHalf(weight) << 16),
        legacyHalf(value(436)) | (legacyHalf(fade) << 16)));
#else
    float width = value(416) * length(x) * lerp(value(440), 1.0, seed);
    float depth = value(420) * length(z) * lerp(value(444), 1.0, r);
    float weight = lerp(value(632), 1.0, nextAngle(position.x + seed)) * value(464);
    float rotation = value(424) * 0.01745329238474369;
    float strength = value(460);
    if (word(484) != 0) {
        float3 flow = vectorAt(472);
        if (word(468) == 0) {
            // %639..873。单场时对发射器原点作精确盒内测试，四元数为单位旋转。
            const uint field = 1280;
            float3 local = (origin + vectorAt(field + 4)) * vectorAt(field + 16);
            flow = 0;
            if ((word(field) & 17) != 0 && all(abs(local) < 0.5)) {
                float4 coord = float4(2 * local, 1);
                float3 dir = float3(dot(coord, asfloat(properties.Load4(batch.y * 1632 + field + 80))),
                    dot(coord, asfloat(properties.Load4(batch.y * 1632 + field + 96))),
                    dot(coord, asfloat(properties.Load4(batch.y * 1632 + field + 112))));
                float tick = float(word(field + 164));
                float2 phaseTime = tick * float2(0.001, 0.0013) * value(field + 140);
                float3 freq = vectorAt(field + 144);
                float3 amplitude = vectorAt(field + 128);
                float3 variation = sin(origin.zxy * freq.yxx + phaseTime.xxy) * amplitude.yxx
                    + sin(origin.yzx * freq.zzy + phaseTime.xyy) * amplitude.zzy;
                dir += variation;
                dir = length(dir) > 0 ? normalize(dir) : 0;
                float edge = 2 * max(abs(local.x), max(abs(local.y), abs(local.z)));
                float vertical = local.y + 0.5;
                float force = value(field + 160) + (0.5 - length(variation)) * value(field + 156);
                force *= curve(field + 48, edge);
                force *= curve(field + 64, vertical);
                // %1363..1379。只有一个贡献项时也保留平方累积与开方。
                float3 accumulated = dir * (force * force);
                float size = length(accumulated);
                flow = size > 0 ? normalize(accumulated) * sqrt(size) : 0;
            }
        }
        // %1381..1425。投影使用旋转后的单位基以及单独的宽度和深度。
        flow.y += value(488);
        float alongX = dot(flow, first) / max(width, 1e-5);
        float alongZ = dot(flow, third) / max(depth, 1e-5);
        rotation = alongZ == 0 ? (alongX > 0 ? -1.57079632679 : 1.57079632679)
            : atan(-alongX / alongZ) + (alongZ < 0 ? (alongX > 0 ? -3.14159265359 : 3.14159265359) : 0);
        float factor = saturate(length(flow) / value(492));
        strength *= basisCurve(496, factor);
        weight *= basisCurve(512, factor);
    }
    particles.Store4(at, asuint(float4(first * width, rotation)));
    particles.Store4(at + 16, asuint(float4(second * length(y), strength)));
    particles.Store4(at + 32, asuint(float4(third * depth, weight)));
    particles.Store4(at + 48, asuint(float4(position, value(204))));
    particles.Store2(at + 64, 0);
#endif
}

// 27309814 ProceduralSky 静态全景分支。只借用 SceneFrame 的相机逆矩阵与天空索引。
static const float PI = 3.141592653589793;
[[vk::binding(0, 0)]] cbuffer BfSkyView {
    column_major float4x4 inverse_view_projection : packoffset(c8);
    uint4 frame_sequence : packoffset(c28);
};
[[vk::binding(3, 0)]] Texture2D<float4> environment_background;
[[vk::binding(5, 0)]] SamplerState environment_sampler;

struct BfSkyVertex {
    float4 position : SV_Position;
    [[vk::location(0)]] float3 direction : TEXCOORD0;
};

BfSkyVertex bfSkyVertex(uint index : SV_VertexID, uint atlas : SV_InstanceID) {
    const float2 positions[3] = {float2(-1.0, -3.0), float2(3.0, 1.0), float2(-1.0, 1.0)};
    const float2 p = positions[index];
    const float4 near_point = mul(inverse_view_projection, float4(p, 1.0, 1.0));
    const float4 far_point = mul(inverse_view_projection, float4(p, 0.0, 1.0));
    BfSkyVertex output;
    output.position = float4(atlas == frame_sequence.w ? p : float2(0, 0), 0.0, 1.0);
    output.direction = far_point.xyz / far_point.w - near_point.xyz / near_point.w;
    return output;
}

[[vk::binding(30, 0)]] Texture2D<float4> sky_gradient;
[[vk::binding(31, 0)]] Texture2D<float4> sky_panorama_mask;
[[vk::binding(32, 0)]] Texture2D<float> sky_angle_lookup;
struct SkyPanoramaMapping {
    float4 uv;
    float4 rotation_blend;
    float4 gradient_uv;
    float4 solar_scattering;
    float4 direction_luminance;
    float4 display_scale;
};
[[vk::binding(33, 0)]] ConstantBuffer<SkyPanoramaMapping> sky_panorama_mapping;
[[vk::binding(34, 0)]] SamplerState sky_angle_sampler;

[[vk::binding(4, 0)]] cbuffer BfSkyDither {
    float sky_phase : packoffset(c49.y);
};

// cbf4d307 %433..492。主视图固定写入 FP16，三个分量各保留 10 位尾数。
float3 ditherSkyHalf(float3 color, float2 position) {
    precise float seed = position.x * 0.0671105608 + position.y * 0.00583714992 + sky_phase;
    const float3 offset = float3(0.251941085, 0.0, 0.168853834);
    precise float3 noise = frac(frac(seed + offset) * 52.9829178) - 0.5;
    const int3 delta = int3(noise * 8192.0);
    return asfloat(abs(asint(max(color, 0.0)) + delta));
}

float3 panoramaRadiance(float3 direction) {
    const float u = direction.z == 0.0 ? (direction.x < 0.0 ? 0.75 : 0.25) :
        1.0 - (atan2(direction.x, direction.z) + PI) / (2.0 * PI);
    const float angle_u = frac(direction.y * 0.4990234375 + 0.5009765625);
    const float v = 1.0 - sky_angle_lookup.SampleLevel(sky_angle_sampler, float2(angle_u, 0.5), 0.0);
    // cbf4d307 %104..136。c2 和 c4 在旋转前分别饱和。
    const float4 mapping = sky_panorama_mapping.uv;
    const float4 gradient_mapping = sky_panorama_mapping.gradient_uv;
    float2 gradient_uv = saturate(float2(u, v) * gradient_mapping.xy + gradient_mapping.zw);
    float2 panorama_uv = saturate(float2(u, v) * mapping.xy + mapping.zw);
    gradient_uv.x = (gradient_uv.x + sky_panorama_mapping.rotation_blend.x) * sky_panorama_mapping.rotation_blend.y;
    panorama_uv.x = (panorama_uv.x + sky_panorama_mapping.rotation_blend.x) * sky_panorama_mapping.rotation_blend.y;
    const float3 gradient = sky_gradient.SampleLevel(environment_sampler, gradient_uv, 0.0).rgb;
    const float3 panorama = environment_background.SampleLevel(environment_sampler, panorama_uv, 0.0).rgb;
    const float mask = sky_panorama_mask.SampleLevel(environment_sampler, panorama_uv, 0.0).r;
    const float weight = mask * sky_panorama_mapping.rotation_blend.z + sky_panorama_mapping.rotation_blend.w;
    return lerp(gradient, panorama, weight) * sky_panorama_mapping.direction_luminance.w;
}

float3 skyWithSolarPhase(float3 direction) {
    // cbf4d307 %219、%321..346、%363..382。保持分母及分子各自的饱和顺序。
    const float4 incident = sky_panorama_mapping.direction_luminance;
    const float4 scattering = sky_panorama_mapping.solar_scattering;
    const float cosine = dot(incident.xyz, direction);
    const float g = 1.0 - scattering.w;
    const float square = g * g;
    const float distance_term = saturate(1.0 + square - 2.0 * cosine * g);
    const float denominator = pow(distance_term, 1.5) * (4.0 * PI);
    const float numerator = saturate(1.0 - square);
    const float phase = denominator > 0.0 ? saturate(numerator * numerator / denominator) : 0.0;
    return panoramaRadiance(direction) + scattering.rgb * phase;
}

float4 bfPanorama(BfSkyVertex input) : SV_Target0 {
    const float3 radiance = skyWithSolarPhase(-normalize(input.direction));
    // 按与场景灯和材质相同的场景曝光输出，%497..499 限制 FP16 上界。
    const float3 color = ditherSkyHalf(radiance * sky_panorama_mapping.display_scale.x, input.position.xy);
    return float4(min(color, 65504.0), 1.0);
}

// 60544d0 的查表方向。每个组独立处理一面，读回列序在 6057d60 反转。
// 六面按实际绘制的面序和光栅列序写入，源 PS 的 Alpha 尚未确认。
[[vk::binding(35, 0), vk::image_format("rgba16f")]] RWTexture2D<float4> distantFp16;
static const float localExposure = 0.01;

// 6058fb7、6057950。默认源边长 128，前五级每面 21824 个纹素。
uint2 skyCubeAddress(uint face, uint slot) {
    uint index = face * 21824 + slot;
    return uint2(index & 127, index >> 7);
}

float3 storeDistant(uint face, uint2 pixel, uint size, uint start, float3 value) {
    float3 rgb = f16tof32(f32tof16(value));
    distantFp16[skyCubeAddress(face, start + pixel.y * size + pixel.x)] = float4(rgb, 0.0);
    return rgb;
}

uint distantFace(uint index) {
    return index < 2 ? 1 - index : index;
}

float3 distantTexel(uint face, uint2 pixel) {
    float3 ray = distantRay(distantFace(face), uint2(127 - pixel.x, pixel.y), 128);
    // 60567a7 模式 0x10。独立曝光，跳过视图太阳散射。
    float3 hdr = ditherSkyHalf(panoramaRadiance(-ray) * localExposure, float2(pixel) + 0.5);
    return storeDistant(face, pixel, 128, 0, min(hdr, 65504.0));
}

groupshared float3 distantMip[64];

// DX12 DLL 135140，CS 5186。每次派发最多生成四级，派发间重新读取半精度。
[numthreads(8, 8, 1)]
void bfDistantSky(uint3 id : SV_DispatchThreadID, uint lane : SV_GroupIndex) {
    uint2 p = id.xy * 2;
    float3 a = distantTexel(id.z, p);
    float3 b = distantTexel(id.z, p + uint2(1, 0));
    float3 c = distantTexel(id.z, p + uint2(0, 1));
    float3 d = distantTexel(id.z, p + uint2(1, 1));
    precise float3 level = (a + b + c + d) * 0.25;
    storeDistant(id.z, id.xy, 64, 16384, level);
    distantMip[lane] = level;
    [unroll]
    for (uint i = 1; i <= 3; ++i) {
        GroupMemoryBarrierWithGroupSync();
        uint stepSize = 1u << (i - 1);
        if ((lane & (9 * (2 * stepSize - 1))) == 0) {
            level = (distantMip[lane + stepSize] + level + distantMip[lane + 8 * stepSize]
                + distantMip[lane + 9 * stepSize]) * 0.25;
            distantMip[lane] = level;
            storeDistant(id.z, id.xy >> i, 64u >> i, i == 1 ? 20480 : (i == 2 ? 21504 : 21760), level);
        }
    }
}

[[vk::binding(44, 0)]] Texture2D<float4> skyCubeSource;

float3 skyCubeLoad(uint face, uint slot) {
    return skyCubeSource.Load(int3(skyCubeAddress(face, slot), 0)).rgb;
}

void storeSmallMips(uint3 id, uint lane, precise float3 level, uint base) {
    distantMip[lane] = level;
    [unroll]
    for (uint i = 1; i <= 3; ++i) {
        GroupMemoryBarrierWithGroupSync();
        uint stepSize = 1u << (i - 1);
        if ((lane & (9 * (2 * stepSize - 1))) == 0) {
            level = (distantMip[lane + stepSize] + level + distantMip[lane + 8 * stepSize]
                + distantMip[lane + 9 * stepSize]) * 0.25;
            distantMip[lane] = level;
            uint2 p = id.xy >> i;
            uint index = base + (i == 1 ? 0 : (i == 2 ? 16 : 20)) + p.y * (8u >> i) + p.x;
            distantFp16[uint2(index, id.z)] = float4(f16tof32(f32tof16(level)), 0);
        }
    }
}

// 读回取末五级，16 和 8 直接复制，余下三级从已量化的 8 继续缩小。
[numthreads(8, 8, 1)]
void bfDistantTail(uint3 id : SV_DispatchThreadID, uint lane : SV_GroupIndex) {
    [unroll]
    for (uint j = 0; j < 4; ++j) {
        uint pixel = lane + j * 64;
        distantFp16[uint2(pixel, id.z)] = float4(skyCubeLoad(id.z, 21504 + pixel), 0);
    }
    precise float3 level = skyCubeLoad(id.z, 21760 + lane);
    distantFp16[uint2(256 + lane, id.z)] = float4(level, 0);
    storeSmallMips(id, lane, level, 320);
}

uint distantEdge(inout uint slot) {
    uint size = 16;
    while (slot >= size * size) {
        slot -= size * size;
        size >>= 1;
    }
    return size;
}

// 6057cc0..6057ce0 交换前两面，6057d60..6057d68 反读列。格式 28h 单独解码。
[[vk::binding(41, 0)]] Texture2D<float4> distantStorage;
[[vk::binding(42, 0)]] RWTexture2D<float4> distantSamples;

[numthreads(64, 1, 1)]
void bfDistantReadback(uint3 id : SV_DispatchThreadID) {
    if (id.x >= 341) {
        return;
    }
    uint slot = id.x;
    uint size = distantEdge(slot);
    uint column = id.x + size - 1 - 2 * (slot % size);
    uint3 h = f32tof16(distantStorage.Load(int3(column, distantFace(id.y), 0)).rgb);
    // 6057d8a..6057dd5。零指数尾数不按标准半精度反规格化。blendps 强制 W 为 1。
    uint3 exponent = uint3((h & 0x7c00) != 0) * 0x38000000u;
    uint3 bits = ((h & 0x8000u) << 16) | (((h & 0x7fffu) << 13) + exponent);
    // 6057e69。以整数保留零指数尾数，避免 GPU 对乘法输入的 FP32 非正规数清零。
    // 当前曝光倒数为 100。尾数 ×100 再乘 2^-136，低于最小正规数时直接组成 FP32 尾数。
    uint3 scaled = (h & 1023u) * 100u;
    uint3 biased = asuint(float3(scaled)) - (136u << 23);
    uint3 normalMask = 0u - uint3(scaled >= 1024u);
    uint3 tiny = ((scaled << 13) & ~normalMask) | (biased & normalMask);
    uint3 zeroMask = 0u - uint3(exponent == 0u);
    uint3 hdr = asuint(asfloat(bits) * (1.0 / localExposure));
    distantSamples[id.xy] = float4(asfloat((hdr & ~zeroMask) | ((tiny | (bits & 0x80000000u)) & zeroMask)), 1.0);
}

// 6057fa5..60586d5 在远景样本解码后逐方向处理，低分辨率级使用自己的像素中心。
[[vk::binding(36, 0)]] Texture2D<float4> distantSource;
[[vk::binding(37, 0)]] cbuffer DistantParameters {
    float4 upperOperation;
    float4 lowerOpacity;
    float4 firstAxis;
    float4 secondAxis;
    float4 firstColor;
    float4 secondColor;
    float4 lowerOverride;
};
[[vk::binding(38, 0)]] RWTexture2D<float4> distantLighting;

float angularDistance(float3 ray, float4 axis) {
    return saturate((1.0 - max(0.0, dot(ray, axis.xyz))) * axis.w);
}

[numthreads(64, 1, 1)]
void bfDistantLighting(uint3 id : SV_DispatchThreadID) {
    if (id.x >= 341) {
        return;
    }
    uint slot = id.x;
    uint size = distantEdge(slot);
    float3 ray = distantRay(id.y, uint2(slot % size, slot / size), size);
    precise float3 rgb = distantSource.Load(int3(id.xy, 0)).rgb;
    if (upperOperation.w <= 2.0) {
        float a = angularDistance(ray, firstAxis);
        float b = 1.0 - angularDistance(ray, secondAxis);
        float t = (ray.y + 1.0) * 0.5;
        precise float3 tint = ((1.0 - t) * lowerOpacity.rgb + t * upperOperation.rgb) * max(0.0, a - b)
            + (1.0 - a) * firstColor.rgb + b * secondColor.rgb;
        if (upperOperation.w == 0.0) {
            rgb = rgb - lowerOpacity.w * rgb + lowerOpacity.w * tint;
        } else if (upperOperation.w == 1.0) {
            rgb += tint;
        } else {
            rgb *= tint;
        }
    }
    if (ray.y < 0.0 && lowerOverride.w != 0.0) {
        rgb = lowerOverride.rgb;
    }
    distantLighting[id.xy] = float4(rgb, 0.0);
}

// 61e715d..61e7175 初始环境缓存清零，6408213..64082d4 写 RGB 和相对上次缓存的平均绝对差。
// 一个组处理一个独立输入边长。面内各级使用不重叠的共享区，最后保留六个单像素。
[[vk::binding(39, 0)]] Texture2D<float4> environmentSource;
[[vk::binding(40, 0)]] RWTexture2D<float4> environmentInput;
groupshared float4 faceLevels[341];
groupshared float4 faceMeans[6];

[numthreads(64, 1, 1)]
void bfEnvironmentInput(uint3 group : SV_GroupID, uint lane : SV_GroupIndex) {
    uint edge = 16u >> group.x;
    uint area = edge * edge;
    uint sourceOffset = (256 - area) * 4 / 3;
    uint base = sourceOffset * 8;
    for (uint face = 0; face < 6; ++face) {
        for (uint i = lane; i < area; i += 64) {
            float3 rgb = environmentSource.Load(int3(sourceOffset + i, face, 0)).rgb;
            precise float3 delta = abs(rgb) * (1.0 / 3.0);
            precise float4 value = float4(rgb, delta.y + (delta.x + delta.z));
            faceLevels[i] = value;
            environmentInput[uint2(base + face * area + i, 0)] = value;
        }
        GroupMemoryBarrierWithGroupSync();
        uint start = 0;
        for (uint size = edge; size > 1; size >>= 1) {
            uint next = size >> 1;
            uint nextStart = start + size * size;
            if (lane < next * next) {
                uint top = start + 2 * ((lane / next) * size + lane % next);
                precise float4 avg = (faceLevels[top + 1] + faceLevels[top]
                    + faceLevels[top + size] + faceLevels[top + size + 1]) * 0.25;
                faceLevels[nextStart + lane] = avg;
                environmentInput[uint2(base + 6 * nextStart + face * next * next + lane, 0)] = avg;
            }
            GroupMemoryBarrierWithGroupSync();
            start = nextStart;
        }
        if (lane == 0) {
            faceMeans[face] = faceLevels[start];
        }
        GroupMemoryBarrierWithGroupSync();
    }
    if (lane == 0) {
        precise float4 mean = (faceMeans[4] + faceMeans[5] + faceMeans[3]
            + faceMeans[2] + faceMeans[1] + faceMeans[0]) * (1.0 / 6.0);
        environmentInput[uint2(base + 8 * area - 2, 0)] = mean;
        environmentInput[uint2(base + 8 * area - 1, 0)] = 0;
    }
}

// 62118c0..6211d30。4096 个 Halton 方向，按原始单精度顺序做角度归约。
float probeRadicalInverse(uint i, uint base) {
    precise float scale = 1.0 / float(base);
    precise float place = scale;
    precise float v = 0;
    while (i != 0) {
        v += float(i % base) * place;
        i = uint(float(i) * scale);
        place *= scale;
    }
    return v;
}

float3 angularRay(float a, float r, float z) {
    precise float x = a - floor(a * 0.159154937) * 6.283185482;
    if (x > PI) {
        x -= 6.283185482;
    }
    precise float x2 = x * x;
    precise float s = 1.36115966e-10;
    s = s * x2 - 2.47283669e-8;
    s = s * x2 + 2.75358002e-6;
    s = s * x2 - 0.000198405309;
    s = s * x2 + 0.00833332166;
    s = s * x2 - 0.166666672;
    s = (s * x2 + 1) * x;

    precise float v = abs(a) * -0.159154937;
    precise float y = abs(((v - 12582912.0) + 12582912.0 - v) - 0.5) - 0.25;
    precise float y2 = y * y;
    precise float c = y * 6.283185482;
    const float weights[9] = {-41.3417015, 81.6052475, -76.7058563, 42.0586929, -15.0946426,
        3.81995249, -0.718122303, 0.10422916, -0.0120315859};
    [unroll]
    for (uint j = 0; j < 9; ++j) {
        y *= y2;
        c += y * weights[j];
    }
    return float3(clamp(c, -1, 1) * r, s * r, z);
}

float3 defaultProbeRay(uint i) {
    precise float z = 1 - 2 * probeRadicalInverse(i, 2);
    precise float r = sqrt(max(0, 1 - z * z));
    precise float a = probeRadicalInverse(i, 3) * 6.283185482;
    return angularRay(a, r, z);
}

// 512a1e0 和 5129e50。远景六级、局部七级，首级直取，余下每级 32 个正权重方向。
[[vk::binding(45, 0)]] StructuredBuffer<float> reflectionAngles;
[[vk::binding(46, 0)]] RWTexture2D<float4> reflectionKernelOutput;

[numthreads(32, 1, 1)]
void bfReflectionKernel(uint3 id : SV_DispatchThreadID) {
    uint width, levels;
    reflectionKernelOutput.GetDimensions(width, levels);
    precise float a = float((2u << id.y) - 1u) / float(1u << levels);
    // 选择使第 32 个反射向量仍位于上半球的最小样本分母。
    uint count = 1 + uint(31 * (1 + a * a));
    precise float u = float(id.x) / count;
    precise float z2 = (1 - u) / ((a * a - 1) * u + 1);
    precise float z = sqrt(z2);
    precise float angle = float(reversebits(id.x)) * 7.31459059988282e-10 * 2;
    precise float3 h = angularRay(angle, sqrt(1 - min(z2, 1)), z);
    precise float3 ray = (z + z) * h - float3(0, 0, 1);
    precise float denom = (a * a * z - z) * z + 1;
    precise float pdf = (a * a) / (PI * denom * denom);
    precise float inv = (0.25 / saturate(dot(h, ray))) * float(count) * z * (pdf * reflectionAngles[0]);
    reflectionKernelOutput[id.xy] = float4(ray, clamp(log2(1 / inv) * 0.5, 0, float(levels + 3)));
}

// b7a3c9a7、a65afdd4。首批 128..16 与天空相同的均值树，通过地址交换面和列。
// 第二批 8..1 从量化的 16 开始，与 GI 路径的量化边界不同。
float3 reflectionHead(uint face, int2 p, uint size) {
    uint start = (16384 - size * size) * 4 / 3;
    return max(0, skyCubeLoad(distantFace(face), start + p.y * size + size - 1 - p.x));
}

[numthreads(8, 8, 1)]
void bfReflectionTail(uint3 id : SV_DispatchThreadID, uint lane : SV_GroupIndex) {
    uint2 p = id.xy * 2;
    precise float3 rgb = (reflectionHead(id.z, p, 16) + reflectionHead(id.z, p + uint2(1, 0), 16)
        + reflectionHead(id.z, p + uint2(0, 1), 16) + reflectionHead(id.z, p + 1, 16)) * 0.25;
    distantFp16[uint2(lane, id.z)] = float4(f16tof32(f32tof16(rgb)), 0);
    storeSmallMips(id, lane, rgb, 64);
}

[[vk::binding(47, 0)]] Texture2D<float4> reflectionKernel;
[[vk::binding(48, 0)]] Texture2D<float4> reflectionTail;


// 512aa50。四级为一批，批内使用未舍入值，下一批重读半精度末层。
[[vk::binding(56, 0)]] StructuredBuffer<float4> boxAxes;
[[vk::binding(57, 0)]] Texture2D<float> boxDepth;
[[vk::binding(58, 0)]] Texture2D<float> boxCoverageMask;
[[vk::binding(59, 0)]] Texture2D<float4> boxSceneLight;
[[vk::binding(60, 0)]] RWTexture2D<float4> boxExposed;

// 6071f66、625c3fb。天空绘制由 +b6 控制，只有 +b7 也开启时空背景的覆盖率才为一。
[numthreads(8, 8, 1)]
void bfBoxSkyPost(uint3 id : SV_DispatchThreadID) {
    uint2 at = uint2(id.x, id.z * 256 + id.y);
    float coverage = boxCoverageMask.Load(int3(at, 0));
    float3 light = boxSceneLight.Load(int3(at, 0)).rgb * (localExposure / sky_panorama_mapping.display_scale.x);
    uint base = uint(boxAxes[0].z);
    if (boxAxes[base + 6].x != 0 && coverage > 0 && boxDepth.Load(int3(at, 0)) == 0) {
        float3 ray = distantRay(distantFace(id.z), uint2(255 - id.x, id.y), 256);
        float3 world = ray.x * boxAxes[base + 0].xyz + ray.y * boxAxes[base + 1].xyz + ray.z * boxAxes[base + 2].xyz;
        light = min(65504, ditherSkyHalf(skyWithSolarPhase(-normalize(world)) * localExposure, id.xy + 0.5));
    }
    boxExposed[at] = float4(coverage * light, coverage);
}

[[vk::binding(49, 0)]] Texture2D<float4> boxPostSource;
[[vk::binding(50, 0)]] Texture2D<float4> boxHead;
[[vk::binding(51, 0)]] Texture2D<float4> boxTail;
groupshared float4 boxMip[64];

uint2 boxHeadAddress(uint face, uint2 p, uint size) {
    uint slot = (65536 - size * size) * 4 / 3 + p.y * size + p.x;
    return uint2(slot % 1360, face * 64 + slot / 1360);
}

float4 boxHeadPixel(uint face, uint2 p) {
    uint2 source = uint2(255 - p.x, distantFace(face) * 256 + p.y);
    float4 value = clamp(boxPostSource.Load(int3(source, 0)), 0, 65504);
    distantFp16[boxHeadAddress(face, p, 256)] = f16tof32(f32tof16(value));
    return value;
}

float4 boxLastHead(uint face, uint2 p) {
    return boxHead.Load(int3(boxHeadAddress(face, p, 32), 0));
}

uint2 boxTailAddress(uint face, uint2 p, uint size) {
    return uint2((256 - size * size) * 4 / 3 + p.y * size + p.x, face);
}

void reduceBox(uint3 id, uint lane, precise float4 value, bool head) {
    boxMip[lane] = value;
    [unroll]
    for (uint i = 0; i < (head ? 2 : 3); ++i) {
        GroupMemoryBarrierWithGroupSync();
        uint s = 1u << i;
        if ((lane & (9 * (2 * s - 1))) == 0) {
            value = (value + boxMip[lane+s] + boxMip[lane+8*s] + boxMip[lane+9*s]) * 0.25;
            boxMip[lane] = value;
            uint2 address = head ? boxHeadAddress(id.z, id.xy >> (i + 1), 64u >> i)
                                 : boxTailAddress(id.z, id.xy >> (i + 1), 8u >> i);
            distantFp16[address] = f16tof32(f32tof16(value));
        }
    }
}

[numthreads(8, 8, 1)]
void bfBoxHead(uint3 id : SV_DispatchThreadID, uint lane : SV_GroupIndex) {
    uint2 p = id.xy * 2;
    precise float4 value = (boxHeadPixel(id.z, p) + boxHeadPixel(id.z, p + uint2(1, 0))
        + boxHeadPixel(id.z, p + uint2(0, 1)) + boxHeadPixel(id.z, p + 1)) * 0.25;
    distantFp16[boxHeadAddress(id.z, id.xy, 128)] = f16tof32(f32tof16(value));
    reduceBox(id, lane, value, true);
}

[numthreads(8, 8, 1)]
void bfBoxTail(uint3 id : SV_DispatchThreadID, uint lane : SV_GroupIndex) {
    uint2 p = id.xy * 2;
    precise float4 value = (boxLastHead(id.z, p) + boxLastHead(id.z, p + uint2(1, 0))
        + boxLastHead(id.z, p + uint2(0, 1)) + boxLastHead(id.z, p + 1)) * 0.25;
    distantFp16[boxTailAddress(id.z, id.xy, 16)] = f16tof32(f32tof16(value));
    reduceBox(id, lane, value, false);
}

float4 boxSmall(uint face, uint2 p, uint size) {
    return boxTail.Load(int3(boxTailAddress(face, p, size), 0));
}
float4 bfCubeTexel(uint face, int2 p, int size, uint sourceKind) {
    if (sourceKind == 2) {
        if (size >= 32) {
            return boxHead.Load(int3(boxHeadAddress(face, p, size), 0));
        }
        if (size == 1) {
            precise float4 last = (boxSmall(face, uint2(0,0), 2) + boxSmall(face, uint2(1,0), 2)
                + boxSmall(face, uint2(0,1), 2) + boxSmall(face, uint2(1,1), 2)) * 0.25;
            return f16tof32(f32tof16(last));
        }
        return boxSmall(face, p, size);
    }
    if (sourceKind == 0) {
        return float4(skyCubeLoad(face, p.y * 128 + p.x), 0);
    }
    if (size >= 16) {
        return float4(reflectionHead(face, p, size), 0);
    }
    int start = (64 - size * size) * 4 / 3;
    return reflectionTail.Load(int3(start + p.y * size + p.x, face, 0));
}

float3 probeCube(float3 d) {
    uint face;
    float2 uv = probeCubeUv(d, face);
    return cubeBilinear(face, uv, 128, 0).rgb;
}

float4 reflectionSample(float3 ray, float lod, bool localCube) {
    uint face;
    float2 uv = probeCubeUv(ray, face);
    float3 d = abs(ray);
    float2 minor = face < 2 ? d.zy : (face < 4 ? d.xz : d.xy);
    uint2 cell = uint2(minor * 22.60478973388672);
    float level = clamp(lod + reflectionAngles[1 + cell.x + cell.y * 16], 0, localCube ? 8 : 7);
    uint size = (localCube ? 256u : 128u) >> uint(level);
    uint kind = localCube ? 2 : 1;
    return lerp(cubeBilinear(face, uv, size, kind), cubeBilinear(face, uv, max(size >> 1, 1u), kind), frac(level));
}

// 8cd531c4、911f5c6e 与 44bae04e、91697abc。分离覆盖率时四个分量共享权重。
float4 convolveReflection(uint2 id, bool localCube) {
    uint size = localCube ? 256 : 128;
    uint slot = id.x;
    uint mip = 0;
    while (slot >= size * size) {
        slot -= size * size;
        size >>= 1;
        ++mip;
    }
    uint2 pixel = uint2(slot % size, slot / size);
    if (mip == 0) {
        return bfCubeTexel(id.y, pixel, size, localCube ? 2 : 1);
    }
    float3 n = distantRay(id.y, pixel, size);
    float3 t = normalize(cross(abs(n.z) < 0.999 ? float3(0, 0, 1) : float3(1, 0, 0), n));
    float3 b = cross(n, t);
    float4 total = 0;
    float weight = 0;
    [loop]
    for (uint j = 0; j < 32; ++j) {
        float4 record = reflectionKernel.Load(int3(j, mip - 1, 0));
        float3 ray = t * record.y + b * record.x + n * record.z;
        total += reflectionSample(ray, record.w, localCube) * record.z;
        weight += record.z;
    }
    return total / weight;
}

[numthreads(64, 1, 1)]
void bfReflectionCube(uint3 id : SV_DispatchThreadID) {
    if (id.x < 21840) {
        float3 rgb = convolveReflection(id.xy, false).rgb;
        distantFp16[uint2(id.x % 1365, id.y * 16 + id.x / 1365)] = float4(f16tof32(f32tof16(rgb)), 0);
    }
}

[[vk::binding(52, 0)]] RWTexture2D<float4> boxCubeOutput;
[numthreads(64, 1, 1)]
void bfBoxCube(uint3 id : SV_DispatchThreadID) {
    if (id.x < 87376) {
        boxCubeOutput[uint2(id.x % 2032, id.y * 43 + id.x / 2032)] = convolveReflection(id.xy, true);
    }
}

[[vk::binding(43, 0)]] RWTexture2D<float4> defaultProbeOutput;
groupshared float4 shL2[64][9];

// 6bb709cb，9c3061f0 只使用前四项。6212072..62120af 设置样本个数、倒数和局部曝光倒数。
[numthreads(64, 1, 1)]
void bfDefaultProbe(uint lane : SV_GroupIndex) {
    precise float4 sums[9];
    [unroll]
    for (uint j = 0; j < 9; ++j) {
        sums[j] = 0;
    }
    for (uint i = lane; i < 4096; i += 64) {
        precise float3 d = defaultProbeRay(i);
        precise float4 value = float4(probeCube(d) * (1 / localExposure), 1);
        precise float3 axis = d * 0.488602996;
        sums[0] += value * 0.282094985;
        sums[1] += value * axis.x;
        sums[2] += value * axis.y;
        sums[3] += value * axis.z;
        sums[4] += value * (d.y * d.y * 0.946175933 - 0.315391988);
        sums[5] += value * ((d.x * 1.09254801) * d.y);
        sums[6] += value * ((d.y * 1.09254801) * d.z);
        sums[7] += value * ((d.x * 1.09254801) * d.z);
        sums[8] += value * ((d.x * d.x - d.z * d.z) * 0.546274006);
    }
    [unroll]
    for (uint k = 0; k < 9; ++k) {
        shL2[lane][k] = sums[k];
    }
    for (uint stride = 32; stride > 0; stride >>= 1) {
        GroupMemoryBarrierWithGroupSync();
        if (lane < stride) {
            [unroll]
            for (uint n = 0; n < 9; ++n) {
                shL2[lane][n] += shL2[lane + stride][n];
            }
        }
    }
    if (lane == 0) {
        const float scale[9] = {0.886227012, 1.02332795, 1.02332795, 1.02332795, 0.247707993,
            0.85808599, 0.85808599, 0.85808599, 0.429042995};
        [unroll]
        for (uint m = 0; m < 9; ++m) {
            defaultProbeOutput[uint2(m, 0)] = shL2[0][m] * scale[m] * (4.0 / 4096);
        }
    }
}

// 3c1cd4d6、091dec8d。每组 64 个方向，第二遍使用相同步幅归并 96 组。
[[vk::binding(53, 0)]] Texture2D<float4> boxConvolved;
[[vk::binding(54, 0)]] RWTexture2D<float> boxSHOut;
[[vk::binding(55, 0)]] Texture2D<float> boxSHIn;
groupshared float boxCoefficients[64][9];

void reduceBoxSH(uint lane) {
    [unroll]
    for (uint stepSize = 32; stepSize > 0; stepSize >>= 1) {
        GroupMemoryBarrierWithGroupSync();
        if (lane < stepSize) {
            [unroll]
            for (uint i = 0; i < 9; ++i) {
                boxCoefficients[lane][i] += boxCoefficients[lane + stepSize][i];
            }
        }
    }
}

float boxCornerArea(float2 p) {
    return atan((p.x * p.y) * rsqrt(1 + dot(p, p)));
}

[numthreads(64, 1, 1)]
void bfBoxProject(uint index : SV_DispatchThreadID, uint lane : SV_GroupIndex) {
    uint face = index / 1024;
    uint2 pixel = uint2(index % 32, (index / 32) % 32);
    uint slot = 86016 + index % 1024;
    float3 rgb = boxConvolved.Load(int3(slot % 2032, face * 43 + slot / 2032, 0)).rgb;
    float3 d = distantRay(face, pixel, 32);
    float2 a = float2(pixel) / 16 - 1;
    float2 b = a + 0.0625;
    float area = boxCornerArea(a) - boxCornerArea(float2(a.x, b.y))
        - boxCornerArea(float2(b.x, a.y)) + boxCornerArea(b);
    float basis[9] = {0.282095, -0.488603*d.y, 0.488603*d.z, -0.488603*d.x,
        1.092548*d.x*d.y, -1.092548*d.y*d.z, 0.946175933*d.z*d.z - 0.315391988,
        -1.092548*d.x*d.z, 0.546274*(d.x*d.x - d.y*d.y)};
    [unroll]
    for (uint i = 0; i < 9; ++i) {
        boxCoefficients[lane][i] = dot(rgb * basis[i], float3(0.212672904, 0.715152204, 0.072175004)) * area;
    }
    reduceBoxSH(lane);
    if (lane == 0) {
        [unroll]
        for (uint i = 0; i < 9; ++i) {
            boxSHOut[uint2(i, index / 64)] = boxCoefficients[0][i];
        }
    }
}

float boxWindow(float cutoff, float band) {
    if (cutoff <= band) {
        return 0;
    }
    float angle = PI * band / cutoff;
    float value = sin(angle) / angle;
    return value * value * value * value;
}

// 091dec8d %624..817。沿一阶主轴旋转二阶无迹二次型，计算最小值下界。
float boxSHMinimum(float cutoff) {
    float w1 = boxWindow(cutoff, 1);
    float w2 = boxWindow(cutoff, 2);
    float3 axis = float3(-boxCoefficients[0][3], -boxCoefficients[0][1], boxCoefficients[0][2]) * w1;
    float3 n = dot(axis, axis) > 0 ? normalize(axis) : float3(0, 0, 1);
    float3 t = any(n.xz != 0) ? normalize(float3(n.z, 0, -n.x)) : float3(1, 0, 0);
    float3 b = cross(n, t);
    float xy = boxCoefficients[0][4], yz = -boxCoefficients[0][5], xz = -boxCoefficients[0][7];
    float zz = boxCoefficients[0][6] * 0.577350269;
    float delta = boxCoefficients[0][8];
    float3x3 q = float3x3(delta-zz, xy, xz, xy, -delta-zz, yz, xz, yz, 2*zz) * w2;
    float3 qn = mul(q, n);
    float zonal = 0.866025388 * dot(n, qn);
    float oblique = length(float2(dot(t, qn), dot(b, qn)));
    float planar = length(float2(0.5 * (dot(t, mul(q,t)) - dot(b, mul(q,b))), dot(t, mul(q,b))));
    float A = zonal * 0.946174741 + planar * 0.546274185;
    float B = length(axis) * 0.488602489;
    float C = boxCoefficients[0][0] * 0.282094777 - zonal * 0.315391570 - planar * 0.546274185;
    float D = 1.09254837 * oblique;
    float edge = A - B + C;
    float lower = edge;
    if (A > 0 && B <= 2*A) {
        lower = C - B*B/(4*A);
    }
    lower -= D * 0.5;
    if (lower >= 0) {
        return lower;
    }
    // %477..520。最多两步牛顿迭代，越出单位区间时使用端点。
    float z = -0.707106769;
    float result = edge;
    [unroll]
    for (uint k = 0; k < 2; ++k) {
        float s = sqrt(saturate(1-z*z));
        result = ((A*z + B + D*s)*z + C);
        float slope = D*z*(3-2*z*z) - 2*A*s*s*s;
        if (slope == 0) {
            return edge;
        }
        float stepZ = (D*(1-2*z*z) + (2*A*z+B)*s) * (z*z-1) / slope;
        z -= stepZ;
        if (abs(z) > 1) {
            return edge;
        }
        if (abs(stepZ) <= 1e-5) {
            break;
        }
    }
    return result;
}

[numthreads(64, 1, 1)]
void bfBoxNormalize(uint lane : SV_GroupIndex) {
    [unroll]
    for (uint i = 0; i < 9; ++i) {
        float v = boxSHIn.Load(int3(i, lane, 0));
        if (lane < 32) {
            v += boxSHIn.Load(int3(i, lane + 64, 0));
        }
        boxCoefficients[lane][i] = v;
    }
    reduceBoxSH(lane);
    if (lane == 0) {
        float low = 1.35496497, high = 13;
        [unroll]
        for (uint k = 0; k < 2; ++k) {
            float cutoff = (low + high) * 0.5;
            if (boxSHMinimum(cutoff) < 0) {
                high = cutoff;
            } else {
                low = cutoff;
            }
        }
        float w1 = boxWindow(low, 1), w2 = boxWindow(low, 2);
        [unroll]
        for (uint i = 0; i < 9; ++i) {
            float value = boxCoefficients[0][i];
            boxSHOut[uint2(i, 0)] = value;
            boxSHOut[uint2(i, 1)] = value * (i == 0 ? 1 : (i <= 3 ? w1 : w2)) / localExposure;
        }
    }
}

// 每视图保留已提交槽，同一帧的系数和辐亮度一起更新。
[[vk::binding(61, 0)]] Texture2D<float4> filteredBox;
[[vk::binding(62, 0)]] Texture2D<float> filteredSH;
[[vk::binding(63, 0)]] RWTexture2D<float4> boxAtlas;
[[vk::binding(64, 0)]] RWTexture2D<float> boxSHAtlas;

[numthreads(8, 8, 1)]
void bfStoreBox(uint3 id : SV_DispatchThreadID) {
    if (id.y >= 258 || boxAxes[0].w == 0) {
        return;
    }
    uint slot = uint(boxAxes[0].y);
    uint2 origin = uint2((slot & 1) * 2032, (slot >> 1) * 258);
    boxAtlas[origin + id.xy] = filteredBox.Load(int3(id.xy, 0));
    if (id.x < 9 && id.y < 2) {
        boxSHAtlas[uint2(id.x, 2 * slot + id.y)] = filteredSH.Load(int3(id.xy, 0));
    }
}

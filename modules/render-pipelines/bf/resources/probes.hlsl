// 27309814，ad830a49 的密集体积和默认探针。图集在位置方向紧排，显式读取相邻八点。
struct DenseVolume {
    float4 x, y, z;
    uint first, remap, layer, reserved;
    uint3 size;
    uint priority;
    float4 negative;
    float4 positive;
};

[[vk::binding(0, 0)]] StructuredBuffer<DenseVolume> volumes;
[[vk::binding(1, 0)]] StructuredBuffer<uint> grid;
[[vk::binding(2, 0)]] StructuredBuffer<uint> mapping;
[[vk::binding(3, 0)]] Texture2D<float4> coefficients;
cbuffer ProbeView : register(b4) {
    float3 eye : packoffset(c99);
    float sceneExposure : packoffset(c101.w);
};
[[vk::binding(5, 0)]] Texture2D<float> depthImage;
[[vk::binding(7, 0)]] Texture2D<uint4> auxiliary;
[[vk::binding(8, 0)]] Texture2D<float4> defaultProbe;
[[vk::binding(9, 0)]] Texture2D<float4> transfer;
[[vk::binding(10, 0)]] RWTexture2D<float4> irradiance;

// %548..598，每个颜色独立计算非线性响应。
float probeResponse(float4 c, float3 n) {
    float3 v = c.yzw * 0.5;
    float l = length(v);
    if (c.x < 1e-7 || l < 1e-7) {
        return max(0, c.x);
    }
    float r = l / c.x;
    float a = (1 - r) / (1 + r);
    float f = abs((dot(v / l, n) + 1) * 0.5);
    return c.x * (a + (1 - a) * (2 * r + 2) * exp2(log2(f) * (2 * r + 1)));
}

uint2 probePixel(uint index, uint layer) {
    return uint2(4 * (index & 255), layer + (index >> 8));
}

// %368..415 与 d057bc01。未取得的外部系数仅在实际插值权重非零时阻止本像素求值。
bool sampleVolume(DenseVolume volume, float3 local, out float4 r, out float4 g, out float4 b) {
    float3 p = clamp((local + 0.5) * (float3(volume.size) + 1), 1, float3(volume.size)) - 1;
    uint3 lower = uint3(p);
    float3 fraction = frac(p);
    r = g = b = 0;
    [loop]
    for (uint tap = 0; tap < 8; ++tap) {
        uint3 upper = (tap >> uint3(0, 1, 2)) & 1;
        float3 parts = select(upper != 0, fraction, 1 - fraction);
        float w = parts.x * parts.y * parts.z;
        if (w > 0) {
            uint3 q = lower + upper;
            uint index = q.x + volume.size.x * (q.y + volume.size.y * q.z);
            uint src = mapping[volume.remap + index];
            if (src == 0xffffffffu) {
                return false;
            }
            if (transfer.Load(int3(probePixel(src, volume.layer) + uint2(3, 0), 0)).x == 0) {
                return false;
            }
            int3 pixel = int3(probePixel(volume.first + index, volume.layer), 0);
            float3 c = coefficients.Load(pixel).xyz;
            float3 x = coefficients.Load(pixel + int3(1, 0, 0)).xyz;
            float3 y = coefficients.Load(pixel + int3(2, 0, 0)).xyz;
            float3 z = coefficients.Load(pixel + int3(3, 0, 0)).xyz;
            r += w * float4(c.x, x.x, y.x, z.x);
            g += w * float4(c.y, x.y, y.y, z.y);
            b += w * float4(c.z, x.z, y.z, z.z);
        }
    }
    return true;
}

[[vk::binding(11, 0)]] StructuredBuffer<uint> directory;
[[vk::binding(12, 0)]] Texture2D<float4> brickAtlas;

float4 gridSlice(uint base, float2 f, uint channel) {
    int3 p = int3((base & 255) * 4 + channel, base >> 8, 0);
    return lerp(lerp(brickAtlas.Load(p), brickAtlas.Load(p + int3(4, 0, 0)), f.x),
                lerp(brickAtlas.Load(p + int3(32, 0, 0)), brickAtlas.Load(p + int3(36, 0, 0)), f.x), f.y);
}

float4 gridTap(uint base, float3 f, uint channel) {
    return lerp(gridSlice(base, f.xy, channel), gridSlice(base + 64, f.xy, channel), f.z);
}

// 61a0ec3f %217..524。每次只看本层，完整驻留、关闭距离抖动，查找最大可用深度。
bool gridLookup(uint layer, float3 world, out float4 r, out float4 g, out float4 b) {
    r = g = b = 0;
    uint first = directory[layer * 2];
    uint low = 0, high = directory[layer * 2 + 1];
    float edge = asfloat(directory[first + 3]);
    float3 key = floor(world / edge) * edge;
    while (low < high) {
        uint mid = (low + high) >> 1;
        uint cell = first + mid * 8;
        float3 origin = asfloat(uint3(directory[cell], directory[cell + 1], directory[cell + 2]));
        if (all(origin == key)) {
            uint nodes = directory[cell + 4];
            uint indices = directory[cell + 5];
            uint brick = directory[cell + 6];
            uint levels = min(10u, directory[cell + 7]);
            float3 local = saturate((world - origin) / edge);
            uint node = nodes;
            uint address = 0;
            float3 f = 0;
            [loop]
            for (uint depth = 0; depth < levels; ++depth) {
                float3 p = local * 3;
                uint3 digit = uint3(p);
                uint bit = 1u << ((digit.x + digit.y * 3 + digit.z * 9) & 31);
                uint valid = directory[node + 3];
                if (!(valid & bit)) {
                    if (!depth) {
                        return false;
                    }
                    break;
                }
                uint mask = directory[node + 2];
                address = directory[node + 1] + countbits(valid & (bit - 1));
                f = frac(p);
                if (!(mask & bit)) {
                    break;
                }
                node = nodes + 4 * (directory[node] + countbits(mask & (bit - 1)));
                local = f;
            }
            uint pair = directory[indices + address];
            uint base = (brick + (pair & 65535)) * 512 + (pair >> 16);
            r = gridTap(base, f, 0);
            g = gridTap(base, f, 1);
            b = gridTap(base, f, 2);
            return true;
        }
        if (origin.x != key.x ? origin.x < key.x : (origin.y != key.y ? origin.y < key.y : origin.z < key.z)) {
            low = mid + 1;
        } else {
            high = mid;
        }
    }
    return false;
}

[[vk::binding(15, 0)]] StructuredBuffer<uint> probeOffset;
[[vk::binding(17, 0)]] Texture2D<uint> probeTiles;

void resolveIrradiance(uint3 id, bool useDense, bool useGrid, bool ocean) {
    uint width, height;
    depthImage.GetDimensions(width, height);
    if (id.x >= width || id.y >= height) {
        return;
    }
    uint2 dst = id.xy + uint2(0, height * id.z);
    int3 pixel = int3(id.xy, 0);
    float depth = depthImage.Load(pixel);
    if (ocean) {
        uint2 words = auxiliary.Load(pixel).xy;
        uint2 tile = id.xy >> 3;
        uint mask = probeTiles.Load(int3(tile.x >> 2, tile.y >> 1, 0));
        if ((words.x | words.y) == 0 || (mask & (1u << ((tile.x & 3) | ((tile.y & 1) << 2)))) == 0) {
            irradiance[dst] = 0;
            return;
        }
    }
    if (depth <= 0) {
        irradiance[dst] = 0;
        return;
    }
    float2 uv = (id.xy + 0.5) / float2(width, height);
    float3 clip = float3(uv * float2(2, -2) + float2(-1, 1), depth);
    precise float3 relative = float3(bfUnprojectRow(unprojectX, clip), bfUnprojectRow(unprojectY, clip),
        bfUnprojectRow(unprojectZ, clip)) * rcp(bfUnprojectRow(unprojectW, clip));
    float3 world = relative + eye;
    // 6d8a51c9 %550..561、%671..676 均使用未经法线偏移的世界位置。
    float3 n = ocean ? 0 : probeNormal(bfPackOct24(probeNormal(auxiliary.Load(pixel).xy)));
    float4 red = 0, green = 0, blue = 0;
    float total = 0;
    if (useDense) {
        float3 origin = asfloat(uint3(grid[0], grid[1], grid[2]));
        uint edge = grid[3];
        float3 scale = asfloat(uint3(grid[4], grid[5], grid[6]));
        uint3 cell = uint3(clamp((world - origin) * scale, 0, float(edge - 1)));
        uint offset = 8 + 2 * (cell.x + edge * (cell.y + edge * cell.z));
        uint start = grid[offset];
        uint count = grid[offset + 1];
        uint priority = 0xffffffffu;
        float available = 1;
        for (uint k = 0; k < count; ++k) {
            DenseVolume v = volumes[grid[start + k]];
            bool lower = v.priority < priority;
            if (lower && total >= 1) {
                break;
            }
            float4 position = float4(world + v.negative.w * n, 1);
            float3 p = float3(dot(v.x, position), dot(v.y, position), dot(v.z, position));
            float3 local = clamp(p, -0.5, 0.5);
            float3 delta = (p - local) / max(0.001, select(p < 0, v.negative.xyz, v.positive.xyz));
            float distance2 = dot(delta, delta);
            if (distance2 < 1) {
                available = lower ? max(0, 1 - total) : available;
                priority = v.priority;
                float w = available * v.positive.w * (1 - sqrt(distance2));
                float4 r, g, b;
                if (!sampleVolume(v, local, r, g, b) && w != 0) {
                    irradiance[dst] = float4(0, 0, 0, -1);
                    return;
                }
                red += w * r;
                green += w * g;
                blue += w * b;
                total += w;
            }
        }
    }
    // 23488097 %502..541、%851..887，密集体积先归一化，网格只占剩余权重。
    float amount = min(total, 1);
    float gain = amount / max(total, 1e-5);
    red *= gain;
    green *= gain;
    blue *= gain;
    float unused = 1 - amount;
    float weight = amount;
    if (useGrid && unused > 0) {
        float4 r, g, b;
        uint layer = ocean ? probeOffset[0] / height : id.z;
        if (gridLookup(layer, world + n * 0.8, r, g, b)) {
            red += r * unused;
            green += g * unused;
            blue += b * unused;
            weight = 1;
            unused = 0;
        }
    }
    float3 c = defaultProbe.Load(int3(0, 0, 0)).rgb;
    if (ocean) {
        // %623..637、%845..865 与 %1514..1523 只取三个颜色的零阶项。
        irradiance[dst] = float4(float3(red.x, green.x, blue.x) + c * unused, weight);
        return;
    }
    float3 x = defaultProbe.Load(int3(1, 0, 0)).rgb;
    float3 y = defaultProbe.Load(int3(2, 0, 0)).rgb;
    float3 z = defaultProbe.Load(int3(3, 0, 0)).rgb;
    red += float4(c.r, x.r, y.r, z.r) * unused;
    green += float4(c.g, x.g, y.g, z.g) * unused;
    blue += float4(c.b, x.b, y.b, z.b) * unused;
    float3 result = float3(probeResponse(red, n), probeResponse(green, n), probeResponse(blue, n));
    irradiance[dst] = float4(result * sceneExposure, weight);
}

[numthreads(8, 8, 1)]
void bfDenseIrradiance(uint3 id : SV_DispatchThreadID) {
    resolveIrradiance(id, true, false, false);
}

[numthreads(8, 8, 1)]
void bfOceanDenseIrradiance(uint3 id : SV_DispatchThreadID) {
    resolveIrradiance(id, true, false, true);
}

[numthreads(8, 8, 1)]
void bfGridIrradiance(uint3 id : SV_DispatchThreadID) {
    resolveIrradiance(id, false, true, false);
}

[numthreads(8, 8, 1)]
void bfOceanGridIrradiance(uint3 id : SV_DispatchThreadID) {
    resolveIrradiance(id, false, true, true);
}

[numthreads(8, 8, 1)]
void bfProbeIrradiance(uint3 id : SV_DispatchThreadID) {
    resolveIrradiance(id, true, true, false);
}

[numthreads(8, 8, 1)]
void bfOceanProbeIrradiance(uint3 id : SV_DispatchThreadID) {
    resolveIrradiance(id, true, true, true);
}

[[vk::binding(13, 0)]] Texture2D<float4> sourceRadiance;
[[vk::binding(14, 0)]] Texture2D<float4> probeLighting;
[[vk::binding(16, 0), vk::image_format("rgba16f")]] RWTexture2D<float4> resolvedRadiance;

// 61ae2fc..61ae344，完整分辨率的 DEST_ALPHA 加法路径。保留原始 RT3 供捕获及材质标识判定。
[numthreads(8, 8, 1)]
void bfComposeRadiance(uint3 id : SV_DispatchThreadID) {
    uint width, height;
    sourceRadiance.GetDimensions(width, height);
    if (id.x >= width || id.y >= height) {
        return;
    }
    float4 prior = sourceRadiance.Load(int3(id.xy, 0));
    float4 sh = probeLighting.Load(int3(id.x, id.y + probeOffset[0], 0));
    if (sh.w >= 0) {
        prior.rgb += prior.a * sh.rgb;
    }
    resolvedRadiance[id.xy] = float4(prior.rgb, 0);
}

// 放置记录的三个轴和中心。前三行 w 依次为扩展距离、渐变距离和处理空烘焙引用后的模式。
struct BfBoxPlacement {
    float4 x, y, z, center;
    float4 offsetRadius, frontPadding, backFlags, thresholds, captureControls;
};
[[vk::binding(17, 0)]] StructuredBuffer<BfBoxPlacement> reflectionBoxes;
[[vk::binding(18, 0)]] RWTexture2D<float4> boxWeights;
[[vk::binding(19, 0)]] RWTexture2D<float4> boxCamera;

// 5e0b5b0..625、5e0b728..9b2。六面共用世界空间眼点和远面，近面固定为 0.1。
float4 bfBoxCamera(BfBoxPlacement box) {
    float3 h = float3(length(box.x.xyz), length(box.y.xyz), length(box.z.xyz));
    float3 x = box.x.xyz / h.x, y = box.y.xyz / h.y, z = box.z.xyz / h.z;
    if (dot(x, cross(y, z)) < 0) {
        x = -x;
    }
    float3 offset = box.offsetRadius.xyz;
    float3 eye = (offset.x * x + offset.y * y + offset.z * z) + box.center.xyz;
    float radius = max(box.offsetRadius.w, max(h.x, max(h.y, h.z)));
    float3 padding = max(box.frontPadding.xyz, box.backFlags.xyz);
    float extra = ((uint)box.backFlags.w & 1) ? max(padding.x, max(padding.y, padding.z)) : max(0, box.frontPadding.w);
    return float4(eye, max(0.11, radius + extra));
}

// f2d748ec %916..927、%1020..1058。独立观察几何权重，尚未乘候选强度、遮挡和立方图 alpha。
[numthreads(8, 8, 1)]
void boxInfluence(uint3 id : SV_DispatchThreadID) {
    uint w, h;
    depthImage.GetDimensions(w, h);
    if (id.x >= w || id.y >= h) {
        return;
    }
    float depth = depthImage.Load(int3(id.xy, 0));
    float4 result = 0;
    if (depth > 0) {
        float2 uv = (id.xy + 0.5) / float2(w, h);
        float3 clip = float3(uv * float2(2, -2) + float2(-1, 1), depth);
        precise float3 relative = float3(bfUnprojectRow(unprojectX, clip), bfUnprojectRow(unprojectY, clip),
            bfUnprojectRow(unprojectZ, clip)) * rcp(bfUnprojectRow(unprojectW, clip));
        uint count, stride;
        reflectionBoxes.GetDimensions(count, stride);
        for (uint i = 0; i < count; ++i) {
            BfBoxPlacement box = reflectionBoxes[i];
            float3 delta = relative - (box.center.xyz - punctualEye);
            float3 halfSize = float3(length(box.x.xyz), length(box.y.xyz), length(box.z.xyz));
            float expansion = max(box.x.w, -min(halfSize.x, min(halfSize.y, halfSize.z)));
            float fade = max(box.y.w, 0);
            float3 inner = (halfSize + expansion) - fade;
            // 首轴反向不改变两侧平方距离的和。内半径可为负，两侧分开累加。
            float3 p = float3(dot(box.x.xyz, delta), dot(box.y.xyz, delta), dot(box.z.xyz, delta)) / halfSize;
            float3 lo = max(-inner - p, 0);
            float3 hi = max(p - inner, 0);
            float d = sqrt(dot(lo, lo) + dot(hi, hi));
            float t = 1 - saturate(d * rcp(max(fade, 0.0001)));
            float weight = t * t * (3 - 2 * t);
            result.y += weight > 0 ? 1 : 0;
            if (weight > result.x) {
                result.xzw = float3(weight, i + 1, box.z.w);
            }
        }
    }
    boxWeights[id.xy] = result;
    float4 camera = 0;
    if (result.z > 0) {
        camera = bfBoxCamera(reflectionBoxes[(uint)result.z - 1]);
    }
    boxCamera[id.xy] = camera;
}

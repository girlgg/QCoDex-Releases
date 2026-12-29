// 27309814 GESG 单方向压缩分支。静态求解先保留量化之前的 RGB，W 标识实际输出行。
[[vk::binding(0, 0)]] Texture2D<float4> environmentInput;
[[vk::binding(1, 0)]] StructuredBuffer<uint4> batches;
[[vk::binding(2, 0)]] ByteAddressBuffer groups;
[[vk::binding(3, 0)]] RWTexture2D<float4> staticAtlas;

[[vk::binding(4, 0), vk::image_format("rgba16f")]] RWTexture2D<float4> irradianceAtlas;

// 641e978..641ea2e 的中点向上取整，避免直接写半精度时舍入到偶数。
float irradianceHalf(float value) {
    value = clamp(value, 0.0, 65504.0);
    int biased = asint(value) + 0x1000 - 0x38000000;
    if (biased < 0x00800000) {
        return f16tof32((uint(value * 1099511627776.0) + 0x8000u) >> 16);
    }
    return f16tof32(uint(biased) >> 13);
}

[[vk::binding(5, 0)]] RWTexture2D<float4> directionCenters;
[[vk::binding(6, 0)]] Texture2D<float4> directionSource;
[[vk::binding(7, 0), vk::image_format("rgba8")]] RWTexture2D<float4> directionAtlas;

uint readByte(uint offset) {
    return (groups.Load(offset & ~3u) >> ((offset & 3u) * 8)) & 255u;
}

void solveTransfer(uint3 id, uint lane, bool pack, bool directional) {
    uint4 batch = batches[id.x];
    uint4 header = groups.Load4(batch.x);
    uint pixel = batch.y + lane;
    if (pixel >= header.x) {
        return;
    }
    uint weights = header.y;
    uint base = 8 * ((256 - header.z * header.z) * 4 / 3);
    uint terms = batch.x + 16;
    uint coordinates = terms + weights * 16;
    uint uv = groups.Load(coordinates + 4 * pixel);
    uint2 target = uint2(uv & 65535, (uv >> 16) + batch.z);
    uint matrix = coordinates + 4 * header.x;
    bool center = directional && pixel < header.w;
    uint axes = batch.w + header.w * 4 + pixel * weights;
    float4 moments[2];
    moments[0] = 0;
    moments[1] = 0;
    float3 sums[8];
    [unroll]
    for (uint k = 0; k < 8; ++k) {
        sums[k] = 0;
    }
    // 64199d5..6419a5f 低半字节优先，按原始列序保留八条独立累加链。
    for (uint column = 0; column < weights; ++column) {
        uint nibble = pixel * weights + column;
        uint code = (groups.Load(matrix + (nibble >> 3) * 4) >> ((nibble & 7) * 4)) & 15;
        if (code != 0) {
            uint4 entry = groups.Load4(terms + column * 16);
            precise float3 rgb = asfloat(entry.xyz);
            if (entry.w != 0xffffffffu) {
                rgb = environmentInput.Load(int3(base + entry.w, 0, 0)).rgb * rgb.x;
            }
            uint index = column & 7;
            sums[index] = mad(rgb, float(code * code), sums[index]);
            if (center) {
                // 641e269..641e673，按偶列、奇列分别积累方向与亮度。
                precise float weight = ((rgb.r * 0.2126 + rgb.g * 0.7152) + rgb.b * 0.0722) * float(code * code);
                uint axis = readByte(axes + column);
                float3 v = asfloat(groups.Load3(16 + axis * 12));
                moments[column & 1] = mad(float4(v, 1.0), weight, moments[column & 1]);
            }
        }
    }
    // 641e221..641e2cf、641e5c1..641e73c。奇偶列合并后先求 XZ、YW。
    precise float3 total = ((sums[0] + sums[1]) + (sums[4] + sums[5]))
        + ((sums[2] + sums[3]) + (sums[6] + sums[7]));
    staticAtlas[target] = float4(total, 1.0);
    if (center) {
        // 641f046..641f102。法线从无符号八位直接解码，投影用原始方向。
        uint normal = groups.Load(batch.w + 4 * pixel);
        precise float3 n = float3(normal & 255, (normal >> 8) & 255, (normal >> 16) & 255) * (2.0 / 255.0) - 1.0;
        precise float4 moment = moments[0] + moments[1];
        precise float3 component = moment.xyz * (1.0 / max(moment.w, 0.001));
        precise float3 p = n * component;
        precise float response = (1.0 + ((p.x + p.z) + p.y)) * 0.5;
        bool scaled = groups.Load(12) != 0;
        precise float3 encoded = component * (scaled ? 0.57735026919 : 1.0) * 0.5 + 0.5;
        directionCenters[target / 2] = float4(encoded, max(scaled ? 1.0 : 0.5, response));
    }
    if (pack) {
        float3 color = total * asfloat(groups.Load(8));
        irradianceAtlas[target] = float4(irradianceHalf(color.x), irradianceHalf(color.y), irradianceHalf(color.z), 0.0);
    }
}

[numthreads(64, 1, 1)]
void bfStaticTransfer(uint3 id : SV_GroupID, uint lane : SV_GroupIndex) {
    solveTransfer(id, lane, false, false);
}

[numthreads(64, 1, 1)]
void bfStaticIrradiance(uint3 id : SV_GroupID, uint lane : SV_GroupIndex) {
    solveTransfer(id, lane, true, false);
}

[numthreads(64, 1, 1)]
void bfStaticMoments(uint3 id : SV_GroupID, uint lane : SV_GroupIndex) {
    solveTransfer(id, lane, false, true);
}

[numthreads(64, 1, 1)]
void bfIrradianceMoments(uint3 id : SV_GroupID, uint lane : SV_GroupIndex) {
    solveTransfer(id, lane, true, true);
}

// 6411580..6411939。轴邻居缺失取中心，斜角缺失用两轴外推。
[numthreads(64, 1, 1)]
void bfExpandDirections(uint3 id : SV_GroupID, uint lane : SV_GroupIndex) {
    uint4 batch = batches[id.x];
    uint pixel = batch.y + lane;
    if (pixel >= groups.Load(batch.x + 12)) {
        return;
    }
    uint coord = batch.x + 16 + 16 * groups.Load(batch.x + 4) + pixel * 4;
    uint uv = groups.Load(coord);
    int2 p = int2(uv & 65535, (uv >> 16) + batch.z) / 2;
    uint mask = groups.Load(batch.w + 4 * pixel) >> 24;
    float4 c = directionSource.Load(int3(p, 0));
    [unroll]
    for (uint i = 0; i < 2; ++i) {
        [unroll]
        for (uint j = 0; j < 2; ++j) {
            int dx = i == 0 ? -1 : 1;
            int dy = j == 0 ? -1 : 1;
            float4 h = (mask & (1u << i)) ? directionSource.Load(int3(p + int2(dx, 0), 0)) : c;
            float4 v = (mask & (4u << j)) ? directionSource.Load(int3(p + int2(0, dy), 0)) : c;
            float4 d = (mask & (16u << (2 * i + j))) ? directionSource.Load(int3(p + int2(dx, dy), 0)) : h + v - c;
            precise float4 result = (h * 0.1875 + c * 0.5625) + v * 0.1875 + d * 0.0625;
            directionAtlas[p * 2 + int2(i, j)] = floor(saturate(result) * 255.0) / 255.0;
        }
    }
}

// 640dc80 的 float4 输出。每个探针连续存 RGB 三组系数和有效性，空行不参与求值。
[numthreads(64, 1, 1)]
void bfProbeTransfer(uint3 id : SV_GroupID, uint lane : SV_GroupIndex) {
    uint4 batch = batches[id.x];
    uint2 shape = groups.Load2(batch.x);
    uint row = batch.y + lane;
    if (row >= shape.x || shape.y == 0) {
        return;
    }
    uint terms = batch.x + 8;
    uint indices = terms + shape.y * 16;
    uint index = groups.Load(indices + row * 4);
    uint2 pixel = uint2((index & 255) * 4, batch.z + (index >> 8));
    uint matrix = indices + shape.x * 4;
    uint pitch = (shape.y + 1) >> 1;
    uint axes = matrix + pitch * shape.x + row * shape.y;
    precise float4 red = 0, green = 0, blue = 0;
    bool valid = true;
    // 每批最多十六列，先偶后奇。所有行按同一顺序读取完整的列输入，零权重也不改变列游标。
    for (uint block = 0; block < shape.y; block += 16) {
        uint count = min(16u, shape.y - block);
        uint evens = (count + 1) >> 1;
        for (uint j = 0; j < count; ++j) {
            uint col = block + (j < evens ? 2 * j : 2 * (j - evens) + 1);
            uint4 term = groups.Load4(terms + col * 16);
            precise float3 rgb = asfloat(term.xyz);
            if (term.w < 2728) {
                rgb = environmentInput.Load(int3(term.w, 0, 0)).rgb * rgb.x;
            }
            uint pair = readByte(matrix + pitch * row + (col >> 1));
            uint code = (pair >> ((col & 1) * 4)) & 15;
            valid = valid && (code == 0 || term.w != 0xfffffffeu);
            uint axis = readByte(axes + col);
            precise float4 weight = float4(1, asfloat(groups.Load3(axis * 12))) * float(code * code);
            red += rgb.x * weight;
            green += rgb.y * weight;
            blue += rgb.z * weight;
        }
    }
    if (valid) {
        staticAtlas[pixel] = red;
        staticAtlas[pixel + uint2(1, 0)] = green;
        staticAtlas[pixel + uint2(2, 0)] = blue;
        staticAtlas[pixel + uint2(3, 0)] = float4(1, 0, 0, 0);
    }
}

// 61dc56c..61dc651、61dc73e..61dc83b。50d29b0 的外部加数为空，GEPI 分量写入 W。
[numthreads(64, 1, 1)]
void bfProbeCoefficients(uint3 id : SV_GroupID, uint lane : SV_GroupIndex) {
    uint4 batch = batches[id.x];
    uint row = batch.y + lane;
    if (row >= batch.w) {
        return;
    }
    uint at = batch.x + row * 20;
    uint index = groups.Load(at);
    if (index == 0xffffffffu) {
        return;
    }
    uint2 src = uint2((index & 255) * 4, batch.z + (index >> 8));
    if (directionSource.Load(int3(src + uint2(3, 0), 0)).x == 0) {
        return;
    }
    float4 r = directionSource.Load(int3(src, 0));
    float4 g = directionSource.Load(int3(src + uint2(1, 0), 0));
    float4 b = directionSource.Load(int3(src + uint2(2, 0), 0));
    float4 w = asfloat(groups.Load4(at + 4));
    uint2 target = uint2((row & 255) * 4, batch.z + (row >> 8));
    staticAtlas[target] = float4(r.x, g.x, b.x, w.x);
    staticAtlas[target + uint2(1, 0)] = float4(2 * float3(r.y, g.y, b.y), w.y);
    staticAtlas[target + uint2(2, 0)] = float4(2 * float3(r.z, g.z, b.z), w.z);
    staticAtlas[target + uint2(3, 0)] = float4(2 * float3(r.w, g.w, b.w), w.w);
}

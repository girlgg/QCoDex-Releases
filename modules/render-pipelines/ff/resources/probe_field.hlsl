// FF 分区表与分派点都是不可变输入。每个线程只拥有一个低频纹素及其六个高频纹素。
[[vk::binding(0, 0)]] ByteAddressBuffer field;
#ifdef FF_QUAD_PROBES
[[vk::binding(1,0)]] ByteAddressBuffer quadRecords;
[[vk::binding(2,0)]] RWStructuredBuffer<float4> quadDC;
#else
[[vk::binding(1, 0)]] StructuredBuffer<uint4> queries;
[[vk::binding(2, 0), vk::image_format("rgba16f")]] RWTexture3D<float4> irradiance;
[[vk::binding(3, 0), vk::image_format("rgba16f")]] RWTexture3D<float4> bands;
#endif

uint start_of(uint t) { return field.Load(48 + 8 * t); }
uint length_of(uint t) { return field.Load(52 + 8 * t); }
uint word(uint t, uint i) { return field.Load(start_of(t) + 4 * i); }

// 每个八角项独立继承父级。t2 两个半区各有自己的子节点起点。
bool find_probes(float3 position, out uint ids[8]) {
    [unroll] for (uint i = 0; i < 8; ++i) ids[i] = 0xffffffffu;
    const float3 lo = asfloat(field.Load3(0));
    const float3 relative = (position - lo) * rcp(asfloat(field.Load3(12)) - lo);
    if (any(relative <= 0.0) || any(relative >= 1.0)) return false;
    const uint3 size = field.Load3(24);
#ifdef FF_SEPARATE_PROBES
    const int bits = int(field.Load(36));
    const uint3 fixed_pos = uint3(position - lo);
    const int last_shift = 0;
#else
    const int bits = 12;
    const uint3 fixed_pos = uint3(relative * 4096.0 * size);
    const int last_shift = 2;
#endif
    const uint3 cell = fixed_pos >> bits;
    if (any(cell >= size)) return false;
    const uint col = cell.x + cell.y * size.x;
    const uint3 range = field.Load3(start_of(0) + 16 * col);
    if (cell.z < range.x || cell.z > range.y || range.z >= length_of(1) / 4 ||
        cell.z - range.x >= length_of(1) / 4 - range.z) return false;
    uint node = word(1, range.z + cell.z - range.x);
    [loop] for (int shift = bits - 2; shift >= last_shift; shift -= 2) {
        if (node >= length_of(2) / 16) return false;
        const uint3 child = (fixed_pos >> shift) & 3;
        const int raw_level = asint(word(3, node));
#ifdef FF_SEPARATE_PROBES
        if (raw_level > 2) return false;
        const int levels = raw_level;
#else
        const int levels = min(2u, asuint(raw_level));
#endif
        const uint stride = (1u << max(levels, 0)) + 1;
        const uint base = word(4, node);
        if (levels >= 0 && base >= length_of(5) / 4) return false;
        [loop] for (int level = 0; level <= levels; ++level) {
            [unroll] for (uint j = 0; j < 8; ++j) {
                const uint3 corner = (uint3(j, j >> 1, j >> 2) & 1);
                const uint3 p = ((child >> (2 - level)) + corner) << (levels - level);
                const uint index = p.x + stride * (p.y + stride * p.z);
                if (index >= length_of(5) / 4 - base) return false;
                const uint candidate = word(5, base + index);
                if (candidate != 0xffffffffu) ids[j] = candidate;
            }
        }
        const uint index = child.x + 4 * child.y + 16 * child.z;
        const uint half_row = node * 4 + (index >> 5);
        const uint mask = word(2, half_row);
        const uint bit = 1u << (index & 31);
        if ((mask & bit) == 0) return true;
        const uint next = word(2, half_row + 2);
        if (next >= length_of(2) / 16) return false;
        node = next + countbits(mask & (bit - 1));
    }
    return false;
}

float4 parameters(uint base, uint row) {
#if FF_NETWORK_STRIDE != 464
    uint2 packed = field.Load2(base + row * 8);
    return f16tof32(uint4(packed.x, packed.x >> 16, packed.y, packed.y >> 16) & 65535);
#else
    return asfloat(field.Load4(base + row * 16));
#endif
}

float4 activate(float4 input_value) {
    return max(0.0, input_value) + 0.01 * min(0.0, input_value);
}

float contribution(float3 q, uint network) {
    const uint bytes = FF_NETWORK_STRIDE;
#ifdef FF_SEPARATE_PROBES
    const uint table = 8;
#else
    const uint table = 7;
#endif
    if (network >= length_of(table) / bytes) return 0.0;
    const uint base = start_of(table) + network * bytes;
    float4 a[2], b[2];
    [unroll] for (uint k = 0; k < 2; ++k) {
        a[k] = activate(q.x * parameters(base, k) + q.y * parameters(base, k+2) +
            q.z * parameters(base, k+4) + parameters(base, k+6));
    }
    [unroll] for (uint j = 0; j < 2; ++j) {
        float4 h;
        [unroll] for (uint lane = 0; lane < 4; ++lane) {
            uint row = 8 + 8*j + 2*lane;
            h[lane] = dot(a[0], parameters(base, row)) + dot(a[1], parameters(base, row+1));
        }
        b[j] = activate(h + parameters(base, 24+j));
    }
    const float s = dot(b[0], parameters(base, 26)) + dot(b[1], parameters(base, 27)) + parameters(base, 28).x;
    const float3 window = saturate(1.0 - abs(q));
    return saturate(max(0.0, s) * window.x * window.y * window.z);
}

float4 unpack_bytes(uint v) {
    return float4(uint4(v, v >> 8, v >> 16, v >> 24) & 255) / 127.0 - 1.0;
}

#ifdef FF_QUAD_PROBES
[numthreads(1,1,1)]
void cs_probe_field(uint3 tid : SV_DispatchThreadID) {
    const float3 position = asfloat(quadRecords.Load3(tid.x * 60));
#else
[numthreads(64, 1, 1)]
void cs_probe_field(uint3 tid : SV_DispatchThreadID) {
    uint count, stride;
    queries.GetDimensions(count, stride);
    if (tid.x >= count) return;
    const uint4 query = queries[tid.x];
    const uint3 at = uint3(query.w & 63, (query.w >> 6) & 63, query.w >> 12);
    const float3 position = asfloat(query.xyz);
#endif
    uint ids[8];
    float sum = 0.0;
    float3 dc = 0.0;
    float3 sh[8];
    [unroll] for (uint k = 0; k < 8; ++k) sh[k] = 0.0;
    if (find_probes(position, ids)) {
        [loop] for (uint i = 0; i < 8; ++i) {
            const uint id = ids[i];
            if (id >= length_of(6) / 16) continue;
            const float4 p = asfloat(field.Load4(start_of(6) + id * 16));
#ifdef FF_SEPARATE_PROBES
            const uint light = start_of(9) + id * 32;
            const uint network = word(7, id);
#else
            const uint light = start_of(8) + id * 32;
            const uint network = field.Load(light + 28);
#endif
            const float w = contribution((position - p.xyz) * p.w, network);
            if (!(w > 0.0)) continue;
            sum += w;
            const uint v = field.Load(light);
            const float3 rgb = f16tof32(uint3((v << 4) & 32752, (v >> 7) & 32752, (v >> 22) << 5)) * w;
            dc += rgb;
            // 每阶的解压系数与重编码除数相消，只在接收端恢复一次。
            [unroll] for (uint c = 0; c < 3; ++c) {
                float4 first = unpack_bytes(field.Load(light + 4 + c * 8));
                float4 second = unpack_bytes(field.Load(light + 8 + c * 8));
                [unroll] for (uint n = 0; n < 4; ++n) {
                    sh[n][c] += first[n] * rgb[c];
                    sh[n + 4][c] += second[n] * rgb[c];
                }
            }
        }
    }
    const bool valid = sum > 1e-5 && all(isfinite(dc));
#ifdef FF_QUAD_PROBES
    if (valid) quadDC[tid.x] = float4(dc / sum, 1);
#else
    irradiance[at] = valid ? float4(dc / sum, 1.0) : 0.0;
    const float3 factor = select(dc > 0.0, 0.5 / max(dc, 1e-30), 0.0.xxx);
    [unroll] for (uint band = 0; band < 8; ++band) sh[band] = saturate(0.5 + sh[band] * factor);
    bands[at] = float4(sh[1], sh[5].r);
    bands[at + uint3(64,0,0)] = float4(sh[5].gb, sh[0].rg);
    bands[at + uint3(0,64,0)] = float4(sh[0].b, sh[2]);
    bands[at + uint3(64,64,0)] = float4(sh[6], sh[4].r);
    bands[at + uint3(0,128,0)] = float4(sh[4].gb, sh[7].rg);
    bands[at + uint3(64,128,0)] = float4(sh[7].b, sh[3]);
#endif
}

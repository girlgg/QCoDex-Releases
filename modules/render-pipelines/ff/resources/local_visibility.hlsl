#ifdef FF_MULTISAMPLE
[[vk::binding(116,0)]] Texture2DMS<float2> receiver;
// 预通道逐样本写入深度。4× MSAA 读取第 0 个样本时，重建和接触射线
// 必须使用同一个 Vulkan 标准样本位置，否则斜面会错误遮挡自己。
static const float2 receiver_offset = float2(0.375, 0.125);
float2 surface_at(uint2 pixel) { return receiver.Load(pixel, 0); }
#else
[[vk::binding(116,0)]] Texture2D<float2> receiver;
static const float2 receiver_offset = float2(0.5, 0.5);
float2 surface_at(uint2 pixel) { return receiver.Load(int3(pixel, 0)); }
#endif
[[vk::binding(112,0)]] StructuredBuffer<uint> grid;
[[vk::binding(151,0)]] Texture2D<float> local_depth;
[[vk::binding(152,0)]] RWStructuredBuffer<uint> pages;

float2 atlas_uv(uint page, float2 uv) {
    return (ff_tile(page) + clamp(uv, 1.0 / 1024.0, 1023.0 / 1024.0)) / ff_layout;
}

// 从光源端点穿过遮挡点，与接收平面相交，再转到页内 UV。
float2 endpoint(FFLocalProjection p, float3 source, float3 blocker, float3 receiver_pos, float3 normal) {
    float3 ray = blocker - source;
    float denom = dot(ray, normal);
    float t = abs(denom) > 1e-10 ? dot(receiver_pos - source, normal) / denom : 1.0;
    float4 q = mul(p.clip, float4(source + ray * t, 1));
    return float2(0.5, -0.5) * q.xy / max(q.w, 1e-9);
}

float2 span_uv(FFLocalProjection p, float3 delta, float3 blocker, float3 pos, float3 normal) {
    return 0.5 * (endpoint(p, p.center.xyz + delta, blocker, pos, normal) -
                  endpoint(p, p.center.xyz - delta, blocker, pos, normal));
}

// CS 4952 两次使用同一投影几何。搜索时只保留长短轴比例，比较时使用实际半径。
float2x2 kernel(FFLocalProjection p, float3 pos, float3 blocker, bool search) {
    float3 segment = p.segment.xyz;
    float3 v = pos - p.center.xyz;
    float len2 = dot(segment, segment);
    float3 n = normalize(v - segment * clamp(dot(v, segment) / max(len2, 1e-18), -1.0, 1.0));
    bool round_source = p.width * p.width > len2;
    float3 axis = round_source ? (abs(n.y) < 0.7 ? float3(0,1,0) : float3(0,0,1)) : normalize(segment);
    float2 major = span_uv(p, normalize(cross(axis, n)) * p.width, blocker, pos, n);
    float2 minor = round_source ? major : span_uv(p, segment, blocker, pos, n);
    if (dot(major, major) < dot(minor, minor)) {
        float2 tmp = major;
        major = minor;
        minor = tmp;
    }
    float high = length(major);
    float low = length(minor);
    float2 u = major / max(high, 1e-10);
    float a = max(2.0 / 1024.0, search ? p.search : high);
    float b = max(2.0 / 1024.0, search ? p.search * low / max(high, 1e-10) : low);
    return float2x2(b,0,0,b) + (a-b) * float2x2(u.x*u.x, u.x*u.y, u.x*u.y, u.y*u.y);
}

float visibility_at(FFLocalProjection p, float3 pos, float phase) {
    float4 q = mul(p.clip, float4(pos, 1));
    if (q.w <= 0 || q.z < 0 || q.z > q.w || any(abs(q.xy) > q.w)) return 1.0;
    float2 uv = q.xy / q.w * float2(0.5,-0.5) + 0.5;
    float z = max(q.z / q.w, 1.0 / 16384.0);
    float s, c;
    sincos(6.2831853 * phase, s, c);
    float2x2 rotation = float2x2(c,-s,s,c);
    float2x2 taps = rotation * p.search;
    float3 ray = (pos - p.origin.xyz) / q.w;
    if (p.wide) {
        float3 mid = p.origin.xyz + ray * (p.b / ((1.0 + z) * 0.5 - p.a));
        taps = mul(kernel(p, pos, mid, true), rotation);
    }
    float3 sum = 0;
    float count = 0;
    [unroll] for (uint i = 0; i < 8; ++i) {
        float2 delta = mul(taps, ff_offsets[i]);
        int2 texel = int2(atlas_uv(p.page, uv + delta) * ff_layout * 1024.0);
        float d = local_depth.Load(int3(texel, 0));
        if (d > z + p.bias) {
            sum += float3(delta, d);
            count += 1;
        }
    }
    if (count == 0) return 1.0;
    float3 mean = sum / count;
    if (!p.wide) {
        float x = count * 0.25 - 1.0;
        float y = 1.0 - abs(x);
        float y3 = y*y*y;
        float depth = saturate((mean.z - z - p.bias) / z);
        return 0.5 - 0.5 * sign(x) * (1.0 - y3 - (y - y3) * depth);
    }
    // 正交投影基的逆映射，保留遮挡样本重心的横向偏移。
    ray += 2.0 * (mean.x * p.clip[0].xyz - mean.y * p.clip[1].xyz) / dot(p.clip[0].xyz, p.clip[0].xyz);
    float3 blocker = p.origin.xyz + ray * (p.b / (mean.z - p.a));
    taps = mul(kernel(p, pos, blocker, false), rotation);
    float value = 0;
    [unroll] for (uint j = 0; j < 8; ++j) {
        float2 coord = atlas_uv(p.page, uv + mul(taps, ff_offsets[j]));
        value += local_depth.SampleCmpLevelZero(ff_sun_compare, coord, z + p.bias);
    }
    return value * 0.125;
}

float axial_distance(int2 pixel, float scale) {
    float2 surface = surface_at(clamp(pixel, 0, int2(frame.viewport.xy) - 1));
    float w = frame.inverse_view_projection[3][2] * surface.x + frame.inverse_view_projection[3][3];
    return surface.y != 0 && w > 0 ? rcp(w * scale) : 0;
}

float edge_depth(int2 pixel, int2 axis, float center, float scale) {
    float a = axial_distance(pixel - axis, scale) - center;
    float b = axial_distance(pixel + axis, scale) - center;
    return abs(max(abs(a), abs(b)) - abs(a + b));
}

// 1816 的普通世界深度路径。沿有限光源采样方向投影 8 个来源单位，按逆深度插值。
float contact_at(MapSpotLightGpu light, float3 pos, uint2 pixel, float3 noise, float scale) {
    float3 v = light.position_inverse_radius.xyz + light.segment_cone_bias.xyz * (2 * noise.z - 1) - pos;
    float len2 = dot(v,v);
    if (len2 <= light.falloff.y * light.falloff.y || frame.inverse_view_projection[3][2] == 0) return 1;
    float3 dir = v * rsqrt(len2);
    float cosine = lerp(1.0, sqrt(saturate(1 - light.falloff.y * light.falloff.y / len2)), noise.x);
    float3 tangent = normalize(abs(dir.x) > 5 * abs(dir.y) ?
        float3(-dir.z,0,dir.x) : float3(0,-dir.z,dir.y));
    float s, c;
    sincos(6.2831853 * noise.y, s, c);
    float3 ray = dir * cosine + (tangent * c + cross(tangent, dir) * s) * sqrt(saturate(1 - cosine*cosine));
    float4 end = mul(frame.view_projection, float4(pos + 8.0 * scale * ray, 1));
    if (end.w <= 0 || end.z < 0) return 1;
    float2 size = frame.viewport.xy;
    float2 uv = (pixel + receiver_offset) / size;
    float2 step_uv = end.xy / end.w * float2(0.5,-0.5) + 0.5 - uv;
    float pixels = length(size * step_uv);
    if (pixels <= 1) return 1;
    float2 begin_uv = uv + step_uv / (length(size) * max(0.001, length(step_uv)));
    float start = axial_distance(pixel, scale);
    if (start <= 0) return 1;
    float slope = max(edge_depth(pixel, int2(1,0), start, scale), edge_depth(pixel, int2(0,1), start, scale));
    float delta = scale / end.w - rcp(start);
    float previous = start, gap = 0;
    [loop] for (uint i = 0; i <= 32; ++i) {
        float phase = (i + frac(noise.z + 0.5)) / 32.0;
        float t = min(phase * phase, 0.999939);
        float2 coord = begin_uv + step_uv * t;
        if (any(coord <= 0) || any(coord >= 1)) break;
        float depth = axial_distance(int2(coord * size), scale);
        float current = rcp(rcp(start) + delta * t);
        float next_gap = current - depth;
        float error = next_gap - depth * 0.0005 * (1 + slope);
        if (depth > 0 && t * pixels > 1 && error > 0 && error < 8) {
            float hit = gap != next_gap ? (gap * current - next_gap * previous) / (gap - next_gap) : current;
            float u = abs(delta) > 1e-9 && hit > 0 ? saturate((rcp(hit) - rcp(start)) / delta) : t;
            float2 point_uv = begin_uv + step_uv * u;
            return all(abs(point_uv - 0.5) < 0.5) ? 1 - saturate(8 * (1 - u)) : 1;
        }
        previous = current;
        gap = next_gap;
    }
    return 1;
}

float page_at(FFLocalProjection p, MapSpotLightGpu light, uint2 pixel, uint2 size) {
    float2 surface = surface_at(pixel);
    if (surface.y == 0) return 0;
    float2 ndc = (pixel + receiver_offset) / size * float2(2,-2) + float2(-1,1);
    float4 world = mul(frame.inverse_view_projection, float4(ndc, surface.x, 1));
    if (world.w == 0) return 0;
    float3 pos = world.xyz / world.w;
    float weight;
    float value = scene_map_soft_window(light, pos, weight);
    if (value <= 0) return 0;
    // 预览不携带原帧的 256² 噪声纹理，使用固定像素相位。
    float3 noise = frac(52.982 * frac(dot(float2(pixel), float2(0.06711056, 0.00583715)) +
        float3(0.0, 0.357, 0.773)));
    if (p.page) {
        float3 receiver_pos = pos + ff_unpack_normal(surface.y) * p.normal_offset;
        value *= lerp(1.0, visibility_at(p, receiver_pos, noise.x), weight);
    }
    if (value > 0) {
        float scale = length(float3(frame.model[0][0], frame.model[1][0], frame.model[2][0]));
        value *= contact_at(light, pos, pixel, noise, scale);
    }
    return floor(value * 255.0 + noise.x);
}

groupshared uint flags, address;
[numthreads(8,8,1)]
void ff_build_pages(uint3 group : SV_GroupID, uint lane : SV_GroupIndex) {
    if (group.z >= grid[4]) return;
    FFLocalProjection p = ff_projections[grid[6 + group.z]];
    if (frame.map_environment.y == 0 || frame.map_environment.z == 0) return;
    MapSpotLightGpu light = map_spot_lights[grid[6 + group.z]];
    uint width, height;
#ifdef FF_MULTISAMPLE
    uint samples;
    receiver.GetDimensions(width, height, samples);
#else
    receiver.GetDimensions(width, height);
#endif
    uint2 size = uint2(width, height);
    uint2 tiles = (size + 31) >> 5;
    uint2 blocks = (size + 15) >> 4;
    uint ranges = grid[5];
    if (ranges != 0) {
        uint word = ranges + 8192 + (group.z >> 5);
        uint stride = (grid[4] + 31) >> 5;
        uint mask = 0;
        [unroll] for (uint b = 0; b < 4; ++b) {
            uint2 tile = group.xy * 2 + uint2(b & 1, b >> 1);
            if (all(tile < blocks)) mask |= grid[word + (tile.y * blocks.x + tile.x) * stride];
        }
        if (!(mask & (1u << (group.z & 31)))) return;
    }
    if (!lane) flags = 0;
    GroupMemoryBarrierWithGroupSync();
    uint packed[4];
    uint bits = 0;
    [loop] for (uint k = 0; k < 4; ++k) {
        uint data = 0;
        [loop] for (uint j = 0; j < 4; ++j) {
            uint2 pixel = group.xy * 32 + uint2((lane & 7) * 4 + j, (lane >> 3) + k * 8);
            uint value = 0;
            if (all(pixel < size)) value = uint(page_at(p, light, pixel, size));
            bits |= (value > 0 ? 1 : 0) | (value < 255 ? 2 : 0);
            data |= value << (8 * j);
        }
        packed[k] = data;
    }
    InterlockedOr(flags, bits);
    GroupMemoryBarrierWithGroupSync();
    if (!lane) {
        // 0 未分配，1 全暗，2 全亮，其余为混合页首字偏移。
        address = (flags == 2) ? 1 : 2;
        if (flags == 3) {
            uint id;
            InterlockedAdd(pages[0], 1, id);
            address = id < FF_PAGE_CAPACITY ? FF_PAGE_START + id * 256 : 0;
        }
        pages[1 + (group.z * tiles.y + group.y) * tiles.x + group.x] = address;
    }
    GroupMemoryBarrierWithGroupSync();
    if (address > 2) {
        [unroll] for (uint i = 0; i < 4; ++i) pages[address + lane + i * 64] = packed[i];
    }
}

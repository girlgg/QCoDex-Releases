// 四边形的颜色与透射输入。资源选择在读取端完成，这里不解释原生表地址。
float3 quad_squared_rgb(uint packed) {
    float3 v = float3(packed & 255u, (packed >> 8) & 255u, (packed >> 16) & 255u) / 255.0;
    return v * v;
}

// 记录 +40 与材质发光色共用无符号 11/11/10 浮点编码。
float3 quad_hdr(uint v) {
    return f16tof32(uint3((v << 4) & 32752, (v >> 7) & 32752, (v >> 22) << 5));
}

float2 quad_uv(float2 corner, ByteAddressBuffer records, uint offset, uint3 atlas, uint advance = 0) {
    uint flip = records.Load(offset + 28) >> 24;
    if (flip & 1u) corner.x = 1 - corner.x;
    if (flip & 2u) corner.y = 1 - corner.y;
    // 本地角点 Y 沿裁剪空间向上，原生非图集 UV 的 V 沿局部向下。图集沿用单元内坐标。
    if (!atlas.z) return float2(corner.x, 1 - corner.y);
    float phase = f16tof32(records.Load(offset + 52));
    uint index = (uint(max(0.0, phase)) + advance) % atlas.z;
    return (float2(index % atlas.x, index / atlas.x) + corner) / float2(atlas.xy);
}

float3 quad_transmission(float3 modulation, uint coefficient, float coverage) {
    return lerp(1.0.xxx, modulation * quad_squared_rgb(coefficient), saturate(coverage));
}

// R74 控制覆盖，R77 的最小分量选分支，红通道给出标量透射。
float quad_emission_opacity(float3 modulation, uint filterColor, float coverage, float exponent) {
    float3 tr = modulation * quad_squared_rgb(filterColor);
    float t = tr.r;
    if (min(tr.r, min(tr.g, tr.b)) < 1) {
        t = exponent > 0 ? pow(tr.r, rcp(exponent)) : 0;
    }
    return saturate(coverage * (1 - t));
}

// 覆盖独立插值。透明单元的颜色不应污染另一帧。
float quad_frame_weight(float first, float second, float phase) {
    float mask = lerp(first, second, phase);
    return mask > 1e-5 ? second * phase / mask : phase;
}

// 组件位 4 以透明度移动上下阈值，再用三次曲线重映射覆盖。
float quad_threshold(float mask, float alpha, float2 response) {
    float shift = (response.x + 1) * alpha;
    float lo = saturate(1 - shift);
    float hi = saturate(1 + 2 * response.x - shift);
    float x = saturate(mask * response.y);
    return hi > lo ? smoothstep(lo, hi, x) : float(x > lo);
}

float3 quad_reflectance(float4 base, float3 tint, uint attenuation, uint baseColor) {
    float v = (float(attenuation & 255u) * base.a + float((attenuation >> 8) & 255u)) / 255.0;
    float gain = saturate(1.0 - saturate(v - 0.1) / 0.9);
    return saturate(base.rgb * tint * quad_squared_rgb(baseColor) * gain);
}

// RGB 法线仅使用归一化后的 XY，Z 在粒子基上取正半球。
float2 quad_rgb_normal(float3 value) {
    float3 n = 2 * value - 1;
    return n.xy * rsqrt(max(dot(n,n), 1e-16));
}

float2 quad_scroll(float2 uv, float3 velocity, float seconds) {
    float s, c;
    sincos(velocity.z * seconds, s, c);
    float2 p = uv - 0.5;
    return 0.5 + velocity.xy * seconds + float2(c*p.x - s*p.y, c*p.y + s*p.x);
}

float2 quad_rotation(uint2 shape) {
    float component = (float((shape.y >> 2) & 65535u) * (2.0 / 65535.0) - 1.0) * 0.7071067812;
    float2 zw = float2(component, sqrt(saturate(1 - component * component)));
    if ((shape.y & 3u) == 2u) zw = zw.yx;
    float2 cs = float2(1.0 - 2.0 * zw.x * zw.x, 2.0 * zw.x * zw.y);
    return cs;
}

// 60 B 记录中保留的三分量旋转。普通面片仍在相机平面展开。
float4 quad_orientation(uint3 shape) {
    float3 v = (float3(shape.z & 65535u, shape.z >> 16, (shape.y >> 2) & 65535u) * (2.0 / 65535.0) - 1) * 0.7071067812;
    float missing = sqrt(saturate(1 - dot(v, v)));
    uint index = shape.y & 3u;
    if (index == 0) return float4(missing, v);
    if (index == 1) return float4(v.x, missing, v.yz);
    if (index == 2) return float4(v.xy, missing, v.z);
    return float4(v, missing);
}

float3 quad_point(float3 center, uint4 shape, float2 corner, float4x4 sourceClip) {
    float2 size = asfloat(uint2(shape.x & 0xfffffe00u, (shape.x << 23) | ((shape.y >> 9) & 0x007ffe00u)));
    if (shape.w & 1u) {
        float4 q = quad_orientation(shape.xyz);
        float3 d = float3((2 * corner - 1) * size, 0);
        return center + d + 2 * cross(q.xyz, cross(q.xyz, d) + q.w * d);
    }
    float2 cs = quad_rotation(shape.xy);
    float2 v = (corner - 0.5) * size;
    float2 local = float2(dot(v, float2(cs.x, -cs.y)), dot(v, cs.yx));
    float3 right = normalize(sourceClip[0].xyz);
    float3 up = normalize(sourceClip[1].xyz);
    return center + right * local.x + up * local.y;
}

// R41 的方向和覆盖分别有自己的阈值，坐标变换及场景颜色属于视图。
float3 quad_displacement(float4 texel, float4 response, float fade) {
    float a = texel.a * (1 + response.z * (fade - 1));
    float b = 1 + response.w * (fade - 1);
    float2 direction = (2 * texel.rg - 1) * response.xy * (saturate(a - .25) * (4.0 / 3.0) * b);
    return float3(direction, saturate(4 * a) * b);
}

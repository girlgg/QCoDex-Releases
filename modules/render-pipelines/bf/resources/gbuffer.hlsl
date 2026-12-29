struct BfFaceTargets {
    float4 primary : SV_Target0;
    float4 color : SV_Target1;
    float4 attributes : SV_Target2;
    float4 radiance : SV_Target3;
    uint4 auxiliary : SV_Target4;
    uint4 secondary : SV_Target5;
};

// 五目标排列。第四号目标为无符号整数，不能通过浮点颜色附件转写。
struct BfGBuffer {
    float4 primary : SV_Target0;
    float4 color : SV_Target1;
    float4 attributes : SV_Target2;
    float4 radiance : SV_Target3;
    uint4 auxiliary : SV_Target4;
};

// 578232af %383..403。正点积直接进入汇合块，背向时才去除视线分量并恢复原长度。
float3 bfAdjustViewNormal(float3 n, float3 view) {
    float d = dot(n, view);
    return d > 0 ? n : (n - d * view) * rsqrt(1 - d * d / dot(n, n));
}

// 27a5394d %261..323。主轴并列时优先 Z、Y、X，保留单位向量的次轴分量。
float2 bfProjectNormal(float3 n, out uint axis) {
    float3 magnitude = abs(n);
    float2 projected;
    if (magnitude.z >= max(magnitude.x, magnitude.y)) {
        axis = 2;
        projected = float2(n.z < 0 ? -n.x : n.x, -n.y);
    } else if (magnitude.y >= magnitude.x) {
        axis = 1;
        projected = float2(n.x, n.y < 0 ? -n.z : n.z);
    } else {
        axis = 0;
        projected = float2(n.x < 0 ? n.z : -n.z, -n.y);
    }
    return projected;
}

float4 bfPackPrimary(float3 normal, float scalar) {
    float3 n = normalize(normal);
    uint axis;
    float2 projected = bfProjectNormal(n, axis);
    float side = saturate(scalar) * 0.498046875 + 0.0014662756584584713;
    return float4(projected * 0.5 + 0.5, 0.5 + (n[axis] < 0 ? side : -side), axis / 3.0);
}

// 27a5394d %324..365。高八位及剩余分量由各排列独立写入。
float2 bfOctProject(float3 normal) {
    float3 n = normalize(normal);
    float2 projected = n.xy * rcp(abs(n.x) + abs(n.y) + abs(n.z));
    if (n.z < 0) {
        projected = (1 - abs(projected.yx)) *
            float2(projected.x >= 0 ? 1 : -1, projected.y >= 0 ? 1 : -1);
    }
    return projected;
}

uint2 bfPackOct24(float3 normal) {
    float2 projected = bfOctProject(normal);
    uint2 quantized = uint2(saturate(projected * 0.5 + 0.5) * 4095 + 0.5);
    uint bits = quantized.x | (quantized.y << 12);
    return uint2(bits & 65535, bits >> 16);
}

float3 probeNormal(uint2 pair) {
    uint bits = pair.x | (pair.y << 16);
    float2 p = float2(bits & 4095, (bits >> 12) & 4095) * 0.000488400517 - 1;
    float z = 1 - abs(p.x) - abs(p.y);
    if (z < 0) {
        p = (1 - abs(p.yx)) * select(p >= 0, 1.0, -1.0);
    }
    return normalize(float3(p, z));
}

// 7b1ec9e5 和 40871f86 共用 cb2 前两行的高度调制，遮罩取值由各自程序决定。
void bfHeightFactors(uint4 layerWords, uint4 heightWords, bool enabled, float worldY, float mask,
    inout float3 color, inout float coefficient, inout float scalar) {
    float4 layerFactors = asfloat(layerWords);
    float4 heightFactors = asfloat(heightWords);
    float start = heightFactors.y * 0.5 + 0.5;
    float end = 0.5 - heightFactors.y * 0.43;
    float colorFactor = saturate(lerp(start, end, scalar));
    float ramp = 0;
    float falloff = 0;
    if (enabled) {
        float height = saturate((worldY - (heightFactors.z + heightFactors.w)) / (-2 * heightFactors.w));
        ramp = saturate(height * 2);
        falloff = saturate((height - 0.55) * 2.222222328186035);
    }
    float amount = saturate(ramp * (1 - mask));
    color += colorFactor * (layerFactors.w * color - color) * amount;
    coefficient -= falloff * coefficient;
    float scalarFactor = saturate(lerp(end, start, scalar));
    scalar = lerp(scalar, saturate(lerp(scalar, heightFactors.x, scalarFactor)), amount);
    scalar = saturate(scalar - scalar * falloff);
}

float bfProjectedCurve(float4 c, float value) {
    return saturate((c.x * (value * value) + c.z) * value + (c.y * (value * value) + c.w));
}

float3 bfProjectedNormal(float2 pair) {
    float2 xy = pair * 2 - 1;
    return float3(xy, sqrt(saturate(1 - xy.y * xy.y - xy.x * xy.x)));
}

// c1a31ef9 %370..458。任一方向 UV 梯度消失时只使用几何法线。
float3 bfDerivativeNormal(float3 dx, float3 dy, float2 u, float2 v, float3 n, float3 local) {
    if (all(abs(u) <= 1e-6) || all(abs(v) <= 1e-6)) {
        return n;
    }
    float3 a = cross(dy, n), b = cross(n, dx);
    float3 t = u.x * a + v.x * b;
    float3 bitangent = u.y * a + v.y * b;
    float scale = rsqrt(max(dot(t, t), dot(bitangent, bitangent)));
    return (-local.x * t + local.y * bitangent) * scale + local.z * n;
}

float3 bfThirdNormal(float3 world, float2 uv, float3 n, float3 local) {
    return bfDerivativeNormal(ddx_coarse(world), ddy_coarse(world), ddx_coarse(uv), ddy_coarse(uv), n, local);
}

BfGBuffer bfProjectedOutput(float3 mapped, float3 view, float4 color, float coefficient, float coverage, float a, float b) {
    float3 normal = normalize(mapped);
    float exponent = exp2(-1 - 16 * (1 - color.w) * (1 - color.w));
    float cosine = saturate(dot(normalize(normal), view));
    BfGBuffer result;
    result.primary = bfPackPrimary(normal, color.w);
    result.color = float4(saturate(color.rgb), saturate(a - 1 + exp2(log2(cosine + a) * exponent)));
    result.attributes = float4(0, saturate(coverage), saturate(coefficient), 240.0 / 255.0);
    result.radiance = float4(0, 0, 0, 1);
    result.auxiliary = uint4(bfPackOct24(normal) | uint2(0, uint(a * 255 + 0.5) << 8), uint(b * 255 + 0.5), 0);
    return result;
}

float3 bfDetailOverlay(float3 a, float3 b) {
    return select(a < 0.5, 2 * a * b, 1 - 2 * (1 - a) * (1 - b));
}

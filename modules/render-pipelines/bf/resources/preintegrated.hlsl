// PBRComputePreIntegratedFG，VS 6324ccf8、PS 89f8d05b。27309814 的 512928b 和
// 5129ac0..5129ad3 设置 4096 个样本，6260162..626017e 设置 128×128 表。
struct BfIntegrationVertex {
    float4 clip : SV_Position;
    float2 uv : TEXCOORD0;
};

BfIntegrationVertex fgVertex(uint index : SV_VertexID) {
    BfIntegrationVertex result;
    result.uv = float2((index << 1) & 2, index & 2);
    result.clip = float4(result.uv * float2(2, -2) + float2(-1, 1), 1, 1);
    return result;
}

// %223..328。球冠与半球交界处按夹角区分完整、部分和无交叠。
float bfCapIntegral(float2 uv) {
    const float pi = 3.141592653589793;
    const float halfPi = pi * 0.5;
    float2 grid = saturate(floor(uv * 128) * (1.0 / 127));
    float cosine = 2 * grid.x - 1;
    float opening = asin(sqrt(grid.y));
    float angle = acos(cosine);
    float result = max(cosine, 0);
    if (opening > 0 && grid.y > 0) {
        float a = cos(opening);
        float b = sin(opening);
        float sine = sin(angle);
        float projected = 0;
        if (angle <= halfPi - opening) {
            projected = pi * (b * b) * cos(angle);
        } else if (angle < halfPi + opening) {
            float crossing = asin(saturate(a / max(1e-6, sine)));
            float c = cos(crossing);
            float cap = c * sqrt(saturate(b * b - c * c)) + (b * b) * asin(saturate(c / b));
            float clipped = halfPi - crossing - 2 * sine * a * c + c * sin(crossing);
            projected = angle < halfPi ? clipped + pi * (b * b) * cos(angle) - cap * cos(angle)
                                       : clipped + cap * cos(angle);
        }
        result = projected / (pi * grid.y);
    }
    return saturate(saturate(result) * 1.03 - 0.03);
}

float4 fgPixel(BfIntegrationVertex input) : SV_Target0 {
    const float nv = input.uv.x;
    const float alpha = input.uv.y;
    const float alpha2 = alpha * alpha;
    const float3 v = float3(sqrt(1 - nv * nv), 0, nv);
    const float scale = 1.0 / 4294967296.0;
    uint s = (uint(v.x * 2147483648.0 + 2147483648.0) ^ 0xa3c59ac3u) * 0x9e3779b9u;
    s = (s ^ (s >> 16)) * 0x9e3779b9u;
    s = (s ^ (s >> 16)) * 0x9e3779b9u;
    float offset = float(s) * scale;
    float roughness = sqrt(alpha);
    float diffuseAlpha = max(roughness * roughness, 0.002);
    precise float3 integral = 0;
    [loop]
    for (uint i = 0; i < 4096; ++i) {
        // %32..54。4096 范围内逐位逆序乘 2^-32 与原始逐项累加二进制小数相同。
        float x = frac(i * (1.0 / 4096) + offset);
        float phi = frac(float(reversebits(i)) * scale + 0.49704423546791077) * 6.283185307179586;
        float2 axis = float2(cos(phi), -sin(phi));
        float z2 = (1 - x) / (1 + x * (alpha2 - 1));
        float3 h = float3(axis * sqrt(max(0, 1 - z2)), sqrt(z2));
        float vh = dot(v, h);
        float3 l = normalize(2 * vh * h - v);
        float nl = saturate(l.z);
        vh = saturate(vh);
        if (h.z > 0 && vh > 0 && nl > 0) {
            float visibility = 2 * nl * nv / (nv * bfVisibilityRoot(nl, alpha2) + nl * bfVisibilityRoot(nv, alpha2));
            float weight = visibility * vh / (saturate(h.z) * nv);
            integral.xy += float2(weight, exp2(log2(1 - vh) * 5) * weight);
        }
        // %132..206。漫反射采用同一序列的余弦分布，归一化分母仍为总样本数。
        float3 incoming = normalize(float3(axis * sqrt(x), sqrt(max(0, 1 - x))));
        if (incoming.z > 0) {
            float3 halfVector = normalize(incoming + v);
            integral.z += bfDiffuseResponse(saturate(dot(incoming, halfVector)), abs(halfVector.z) + 1e-5,
                incoming.z, 1 - saturate(nv), diffuseAlpha * diffuseAlpha);
        }
    }
    return float4(integral * (1.0 / 4096), bfCapIntegral(input.uv));
}

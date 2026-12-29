// dd6d5200 %57..131、%209..372。两路位移分别在局部 XZ 平面收缩并沿局部 Y 方向下移。
float3 bfRadialOffset(float3 local, float3x3 rows, float3 center, float radius, float value,
    float blend, float maxDepth, out float coverage) {
    float3 q = local - center;
    float t = saturate(2 - length(q.xz / (2 * radius)));
    float t2 = t * t;
    float t4 = t2 * t2;
    float falloff = ((35 * t4 - 20 * exp2(7 * log2(t))) + 70 * t2 * t4) - 84 * t * t4;
    float x = 0.1 + 0.9 * value;
    float remapped = 1 - (saturate(x) - 1) * (saturate(x) - 1);
    float2 uv = 2 * q.xz;
    float2 rotated = cos(q.y) * uv + sin(q.y) * float2(-uv.y, uv.x);
    float wave = sin(2 * rotated.x) + sin(2 * rotated.y) + sin(uv.x) + sin(uv.y);
    float amount = 0.3 + 0.7 * lerp(remapped, x, 0.1 * wave);
    float edge = saturate(4 * (lerp(amount, 1, amount * falloff) - 0.5));
    coverage = edge * edge * (3 - 2 * edge);
    float s = 0.8 * (exp2(0.5 * log2(lerp(coverage, amount, 0.5))) - 1);
    float3 radial = float3(q.x * s, q.y * (coverage - 1), q.z * s);
    float a = saturate(amount);
    float phaseValue = a * a * (3 - 2 * a);
    float scale = length(float3(rows[0].y, rows[1].y, rows[2].y));
    float y = min(max(maxDepth * scale * (phaseValue - 1), -q.y), 0);
    float3 collapse = float3(q.x * (2 * phaseValue - 2), y, q.z * (2 * phaseValue - 2));
    return lerp(radial, collapse, blend);
}

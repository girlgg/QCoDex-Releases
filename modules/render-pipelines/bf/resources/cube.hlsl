float3 distantRay(uint face, int2 slot, uint size) {
    float2 uv = (float2(slot) + 0.5) * (2.0 / size) - 1.0;
    float3 ray;
    switch (face) {
        case 0: ray = float3(1, -uv.y, -uv.x); break;
        case 1: ray = float3(-1, -uv.y, uv.x); break;
        case 2: ray = float3(uv.x, 1, uv.y); break;
        case 3: ray = float3(uv.x, -1, -uv.y); break;
        case 4: ray = float3(uv.x, -uv.y, 1); break;
        default: ray = float3(-uv.x, -uv.y, -1); break;
    }
    return normalize(ray);
}

float2 probeCubeUv(float3 d, out uint face) {
    float3 m = abs(d);
    if (m.z >= max(m.x, m.y)) {
        face = d.z >= 0 ? 4 : 5;
        return float2(d.z >= 0 ? d.x : -d.x, -d.y) / m.z;
    }
    if (m.y >= m.x) {
        face = d.y >= 0 ? 2 : 3;
        return float2(d.x, d.y >= 0 ? d.z : -d.z) / m.y;
    }
    face = d.x >= 0 ? 0 : 1;
    return float2(d.x >= 0 ? -d.z : d.z, -d.y) / m.x;
}


float4 bfCubeTexel(uint face, int2 p, int size, uint sourceKind);

float4 probeEdge(uint face, int2 p, int size, uint sourceKind) {
    if (any(p < 0) || any(p >= size)) {
        float3 ray = distantRay(face, p, size);
        p = clamp(int2((probeCubeUv(ray, face) + 1) * (0.5 * size)), 0, size - 1);
    }
    return bfCubeTexel(face, p, size, sourceKind);
}

float4 probeTap(uint face, int2 p, int size, uint sourceKind) {
    int2 q = clamp(p, 0, size - 1);
    if (all(q != p)) {
        return (probeEdge(face, q, size, sourceKind) + probeEdge(face, int2(q.x, p.y), size, sourceKind)
            + probeEdge(face, int2(p.x, q.y), size, sourceKind)) / 3;
    }
    return probeEdge(face, p, size, sourceKind);
}

float4 cubeBilinear(uint face, float2 uv, int size, uint sourceKind) {
    float2 p = uv * (size * 0.5) + (size * 0.5 - 0.5);
    int2 q = int2(floor(p));
    float2 f = frac(p);
    return lerp(lerp(probeTap(face, q, size, sourceKind), probeTap(face, q + int2(1, 0), size, sourceKind), f.x),
        lerp(probeTap(face, q + int2(0, 1), size, sourceKind), probeTap(face, q + 1, size, sourceKind), f.x), f.y);
}

int3 bfSkyAddress(uint face, int2 p, int size) {
    uint slot = (16384 - size * size) * 4 / 3 + p.y * size + p.x;
    return int3(slot % 1365, face * 16 + slot / 1365, 0);
}

// 48066959 %602..620。第一层的粗糙度受视角修正，第二层直接取平方值。
float3 bfReflectionRay(float3 axis, float3 reflected, float alpha) {
    float smoothness = 1 - alpha;
    return lerp(axis, reflected, smoothness * (sqrt(saturate(smoothness)) + alpha));
}

float3 bfSkySample(float3 axis, float3 reflected, float alpha, float lodAlpha) {
    float3 ray = bfReflectionRay(axis, reflected, alpha);
    float level = min(5.0, log2(1 + lodAlpha * 32));
    uint face;
    float2 uv = probeCubeUv(ray, face);
    uint size = 128u >> uint(level);
    return lerp(cubeBilinear(face, uv, size, 1).rgb,
        cubeBilinear(face, uv, max(4u, size >> 1), 1).rgb, frac(level));
}

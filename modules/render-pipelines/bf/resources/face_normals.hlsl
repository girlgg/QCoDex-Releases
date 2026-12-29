// 3037，8a9f4da2 → bb774764。后者仅消费每个三角形的前三个 half，未读取角度和面积。
[[vk::binding(0,0)]] cbuffer FaceCounts {
    uint vertices;
    uint triangles;
};
[[vk::binding(1,0)]] ByteAddressBuffer indices;
[[vk::binding(2,0)]] ByteAddressBuffer positions;
[[vk::binding(3,0)]] RWByteAddressBuffer triangleOutput;
[[vk::binding(4,0)]] ByteAddressBuffer neighbors;
[[vk::binding(5,0)]] ByteAddressBuffer triangleInput;
[[vk::binding(6,0)]] RWByteAddressBuffer directions;

uint2 packDirection(float3 v, uint w) {
    uint3 h = f32tof16(v);
    return uint2(h.x | (h.y << 16), h.z | (w & 0xffff0000u));
}

float3 readDirection(uint2 v) {
    return f16tof32(uint3(v.x & 65535, v.x >> 16, v.y & 65535));
}

[numthreads(64,1,1)]
void faceTriangles(uint3 tid : SV_DispatchThreadID) {
    if (tid.x >= triangles) {
        return;
    }
    uint3 at = (indices.Load3(tid.x * 12) + vertices * tid.y) * 48;
    float3 a = asfloat(positions.Load3(at.x));
    float3 b = asfloat(positions.Load3(at.y));
    float3 c = asfloat(positions.Load3(at.z));
    float3 n = cross(b-a,c-a);
    float inverse = 1.0 / sqrt(dot(n,n));
    n *= isinf(inverse) ? 0.0 : inverse;
    triangleOutput.Store2((tid.y * triangles + tid.x) * 8, packDirection(any(isnan(n)) ? 0 : n,0));
}

[numthreads(64,1,1)]
void faceDirections(uint3 tid : SV_DispatchThreadID) {
    if (tid.x >= vertices) {
        return;
    }
    // 456ce4e6 的每个顶点占 36 字节；最后四字节不参与本程序。
    uint at = neighbors.Load(56) + tid.x * 36;
    uint count = neighbors.Load(at) & 15;
    float3 sum = 0;
    for (uint i=1; i<=count; ++i) {
        uint index = (neighbors.Load(at + (i/2)*4) >> ((i&1)*16)) & 65535;
        sum += readDirection(triangleInput.Load2((tid.y * triangles + index) * 8));
    }
    float3 n = normalize(sum);
    uint dst = (tid.y * vertices + tid.x) * 48;
    directions.Store2(dst+24,packDirection(n,0));
    // 标志位 6 同时启用两条方向的原位正交化，保留各自的第四分量。
    [unroll]
    for (uint offset=32; offset<=40; offset+=8) {
        uint2 raw = directions.Load2(dst+offset);
        float3 v = readDirection(raw);
        directions.Store2(dst+offset,packDirection(normalize(v - n * dot(n,v)),raw.y));
    }
}

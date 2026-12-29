// 27309814 globals 8090，7e4b9f86。按新增实例的索引清除两套积分历史。
[[vk::binding(0, 0)]] cbuffer MeshWindClearParameters : register(b0) {
    uint clearCount;
};
[[vk::binding(1, 0)]] StructuredBuffer<uint> clearIndices : register(t0);
struct MeshWindHistory {
    float4 current;
    float4 previous;
    float4 secondCurrent;
    float4 secondPrevious;
};
[[vk::binding(2, 0)]] RWStructuredBuffer<MeshWindHistory> history : register(u0);

[numthreads(64, 1, 1)]
void meshWindClear(uint3 tid : SV_DispatchThreadID) {
    if (tid.x < clearCount) {
        history[clearIndices[tid.x]] = (MeshWindHistory)0;
    }
}

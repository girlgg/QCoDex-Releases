struct FFLocalProjection {
    column_major float4x4 clip;
    float bias, search, normal_offset, width;
    float a, b;
    uint page, wide;
    float4 segment, origin, center;
};
[[vk::binding(150,0)]] StructuredBuffer<FFLocalProjection> ff_projections;
static const float2 ff_layout = float2(8, 16);
float2 ff_tile(uint page) {
    return float2((page - 1) & 7, (page - 1) >> 3);
}

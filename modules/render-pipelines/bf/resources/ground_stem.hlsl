#ifdef BF_VOLUME_STEM
#define BF_GROUND_STEM
[[vk::binding(9, 1)]] Texture2D<float4> heightIndirection;
[[vk::binding(11, 1)]] Texture2D<float> groundHeight;
#else
struct BfStemDepthParams {
    uint4 coverage_words[1];
    uint draw_flags;
    float4 ground_page;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfStemDepthParams> params;
[[vk::binding(1, 1)]] Texture2D<float4> heightIndirection;
[[vk::binding(3, 1)]] Texture2D<float> groundHeight;
#endif

float bfStemHeight(float2 xz, float4 page) {
    float2 p = xz * page.x + 0.5;
    int2 cell = int2(floor(p * 256)) & 255;
    return bfHeightSample(groundHeight, p, heightIndirection.Load(int3(cell, 0))) * page.y;
}

// 3a71f9bb %119..325、ddf92429 %345..373 和 %612..633。投影和插值保留各自的乘加顺序。
float2 bfStemLift(BfRigidPosition p, float4 page, float4 controls) {
    float3 origin = float3(p.rows[0].w, p.rows[1].w, p.rows[2].w);
    if (abs(origin.y - bfStemHeight(origin.xz, page)) < controls.x) {
        precise float3 world = bfTransform(p.rows, p.local);
        precise float scale = length(float3(p.rows[0].y, p.rows[1].y, p.rows[2].y));
        precise float delta = bfStemHeight(world.xz, page) - world.y;
        precise float weight = saturate((p.local.y - controls.y) / (controls.z - controls.y));
        precise float projected = (delta + p.local.y * scale + controls.w * scale) * weight;
        float varyingLift = (delta + (p.local.y + controls.w) * scale) * weight;
        return float2(projected, varyingLift);
    }
    return 0;
}

float4 bfStemClip(BfRigidPosition p, float lift) {
    precise float3 relative = (bfTransform(p.rows, p.local) + float3(0, lift, 0)) * p.enabled - eye;
    return float4(bfProjectRow(clipX, relative), bfProjectRow(clipY, relative),
        bfProjectRow(clipZ, relative), bfProjectRow(clipW, relative));
}

#ifndef BF_GROUND_STEM
float4 groundStemDepth(BfVertex input) : SV_Position {
    BfRigidPosition p = bfRigidPosition(input, 2);
    return bfStemClip(p, bfStemLift(p, params.ground_page, asfloat(params.coverage_words[0])).x);
}
#endif

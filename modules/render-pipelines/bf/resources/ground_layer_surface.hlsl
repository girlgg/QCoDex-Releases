struct BfGroundLayerParams {
#ifdef BF_GROUND_BASE
    uint4 surface_words[2];
#else
    uint4 surface_words[8];
#endif
    uint4 collection_words[33];
    uint layer_program;
    uint draw_flags;
    float4 ground_page;
    float ground_distance_up;
    float ground_distance_side;
    uint use_ground_normal;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfGroundLayerParams> params;

// 8fb25209 %84..96、%139..148。像素阶段仅取变换后的法线列和第七顶点流。
struct BfGroundVertex {
    float4 clip : SV_Position;
    float3 world : TEXCOORD0;
    float3 axis : TEXCOORD1;
#ifndef BF_GROUND_BASE
    float2 overlayUV : TEXCOORD2;
    nointerpolation float originY : TEXCOORD3;
#endif
};

BfGroundVertex bfGroundLayerVertex(BfVertex input, uint partSlot) {
    BfRigidPosition p = bfRigidPosition(input, partSlot);
    float3 local = bfHalf4(bfStreamOffset(p.address, 2) + input.vertex * 8).xyz;
    BfGroundVertex result;
    result.clip = p.clip;
    result.world = p.world;
    result.axis = normalize(mul((float3x3)p.rows, local));
#ifndef BF_GROUND_BASE
    result.overlayUV = bfHalf2(streams.Load(bfStreamOffset(p.address, 7) + input.vertex * 4));
    result.originY = p.rows[1].w;
#endif
    return result;
}

#ifdef BF_GROUND_BASE
// fe63f571 %39..51、%84..97。仅需位置及法线流。
BfGroundVertex staticGroundBase(BfVertex input) {
    return bfGroundLayerVertex(input, 0);
}

// 11c01619 %26..47、%158..161 从 t10 取部件位，遮蔽变换后的位置。
BfGroundVertex rigidGroundBase(BfVertex input) {
    return bfGroundLayerVertex(input, 10);
}
#else
BfGroundVertex staticGroundLayer(BfVertex input) {
    return bfGroundLayerVertex(input, 0);
}
#endif

// 8860d6b5 %36..292。未启用局部层时初始颜色为零，标量 0.5，法线朝上。
#ifdef BF_GROUND_BASE
BfGBuffer groundBaseGBuffer(BfGroundVertex v) {
#else
BfGBuffer groundLayerGBuffer(BfGroundVertex v) {
#endif
    float3 color = 0;
    float3 normal = float3(0, 1, 0);
    float scalar = 0.5, coefficient = 0.5, mask = 0;
    float3 axis = normalize(v.axis);
#ifdef BF_GROUND_BASE
    // 98e6ee52 %586..605、%613..661、%675..686、%806..810，无局部层。
    uint4 c2 = params.surface_words[0];
    uint4 c3 = params.surface_words[1];
#else
    uint4 c2 = params.surface_words[2];
    uint4 c3 = params.surface_words[3];
    float4 c4 = asfloat(params.surface_words[4]);
    float4 c5 = asfloat(params.surface_words[5]);
    float4 c6 = asfloat(params.surface_words[6]);
    float4 c7 = asfloat(params.surface_words[7]);
    bfApplySurfaceLayer(asfloat(params.surface_words[0]), asfloat(params.surface_words[1]), asfloat(c3.yz),
        float4(asfloat(c3.w), c4.xyz), float4(c4.w, c5.xyz), float4(c5.w, c6.xyz), float4(c6.w, c7.xyz),
        params.collection_words, surfaceSampler, v.world, v.world.y - v.originY, v.overlayUV, axis,
        1, 0, color, scalar, coefficient, mask, normal);

#endif
    float2 channels = 1;
    bfMixGround(params.ground_page, asfloat(c2.yz), c3.x == 0, v.world, axis, 0, color, scalar, normal, channels);
    float3 unusedColor = 0;
    bfHeightFactors(params.collection_words[0], params.collection_words[1], c2.w != 0, v.world.y, 0,
        unusedColor, coefficient, scalar);
    float3 view = normalize(eye - v.world);
    if (dot(normal, view) <= 0) {
        normal = reflect(normal, view);
    }
    return bfProjectedOutput(normal, view, float4(c2.x == 0 ? color : 0, scalar),
        coefficient, 0, saturate(channels.x), saturate(channels.y));
}

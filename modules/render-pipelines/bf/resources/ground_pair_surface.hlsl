// d7811eb3 只读 t33、t34。高度页仍使用第二路插值的局部位置。
struct BfGroundPairParams {
    uint4 surface_words[5];
    uint4 collection_words[33];
    uint layer_program;
    uint draw_flags;
    float4 ground_page;
    float ground_distance_up;
    float ground_distance_side;
    uint use_ground_normal;
};
[[vk::binding(0,1)]] ConstantBuffer<BfGroundPairParams> params;
[[vk::binding(1,1)]] Texture2D<float4> normalMap;
[[vk::binding(2,1)]] SamplerState surfaceSampler;
[[vk::binding(3,1)]] Texture2D<float4> colorMap;

BfLayeredVertex staticDetail(BfVertex input) {
    return bfDetailVertex(input, false, false);
}

BfGBuffer detailGBuffer(BfLayeredVertex v) {
    float2 uv = v.uv.xy * asfloat(params.surface_words[1].xy);
    float4 base = colorMap.SampleBias(surfaceSampler, uv, mipBias);
    float4 packed = normalMap.SampleBias(surfaceSampler, uv, mipBias);
    float3 color = bfDetailOverlay(base.rgb, asfloat(params.surface_words[0].xyz));
    float scalar = base.w;
    // %81..173。物体空间法线转回切线基，alpha 区间按原始开关路由。
    float3x4 object = bfObject(bfTransformBase(bfInstanceAddress(v.instanceIndex), false, 0));
    float3x3 basis = float3x3(v.rowX, v.rowY, v.rowZ);
    uint4 routing = params.surface_words[2];
    bool objectSpace = routing.w != 0;
    float3 local = objectSpace ? mul(mul((float3x3)object, packed.xyz * 2 - 1), basis) : bfProjectedNormal(packed.xy);
    float3 normal = mul(basis, local);
    float2 range = asfloat(routing.yz);
    float mask = saturate((packed.w - range.x) / (range.y - range.x));
    float2 channels = float2(objectSpace ? mask : packed.z, routing.x && !objectSpace ? mask : 1);
    float3 axis = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
    uint4 controls = params.surface_words[3];
    bfMixGround(params.ground_page, asfloat(controls.yz), params.surface_words[4].x == 0,
        v.world, axis, 0, bfTransform(object, v.localPosition).xz, color, scalar, normal, channels);
    // %738..786、%938..945。高度只影响系数和标量。
    float coefficient = 0.5;
    float3 unusedColor = 0;
    bfHeightFactors(params.collection_words[0], params.collection_words[1],
        controls.w != 0, v.world.y, 0, unusedColor, coefficient, scalar);
    float3 view = normalize(eye - v.world);
    float facing = dot(normal, view);
    if (facing <= 0) {
        normal -= 2 * facing * view;
    }
    return bfProjectedOutput(normal, view, float4(controls.x == 0 ? color : 0, saturate(scalar)),
        coefficient, 0, saturate(channels.x), saturate(channels.y));
}

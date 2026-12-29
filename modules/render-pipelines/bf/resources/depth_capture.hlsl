// 按源像素读出相机深度。保留反向 Z 与清除值，不做线性化。
[[vk::binding(0, 0)]] Texture2D<float> cameraDepth;
[[vk::binding(1, 0)]] RWTexture2D<float> snapshot;

// 只复制反向深度，不触碰视图的模板位。像素中心在两个附件中一一对应。
float4 oceanDepthVertex(uint id : SV_VertexID) : SV_Position {
    return float4(id == 1 ? 3 : -1, id == 2 ? 3 : -1, 0, 1);
}

float oceanDepthPixel(float4 pixel : SV_Position) : SV_Depth {
    return cameraDepth.Load(int3(uint2(pixel.xy), 0));
}

[numthreads(8, 8, 1)]
void captureDepth(uint3 id : SV_DispatchThreadID) {
    uint width, height;
    cameraDepth.GetDimensions(width, height);
    if (id.x < width && id.y < height) {
        snapshot[id.xy] = cameraDepth.Load(int3(id.xy, 0));
    }
}

// 与表面深度在同一阶段读出，保留模板的全部八位。
[[vk::binding(13, 0)]] Texture2D<uint> cameraStencil;
[[vk::binding(14, 0), vk::image_format("r8ui")]] RWTexture2D<uint> stencilSnapshot;

[numthreads(8, 8, 1)]
void captureStencil(uint3 id : SV_DispatchThreadID) {
    uint w, h;
    cameraStencil.GetDimensions(w, h);
    if (id.x < w && id.y < h) {
        stencilSnapshot[id.xy] = cameraStencil.Load(int3(id.xy, 0));
    }
}

[[vk::binding(2, 0)]] StructuredBuffer<float4> boxOrder;
[[vk::binding(3, 0)]] RWTexture2D<float4> boxOutput;

[numthreads(32, 1, 1)]
void boxPriority(uint3 id : SV_DispatchThreadID) {
    boxOutput[id.xy] = boxOrder[id.x];
}

#if defined(BF_BOX_WORDS)
typedef uint4 BfFaceValue;
#elif defined(BF_BOX_FLOAT)
typedef float4 BfFaceValue;
#else
typedef float BfFaceValue;
#endif
[[vk::binding(4, 0)]] Texture2D<BfFaceValue> face0;
[[vk::binding(5, 0)]] Texture2D<BfFaceValue> face1;
[[vk::binding(6, 0)]] Texture2D<BfFaceValue> face2;
[[vk::binding(7, 0)]] Texture2D<BfFaceValue> face3;
[[vk::binding(8, 0)]] Texture2D<BfFaceValue> face4;
[[vk::binding(9, 0)]] Texture2D<BfFaceValue> face5;

// 六张原尺寸的反向深度依次纵向排列。无重采样或跨面滤波。
[numthreads(8, 8, 1)]
void boxFaces(uint3 id : SV_DispatchThreadID) {
    int3 at = int3(id.xy, 0);
    BfFaceValue d;
    switch (id.z) {
    case 0: d = face0.Load(at); break;
    case 1: d = face1.Load(at); break;
    case 2: d = face2.Load(at); break;
    case 3: d = face3.Load(at); break;
    case 4: d = face4.Load(at); break;
    default: d = face5.Load(at); break;
    }
    uint2 dst = uint2(id.x, id.y + id.z * 256);
#if defined(BF_BOX_WORDS) || defined(BF_BOX_FLOAT)
    boxOutput[dst] = float4(d);
#else
    snapshot[dst] = d;
#endif
}

[[vk::binding(10, 0)]] StructuredBuffer<float4> fadeByFace;

// PBRStaticIBLPostProcess 的非体积介质排列。bb87c380 %18..57 反投影后取负视图 Z，b2c57da0 直接写 1。
[numthreads(8, 8, 1)]
void boxCoverage(uint3 id : SV_DispatchThreadID) {
    uint2 at = uint2(id.x, id.y + id.z * 256);
    float4 control = fadeByFace[id.z];
    float depth = cameraDepth.Load(int3(at, 0));
    float distance = (0.1 * control.z) / (depth * (control.z - 0.1) + 0.1);
    float q = depth == 0 ? 0 : 1 - saturate((distance - control.x) / max(0.0001, control.y));
    snapshot[at] = control.w != 0 ? 1 : q * q * (3 - 2 * q);
}

[[vk::binding(11, 0)]] Texture2D<float4> boxLighting;
[[vk::binding(12, 0)]] cbuffer BfBoxExposure {
    float sceneExposure : packoffset(c101.w);
};

// 6070e63..70 和 84cc0a3。线性光照转换到静态局部曝光后按 bb87c380 %57..60 预乘。
[numthreads(8, 8, 1)]
void boxPost(uint3 id : SV_DispatchThreadID) {
    uint2 at = uint2(id.x, id.y + id.z * 256);
    float coverage = cameraDepth.Load(int3(at, 0));
    float3 local = boxLighting.Load(int3(at, 0)).rgb * (0.01 / sceneExposure);
    boxOutput[at] = float4(coverage * local, coverage);
}

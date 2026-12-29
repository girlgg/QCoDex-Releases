#define BF_VOLUME_STEM
[[vk::binding(1, 1)]] Texture3D<float4> volumeMap;
[[vk::binding(3, 1)]] Texture2DArray<float4> details;
[[vk::binding(5, 1)]] Texture2D<float4> normals;
[[vk::binding(7, 1)]] Texture2D<float4> colors;

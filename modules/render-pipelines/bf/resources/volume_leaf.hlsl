#define BF_VOLUME_LEAF
[[vk::binding(1, 1)]] Texture3D<float4> volumeMap;
[[vk::binding(3, 1)]] Texture2D<float4> normals;
[[vk::binding(5, 1)]] Texture2D<float4> colors;

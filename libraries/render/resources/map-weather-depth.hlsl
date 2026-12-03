struct WeatherDepthUniform {
    float4 domain;
    uint4 shape;
    float4 normalization;
    float4 steps;
};

struct WeatherDepthNode {
    uint first_child;
    float height;
};

[[vk::binding(10, 0)]] ConstantBuffer<WeatherDepthUniform> weather_depth;
[[vk::binding(11, 0)]] StructuredBuffer<uint> weather_tiles;
[[vk::binding(12, 0)]] StructuredBuffer<WeatherDepthNode> weather_nodes;
[[vk::binding(13, 0)]] RWTexture2DArray<float> weather_depth_write;

// Evaluate the same strict quadrant splits as the original indoor exclusion decompressor.
float sample_weather_height(float2 source_xy) {
    const float2 relative = source_xy - weather_depth.domain.xy;
    const float edge = weather_depth.domain.z;
    const int2 tile = int2(floor(relative / edge));
    if (any(tile < 0) || any(uint2(tile) >= weather_depth.shape.xy)) {
        return 0.0;
    }
    const uint root = weather_tiles[uint(tile.y) * weather_depth.shape.x + uint(tile.x)];
    if (root == 0xffffffffu) {
        return 0.0;
    }

    float2 local_xy = relative - float2(tile) * edge;
    float half_edge = edge * 0.5;
    uint group = root;
    [loop]
    for (;;) {
        const uint x = local_xy.x > half_edge ? 1u : 0u;
        const uint y = local_xy.y > half_edge ? 1u : 0u;
        const WeatherDepthNode node = weather_nodes[group + x + 2u * y];
        if (node.first_child == 0xffffffffu) {
            return saturate((node.height - weather_depth.domain.w) * weather_depth.normalization.x);
        }
        local_xy -= float2(x, y) * half_edge;
        half_edge *= 0.5;
        group = root + node.first_child;
    }
}

[numthreads(8, 8, 1)]
void cs_map_weather_depth(uint3 texel : SV_DispatchThreadID) {
    const uint edge = weather_depth.shape.z;
    if (any(texel.xy >= edge) || texel.z >= weather_depth.shape.w) {
        return;
    }
    const float step = weather_depth.steps[texel.z];
    const float2 eye = engine_source_position(frame.camera_exposure.xyz).xy;
    const float2 center = floor(eye / step) * step;
    const float2 source = center + (float2(texel.xy) + 0.5 - 0.5 * float(edge)) * step;
    weather_depth_write[texel] = sample_weather_height(source);
}

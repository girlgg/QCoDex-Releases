/** @brief 只采全覆盖四像素足迹；rgb/w 保留覆盖及响应所需的原始采样值。 */
bool terrain_covered_sample(Texture2D<float4> coverage, float2 uv, out float4 value) {
    uint width, height;
    coverage.GetDimensions(width, height);
    const float2 position = uv * float2(width, height) - 0.5;
    const int2 pixel = int2(floor(position));
    value = 0.0;
    if (any(pixel < 0) || any(pixel + 1 >= int2(width, height))) {
        return false;
    }

    const float4 top_left = coverage.Load(int3(pixel, 0));
    const float4 top_right = coverage.Load(int3(pixel + int2(1, 0), 0));
    const float4 bottom_left = coverage.Load(int3(pixel + int2(0, 1), 0));
    const float4 bottom_right = coverage.Load(int3(pixel + 1, 0));
    if (any(float4(top_left.x, top_right.x, bottom_left.x, bottom_right.x) != 1.0)) {
        return false;
    }
    if (all(float4(top_left.w, top_right.w, bottom_left.w, bottom_right.w) > 0.0)) {
        const float2 weight = frac(position);
        value = lerp(lerp(top_left, top_right, weight.x), lerp(bottom_left, bottom_right, weight.x), weight.y);
    }
    return true;
}

bool terrain_raster_sample(float2 uv, out float4 value) {
    return terrain_covered_sample(raster_coverage_texture, uv, value);
}

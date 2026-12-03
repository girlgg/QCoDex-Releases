/** @brief 选择与源坐标相交的全部有效页中优先覆盖图块内部的完整双线性区域。 */
int terrain_atlas_page(float2 source_xz, out float2 terrain_uv) {
    uint width, height, layers;
    raster_coverage_texture.GetDimensions(width, height, layers);
    const float2 size = float2(width, height);
    const float2 border = 4.0 / size;
    int selected = -1;
    terrain_uv = 0.0;
    for (int layer = 0; layer < int(layers); ++layer) {
        const float4 transform = load_page_transforms(int2(0, layer), 0);
        const float2 uv = source_xz * transform.xy + transform.zw;
        const int2 pixel = int2(floor(uv * size - 0.5));
        if (any(pixel < 0) || any(pixel + 1 >= int2(width, height))) {
            continue;
        }

        const float4 coverage = float4(
            raster_coverage_texture.Load(int4(pixel, layer, 0)).r,
            raster_coverage_texture.Load(int4(pixel + int2(1, 0), layer, 0)).r,
            raster_coverage_texture.Load(int4(pixel + int2(0, 1), layer, 0)).r,
            raster_coverage_texture.Load(int4(pixel + 1, layer, 0)).r);
        if (any(coverage != 1.0)) {
            continue;
        }

        if (all(uv >= border) && all(uv < 1.0 - border)) {
            selected = layer;
            terrain_uv = uv;
            break;
        }
        if (selected < 0) {
            selected = layer;
            terrain_uv = uv;
        }
    }
    return selected;
}

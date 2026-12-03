// Each HLSL row stores one original WGSL vec3 column. The callers
// consume only axes[0] and axes[1], without matrix multiplication.
// Complete value records and forward-used function declarations.

bool qcm_card_grid_center(float2 tile, float count);
// Native fixed-axis CARD vertex programs convert C62.w with fptosi, then
// select YZ, negative-XZ, or the default XY axes. Sizes come from current C61.
float2x3 qcm_card_fixed_axes(float2 size, int orientation) {
    if (orientation == 0) {
        return float2x3(float3(0.0, size.x, 0.0), float3(0.0, 0.0, size.y));
    }
    if (orientation == 1) {
        return float2x3(float3(-size.x, 0.0, 0.0), float3(0.0, 0.0, size.y));
    }
    return float2x3(float3(size.x, 0.0, 0.0), float3(0.0, size.y, 0.0));
}

// Native grid selectors convert authored C61.w to uint, then bypass the
// spherical basis for the centre tile of an odd grid. This does not infer
// a tile count from a particular material or a table's captured dimensions.
bool qcm_card_grid_center(float2 tile, float count) {
    uint dimension = uint(count);
    precise float middle = float((dimension - 1u) >> 1u);
    return (dimension & 1u) != 0u && all(tile == ((float2)(middle)));
}
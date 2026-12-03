float terrain_hole_coverage(float2 uv) {
    const float2 mask_uv = uv * params.mask_uv.xy + params.mask_uv.zw;
    return sample_hole_mask(mask_uv).r == 0.0 ? 1.0 : 0.0;
}

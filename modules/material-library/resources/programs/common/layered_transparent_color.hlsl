UnlitAttributes evaluate_material(Surface surface) {
    const float2 layer_uv = surface.uv_layers[1];
    const float3 base_mask = sample_base_mask(surface.uv).rgb;
    const float2 layer_mask = sample_layer_mask(layer_uv).rg;
    const float layer = saturate(dot(base_mask.rg, layer_mask));
    float opacity = params.base_opacity + layer;
    if (params.extra_mask_enabled != 0) {
        opacity += base_mask.b * sample_extra_mask(layer_uv).b;
    }
    UnlitAttributes material;
    const float3 base_tint = params.use_vertex_tint != 0 ? surface.color.rgb : params.base_tint;
    material.color = lerp(base_tint, params.layer_tint, layer);
    material.opacity = saturate(opacity);
    return material;
}

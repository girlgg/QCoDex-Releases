// requires: qcm_map_layers, qcm_native_bank9
// Current file image aliases. Outputs retain independent transport and Side operations.
struct qcm_map_banked_layer {
    uint4 words, r86, r87, r88, r89;
    float4 uv;
    float phase;
    uint images;
};
qcm_map_banked_layer qcm_map_banked_layer_make(uint4 words, uint4 r86, uint4 r87, uint4 r88,
    uint4 r89, float4 uv, float phase, uint images) {
    qcm_map_banked_layer a;
    a.words = words; a.r86 = r86; a.r87 = r87; a.r88 = r88; a.r89 = r89;
    a.uv = uv; a.phase = phase; a.images = images; return a;
}
uint qcm_map_banked_index(uint images, uint role) { return (images >> (role * 4u)) & 15u; }
float4 qcm_map_banked_sample(uint images, uint role, float2 uv, float2 dx, float2 dy, float4 absent) {
    uint index = qcm_map_banked_index(images, role);
    if (index == 15u) return absent;
    float4 value = qcm_bank9_grad(index, uv, dx, dy);
    // UI texturing never changes source/residency authority.
    return frame.light_count.y != 0u ? value : absent;
}
qcm_map_layer qcm_map_banked_local(Surface s, qcm_map_banked_layer layer, uint ordinal,
    float2 uv, float2 dx, float2 dy) {
    float4 colour = qcm_map_banked_sample(layer.images, 0u, uv, dx, dy, float4(1.0, 1.0, 1.0, 1.0));
    float4 normal = qcm_map_banked_sample(layer.images, 1u, uv, dx, dy, float4(0.0, 0.5, 1.0, 0.5));
    float4 tint = qcm_map_banked_sample(layer.images, 2u, uv, dx, dy, float4(1.0, 1.0, 1.0, 1.0));
    float4 emission = qcm_map_banked_sample(layer.images, 6u, uv, dx, dy, float4(0.0, 0.0, 0.0, 0.0));
    qcm_map_layer local = qcm_map_layer_local(layer.words, layer.r86, layer.r87,
        layer.r88, layer.r89, colour, normal, tint, emission);
    return qcm_map_layer_source_frame(local, layer.words, s.normal_transforms[0], ordinal, 0u);
}
float qcm_map_banked_weight(Surface s, qcm_map_banked_layer layer, uint ordinal,
    float2 uv, float2 dx, float2 dy, float2 pdx, float2 pdy) {
    float4 gate = qcm_map_banked_sample(layer.images, 3u, s.uv, pdx, pdy, float4(0.0, 0.0, 0.0, 0.0));
    float4 mask = qcm_map_banked_sample(layer.images, 4u, uv, dx, dy, float4(1.0, 1.0, 1.0, 1.0));
    float4 height = qcm_map_banked_sample(layer.images, 5u, uv, dx, dy, float4(1.0, 1.0, 1.0, 1.0));
    return qcm_map_layer_weight(s.color, layer.words.x, ordinal, gate.r, mask.r, height.r, layer.r86.w, 1u);
}
qcm_map_layer qcm_map_banked_surface(Surface s, qcm_map_banked_layer layers[4], uint count) {
    float2 uv[4], dx[4], dy[4];
    // All fine derivatives precede varying sampled-weight branches.
    for (uint k = 0u; k < 4u; ++k) {
        qcm_map_banked_layer layer = layers[k];
        uv[k] = qcm_map_layer_uv(qcm_map_layer_source_uv(s, layer.words, k, 0u),
            layer.uv, layer.words, layer.r86, layer.r89, layer.phase);
        dx[k] = ddx_fine(uv[k]); dy[k] = ddy_fine(uv[k]);
    }
    float2 pdx = ddx_fine(s.uv), pdy = ddy_fine(s.uv);
    qcm_map_layer value = qcm_map_banked_local(s, layers[0], 0u, uv[0], dx[0], dy[0]);
    for (uint k = 1u; k < count; ++k) {
        qcm_map_banked_layer layer = layers[k];
        if (!qcm_map_layer_active(layer.words)) continue;
        float weight = qcm_map_banked_weight(s, layer, k, uv[k], dx[k], dy[k], pdx, pdy);
        if (weight >= 0.003921568859368563) {
            qcm_map_layer current = qcm_map_banked_local(s, layer, k, uv[k], dx[k], dy[k]);
            value = qcm_map_layer_blend(value, current, layer.words.x, weight);
        }
    }
    return value;
}

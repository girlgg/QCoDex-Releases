VertexOutput card_vertex(VertexInput input) {
    return foliage_prepare_color_vertex(input, engine_vertex_values(input));
}

UnlitAttributes evaluate_material(Surface surface) {
    const float4 card = foliage_color_coverage(surface);
    UnlitAttributes result;
    result.color = card.rgb;
    result.opacity = card.a;
    return result;
}

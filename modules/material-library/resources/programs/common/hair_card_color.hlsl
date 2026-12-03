// 毛发卡片的本地染色和贴图覆盖。两端颜色用原始贴图的 G 通道插值。
UnlitAttributes evaluate_material(Surface surface) {
    float4 card = sample_hair_card(surface.uv);
    UnlitAttributes result;
    float3 color = lerp(params.first_color, params.second_color, card.g);
    if (card.b >= params.third_color_cutoff) {
        color = params.third_color;
    }
    result.color = saturate(color);
    result.opacity = saturate(card.a * params.coverage_multiplier);
    return result;
}

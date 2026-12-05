/** @brief 两条原始高差渐变均为零时保留局部响应，其余区域呈现缺口。 */
MaterialAttributes evaluate_material(Surface surface) {
    const terrain_detail_values local = terrain_detail_surface(surface,
        ddx_coarse(surface.world_position), ddy_coarse(surface.world_position));
    if (engine_source_position(surface.world_position).y <= params.local_height_threshold) {
        return terrain_receiver_diagnostic(surface);
    }
    return terrain_detail_response(surface, local);
}

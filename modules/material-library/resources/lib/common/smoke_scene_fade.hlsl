/** @brief 将工作台已完成的真实场景视深与参考深度换算为原始源单位。 */
float smoke_scene_fade(Surface surface, float reference_depth) {
    const float scene_depth = engine_scene_view_depth(int2(surface.fragment_position.xy));
    const float3 eye = frame.camera_exposure.xyz;
    const float display_to_source =
        length(engine_source_position(eye + engine_camera_forward()) - engine_source_position(eye));
    return saturate((scene_depth - reference_depth) * display_to_source * params.depth_fade);
}

/** @brief 支持原始作者的正向与反向 UV 衰减范围。 */
float2 smoke_uv_fade(float2 uv) {
    const float2 first = float2(params.horizontal_fade.x, params.vertical_fade.x);
    const float2 last = float2(params.horizontal_fade.y, params.vertical_fade.y);
    return saturate((uv - first) / (last - first));
}

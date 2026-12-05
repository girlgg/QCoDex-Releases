MaterialAttributes evaluate_material(Surface surface) {
    MaterialAttributes result;
    result.color = sample_color(surface.uv).rgb;
    result.normal = surface.world_normal;
    result.opacity = terrain_hole_coverage(surface.uv);
    result.occlusion = 1.0;
    result.roughness = 1.0;
    result.lighting_ready = false;
    result.receiver_color_ready = false;

    terrain_ground_atlas(surface.uv, result);
    return result;
}

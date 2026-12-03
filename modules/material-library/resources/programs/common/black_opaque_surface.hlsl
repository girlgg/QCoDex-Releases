MaterialAttributes evaluate_material(Surface surface) {
    MaterialSurfaceResponse response = (MaterialSurfaceResponse)0;
    response.normal = normalize(surface.raw_world_normal);
    response.roughness = 0.5;
    response.occlusion = 1.0;
    response.opacity = 1.0;
    return response;
}

Surface engine_surface_dual_at_sample(VertexOutputDual input, bool front_facing, uint sample_index) {
    Surface s = (Surface)0;
    s.world_position = input.sample_world_position; s.model_position = input.sample_model_position; s.baked_sample = input.baked_sample;
    s.source_instance_xy = input.source_instance_xy;
#ifdef QCODEX_MAP_SURFACE_LIGHTMAP
    s.lightmap_uv = input.lightmap_uv;
#endif
    // Dual has no mesh normal/tangent carriers.
    s.fragment_position = input.clip_position; s.sample_index = sample_index; s.sample_index_available = true;
    s.center_uv = input.uv; s.center_color = input.color;
    s.center_clip_position = input.center_clip_position; s.center_clip_position_available = true;
    s.world_normal = normalize(input.sample_world_normal); s.raw_world_normal = input.sample_world_normal;
    s.world_tangent = input.sample_world_tangent; s.uv = input.sample_uv;
    for (uint i = 0u; i < 4u; ++i) s.uv_layers[i] = input.sample_uv;
    for (uint j = 0u; j < 3u; ++j) s.normal_transforms[j] = float4(1.0, 0.0, 0.0, 1.0);
    s.color = input.sample_color; s.view_dir = normalize(frame.camera_exposure.xyz - input.sample_world_position);
    s.front_facing = front_facing; s.object_to_world = engine_columns3(input.object_axis_x, input.object_axis_y, input.object_axis_z.xyz);
    s.object_scale = input.object_axis_z.w; return s;
}

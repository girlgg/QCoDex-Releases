// Original single-layer local-channel output. RGB precedes side/scene lanes;
// the original instance SRV tint/UV overrides are not recovered by this entry.
// Later side/T/coverage/discard and native lighting retain their old omissions.
// The preview dielectric split is bounded to this evidenced UNORM S range.
SurfaceLitAttributes evaluate_material(Surface s) {
    float2 uv=s.uv*params.layer_uv.xy+params.layer_uv.zw;
    qcm_local513_PreSideSurface local=qcm_local513_single_layer_surface(sample_color(uv),sample_normal(uv),params.tint_words.x,params.surface_words.x,params.surface_words.y);
    qcm_local513_NormalFrame normal_frame=qcm_local513_normal_frame(s.raw_world_normal,s.world_tangent.xyz,s.world_tangent.w,s.front_facing,params.frame_words.y,local.local_normal_xy);
    SurfaceLitAttributes a=surface_lit_defaults(s);a.albedo=local.pre_side_scene_layer_rgb;
    a.reflectance=local.encoded_s;a.smoothness=clamp(local.smoothness_g,0.0,1.0);a.normal=normal_frame.world_normal;
    a.occlusion=1.0; // visibility_b is not mapped to ambient AO.
    a.emissive=0.0;a.opacity=1.0;a.coverage=1.0;a.transmittance=0.0;return a;
}

MaterialAttributes evaluate_material(Surface s){
    MaterialSurfaceResponse a=(MaterialSurfaceResponse)0;
    a.diffuse=params.base_color*(1.0-params.metallic);a.f0=lerp(float3(0.04,0.04,0.04),params.base_color,params.metallic);
    a.roughness=params.roughness;a.normal=s.world_normal;a.emission=params.emission;a.occlusion=1.0;a.opacity=1.0;return a;
}

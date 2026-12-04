// Source-qualified local direction/reflection with explicit studio illumination.
// Current source-qualified two-direction material kernels feed both light paths.
// Native scene replacements and analytic lamp cap/width integration stay separate.
SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a=qcm_local_layers_evaluate(s);
    a.material_valid=a.material_valid&&params.source_native_lighting_profile==3u;
    if (params.source_native_lighting_profile == 3u) {
        a.directional_gain = params.source_native_directional_gain;
        a.primary_smoothness_scale = params.source_native_primary_smoothness_scale;
    }
    if ((params.l0_words.y&0x40000u)!=0u) {
        qcm_F323Uv uv=qcm_local_layer_uv(params.l0_words, params.l0_r89, s, 0u, s.uv);
        // Uniform feature branch; sample before any varying validity return.
        float4 direction_sample=sample_l0_direction(uv.value);
        precise float sign=select(!s.front_facing&&((params.prefix.y&4096u)!=0u),-1.0,1.0);
        precise float3 tangent=s.world_tangent.xyz*sign;
        precise float3 bitangent=(cross(s.raw_world_normal,s.world_tangent.xyz)*s.world_tangent.w)*sign;
        qcm_r84_Directions directions=qcm_r84_directions(direction_sample,params.l0_r93.x,
            a.normal,tangent,bitangent,asfloat(params.r84_prefix9.w));
        qcm_r84_Vector reflection=qcm_r84_reflection(directions,a.normal,-s.view_dir);
        a.material_valid=a.material_valid&&uv.valid&&engine_l0_direction_is_resident()
            &&directions.issues==0u&&reflection.issues==0u;
        if (a.material_valid) {
            a.environment_reflection=float4(reflection.value,1.0);
            if (params.source_native_lighting_profile == 3u) {
                a.directional_enabled=true;
                a.directional_first=float4(directions.first,directions.b);
                a.directional_second=directions.second;
            }
        }
    }
    return a;
}

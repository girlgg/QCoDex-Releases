// Source-qualified local direction/reflection with explicit studio illumination.
// Native scene replacements and the separate two-lobe light service are not run.
SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a=qcm_local_layers_evaluate(s);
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
        if (a.material_valid) a.environment_reflection=float4(reflection.value,1.0);
    }
    return a;
}

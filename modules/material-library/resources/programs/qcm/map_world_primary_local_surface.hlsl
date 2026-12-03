// Actual primary World local-six output, retaining the native zero phi.
SurfaceLitAttributes evaluate_material(Surface s){
    qcm_map_primary_state value=qcm_map_primary_local(s,qcm_map_nonzero_control_words(params.l0_words));
    return qcm_map_primary_surface_output(s,value.local,params.prefix_words,2u,float3(0,0,0),surface_lit_side_defaults());
}

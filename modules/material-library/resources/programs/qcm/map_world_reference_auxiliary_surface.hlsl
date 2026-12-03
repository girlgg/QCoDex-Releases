// Auxiliary bank keeps native EXEC23 filtering and the same reference UV/Q.
SurfaceLitAttributes evaluate_material(Surface s){
    qcm_map_primary_state input=qcm_map_primary_local(s,qcm_map_auxiliary_colour(params.l0_words));
    return qcm_map_primary_surface_output(s,input.local,params.prefix_words,2u,float3(0,0,0),surface_lit_side_defaults());
}

// Pure auxiliary-filtered texture-gate recurrence on original primary UV.
SurfaceLitAttributes evaluate_material(Surface s){return qcm_map_primary_surface_output(s,qcm_map_primary_fold(s,true),params.prefix_words,2u,float3(0,0,0),surface_lit_side_defaults());}

// Pure texture-gate recurrence; all layers share original primary UV.
SurfaceLitAttributes evaluate_material(Surface s){return qcm_map_primary_surface_output(s,qcm_map_primary_fold(s,false),params.prefix_words,2u,float3(0,0,0),surface_lit_side_defaults());}

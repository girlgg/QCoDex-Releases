// File controls select local operations; the programme declares its actual vertex/output interface.
SurfaceLitAttributes evaluate_material(Surface s) {
    qcm_map_world_packet packets[4]={
        qcm_map_world_packet_make(params.l0_words,params.l0_r86,params.l0_r87,params.l0_r88,params.l0_r89,uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),params.l0_uv),
        qcm_map_world_packet_make(params.l1_words,params.l1_r86,params.l1_r87,params.l1_r88,params.l1_r89,uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),params.l1_uv),
        qcm_map_world_packet_make(params.l2_words,params.l2_r86,params.l2_r87,params.l2_r88,params.l2_r89,uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),params.l2_uv),
        qcm_map_world_packet_make(params.l3_words,params.l3_r86,params.l3_r87,params.l3_r88,params.l3_r89,uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),params.l3_uv)
    };
    return qcm_map_world_local_fold(s,packets,bool4(true,true,true,true),false,0u,false,true,
        params.reference_layer_weight_scale,false,params.continuous_layer_weight!=0u,params.angular_layer_basis!=0u);
}
uint evaluate_coverage(Surface s) {
    return qcm_map_world_local_coverage(s,false,false);
}

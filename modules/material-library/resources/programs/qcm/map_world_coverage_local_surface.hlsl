// File controls select local operations; the programme declares its actual vertex/output interface.
SurfaceLitAttributes evaluate_material(Surface s) {
    qcm_map_world_packet packets[4]={
        qcm_map_world_packet_make(params.l0_words,params.l0_r86,params.l0_r87,params.l0_r88,params.l0_r89,uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),params.l0_uv),
        qcm_map_world_packet_make(uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),float4(1.0,1.0,0.0,0.0)),
        qcm_map_world_packet_make(uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),float4(1.0,1.0,0.0,0.0)),
        qcm_map_world_packet_make(uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),uint4(0u,0u,0u,0u),float4(1.0,1.0,0.0,0.0))
    };
    return qcm_map_world_local_fold(s,packets,bool4(false,false,false,false),false,2u,false,false,1.0,true);
}
uint evaluate_coverage(Surface s) {
    return qcm_map_world_local_coverage(s,true,true);
}

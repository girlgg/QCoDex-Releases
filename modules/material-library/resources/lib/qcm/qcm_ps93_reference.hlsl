// Original NoScreen/NoOverlay single-output projection. Edge/MFP cuts remain
// host obligations; this output consumes local BRDF and execution presence.
SurfaceLitAttributes qcm_ps93_reference_attributes(Surface s,qcm_map_layer layer,float presence,uint4 prefix_words){
    // Amount0 annihilates latent RGB light products, but execution presence
    // survives rough-diffuse consumers. Native MRT0/MRT1 are not claimed.
    SurfaceLitSide side=(SurfaceLitSide)0;side.presence=presence;side.angular_diffuse_enabled=true;
    return qcm_map_layer_surface_output(s,layer,prefix_words,1u,float3(0,0,0),side);
}

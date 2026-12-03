// Encoded local Ready transport. Scene/MFP/later carry are separate outputs.
// requires: qcm_map_layers
float qcm_map_local_thickness(uint4 words,uint4 r87,float4 sampled){
    float thickness=0.003921568859368563;
    if(qcm_map_layer_bit(words.x,14u)){float scale=f16tof32((r87.z<<4u)&32752u);thickness=max(sampled.a*scale,0.003921568859368563);}return thickness;
}
float3 qcm_map_ready_power(uint4 r87,float3 thin_sample,float selected_thickness){
    float3 tint=float3(qcm_map_layer_byte(r87.x,0u),qcm_map_layer_byte(r87.x,1u),qcm_map_layer_byte(r87.x,2u));
    float exponent=f16tof32((r87.z>>7u)&32752u);
    // Thickness*exponent precedes log2 lanes. The shared model retains its
    // finite zero endpoint without an invented logarithm floor.
    return surface_lit_ready_backlight_pow((tint*tint)*thin_sample,selected_thickness*exponent);
}
float3 qcm_map_ready_backlight(uint4 words,uint4 r87,float3 thin_sample,float4 side_sample){return qcm_map_ready_power(r87,thin_sample,qcm_map_local_thickness(words,r87,side_sample));}
float3 qcm_map_prefix_selected_ready(uint4 words,uint4 r87,uint4 prefix,float4 ready_sample,float4 transport_sample){
    if(!qcm_map_layer_bit(words.x,13u))return float3(0,0,0);float thickness=1.0;
    if(qcm_map_layer_bit(prefix.y,22u))thickness=qcm_map_local_thickness(words,r87,transport_sample);return qcm_map_ready_power(r87,ready_sample.rgb,thickness);
}
float3 qcm_map_ready_fold(float3 previous,float3 current,uint flags,float weight){
    float w=qcm_map_layer_bit(flags,13u)?weight:0.0;uint mode=(flags>>2u)&3u;
    if(mode==0u)return (current-previous)*w+previous;
    if(mode==1u||mode==2u)return (current*previous-previous)*w+previous;return previous;
}
// Pure material diffusion/transport consumes current operands, never IDs.
float3 qcm_map_material_diffuse(qcm_map_layer local){precise float metal=saturate(local.s+-0.10000000149011612)*1.1111111640930176;return saturate(saturate(1.0-metal)*local.rgb);}
float3 qcm_map_local_mfp(uint4 words,uint4 r86,float4 sampled){
    float3 colour=qcm_map_layer_bit(words.x,24u)?sampled.rgb:float3(sampled.g,sampled.g,sampled.g);
    float scale=float((r86.z>>16u)&255u)*0.007843137718737125;return colour*scale;
}
float3 qcm_map_post_aggregate_mfp(float3 diffuse,uint4 prefix,float3 source){
    float3 mfp=source;if(qcm_map_layer_bit(prefix.x,17u)){
        float peak=max(diffuse.r,max(diffuse.g,diffuse.b)),reciprocal=0.0;
        if(peak>0.0)reciprocal=asfloat(2129859010-asint(peak));mfp=(diffuse*mfp)*reciprocal;
    }return mfp;
}
float3 qcm_map_material_mfp(float3 diffuse,uint4 words,uint4 r86,uint4 prefix,float4 sampled,bool enabled){
    float3 mfp=0.0;if(enabled)mfp=qcm_map_local_mfp(words,r86,sampled);return qcm_map_post_aggregate_mfp(diffuse,prefix,mfp);
}
float3 qcm_map_direct_burley_thickness(float3 diffuse,float3 mfp,float thickness){
    precise float3 offset=diffuse+float3(-0.33000001311302185,-0.33000001311302185,-0.33000001311302185),squared=offset*offset,fourth=squared*squared;
    float3 q=(fourth*100.0+float3(3.5,3.5,3.5))/max(mfp,float3(0.00006103515625,0.00006103515625,0.00006103515625));
    float first_scale=thickness*-1.4426950216293335,second_scale=thickness*-0.48089835047721863;return exp2(q*second_scale)*0.75+exp2(q*first_scale)*0.25;
}
float3 qcm_map_direct_burley(float3 diffuse,float3 mfp,uint4 words,uint4 r87,float4 sampled){
    float thickness=0.003921568859368563;if(qcm_map_layer_bit(words.x,14u)){float scale=f16tof32((r87.z<<4u)&32752u);thickness=max(sampled.a*scale,0.003921568859368563);}return qcm_map_direct_burley_thickness(diffuse,mfp,thickness);
}

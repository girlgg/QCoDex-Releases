// Shared finite NoNoise preview. Source UV and external fade are independent.
// requires: qcm_map_layers
float qcm_map_smooth_coverage(float red,float width){float q=saturate((width-0.0625+0.125*red)/(2.0*width));return saturate((q*q)*(3.0-2.0*q));}
float2 qcm_map_post_vertex_uv(float2 vertex_uv,uint4 words,uint4 r86,uint4 r89,float atlas_phase){
    precise float2 centered=(vertex_uv-0.5)*qcm_map_half2(r89.w)+0.5;
    float2 uv=qcm_map_layer_atlas_uv(centered,r86,atlas_phase);return qcm_map_layer_bit(words.y,30u)?saturate(uv):uv;
}
// Selectors6/7 are rejected by the provider. The replicated scalar's fade is
// an authored operand; it does not recover the missing live producer.
float qcm_map_replicated_coverage_scalar(float4 colour,uint4 words,uint4 prefix,float preview_fade){
    if(((words.x>>4u)&7u)==5u)return 1.0;float value=colour.x;
    if(qcm_map_layer_bit(prefix.x,21u)||qcm_map_layer_bit(prefix.x,22u))value*=preview_fade;return value;
}

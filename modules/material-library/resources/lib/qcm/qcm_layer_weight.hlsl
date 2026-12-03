// Pure initial-weight graph. The packet selects the producer; draw_value stays
// an explicit preview input until the native scene service supplies it.
float qcm_layer_weight_initial(float4 colour,uint flags,uint k,float gate,float mask,
    float draw_value,uint operation,uint scope) {
    bool scene=(flags&(1u<<28u))!=0u&&(scope==2u||(scope==1u&&k!=0u)||(scope==0u&&k==0u));
    precise float weight=draw_value;
    if(!scene||operation!=1u){uint lane=(flags>>4u)&7u;if(lane==4u)lane=k;float component=1.0;
        switch(lane){case 0u:component=colour.r;break;case 1u:component=colour.g;break;case 2u:component=colour.b;break;case 3u:component=colour.a;break;default:break;}
        weight=component*gate;if(scene)weight*=draw_value;
    }
    if((flags&(1u<<10u))!=0u){float factor=(flags&(1u<<23u))!=0u?(mask>0.501960813999176?1.0:0.0):mask;weight*=factor;}
    return weight;
}
// Native signed-bit power fit and reciprocal height fold. No captured tuple
// identifies a shader; shape_word is supplied by the current packet.
float qcm_map_layer_bits_pow(float x,float exponent) {
    precise float shifted=float(asint(x))-1065292416.0;
    precise float product=shifted*exponent;
    precise float value=product+1065292416.0;return asfloat(int(value));
}
float qcm_map_layer_height_weight(float height,float initial,uint shape_word) {
    float scale=f16tof32((shape_word<<4u)&32752u),exponent=f16tof32((shape_word>>7u)&32752u);
    float complement=max(1.0-initial,0.00000011899999918796311);
    precise float low_product=qcm_map_layer_bits_pow(initial,exponent)*scale;
    precise float high_product=qcm_map_layer_bits_pow(complement,exponent)*scale;
    float low=saturate(complement-low_product),high=saturate(complement+high_product);
    float reciprocal=asfloat(2129859010-asint(high-low));return saturate((height-low)*reciprocal);
}
float qcm_layer_weight_with_height(float4 colour,uint4 words,uint shape_word,uint k,float gate,
    float mask,float height,float draw_value,uint operation,uint scope) {
    uint flags=words.x;precise float weight=qcm_layer_weight_initial(colour,flags&~(1u<<10u),k,gate,1.0,draw_value,operation,scope);
    if((flags&(1u<<11u))!=0u){if((words.y&(1u<<16u))!=0u)weight*=height;else weight=qcm_map_layer_height_weight(height,weight,shape_word);}
    if((flags&(1u<<10u))!=0u){float factor=(flags&(1u<<23u))!=0u?(mask>0.501960813999176?1.0:0.0):mask;weight*=factor;}
    return weight;
}

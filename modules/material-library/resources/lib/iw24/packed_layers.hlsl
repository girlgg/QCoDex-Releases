// Shared FF24 layer formulas consumed by four authored mother materials.
float2 packed_half2(uint value){return f16tof32(uint2(value&65535u,value>>16u));}
float3 packed_diamond_normal(float4 packed,float strength){float2 ga=strength*(packed.ga*2.0-1.0),xy=float2((ga.x+ga.y)*0.5,(ga.x-ga.y)*0.5);return normalize(float3(xy,1.0-abs(xy.x)-abs(xy.y)));}
float3 packed_absorption(float3 sampled,float3 tint,float factor){float3 x=sampled*tint;return select(x>0.0,-log(max(x,1e-30))*factor,float3(127,127,127));}
float2 packed_base_uv(float2 uv,uint4 words){
    float angle=packed_half2((words.z>>22u)<<5u).x;float2 scale=float2(packed_half2((words.z<<4u)&32752u).x,packed_half2((words.z>>7u)&32752u).x),scaled=uv*scale;
    return float2(cos(angle)*scaled.x-sin(angle)*scaled.y,sin(angle)*scaled.x+cos(angle)*scaled.y)+packed_half2(words.w);
}
float2 packed_layer_uv(float2 uv,uint4 words,uint4 control,float4 sequence){
    float angle=packed_half2((words.z>>22u)<<5u).x+frac(packed_half2(control.y).y*params.surface_time)*6.2831854820251465;
    float2 scale=float2(packed_half2((words.z<<4u)&32752u).x,packed_half2((words.z>>7u)&32752u).x);
    float2 centered=(uv-0.5)*packed_half2(control.w)+0.5,scaled=centered*scale;
    float2 rotated=float2(cos(angle)*scaled.x-sin(angle)*scaled.y,sin(angle)*scaled.x+cos(angle)*scaled.y);
    float2 final_uv=rotated+packed_half2(words.w)+frac(packed_half2(control.z)*params.surface_time);
    if(sequence.z>1.0||sequence.w>1.0){
        uint frame_index=uint(floor(frac(sequence.y*params.surface_time)*sequence.z*sequence.w));
        // Keep the original independent sequence divisors.
        float2 tile=float2(float(frame_index%uint(sequence.z)),float(frame_index/uint(sequence.w)));
        return (frac(final_uv)+tile)/sequence.zw;
    }return final_uv;
}
struct packed_LayerFields {float3 albedo;float reflectance;float smoothness;float2 normal_xy;float3 emission;float3 absorption;float thickness;};
packed_LayerFields packed_layer_blend(packed_LayerFields base,float4 color,float4 packed,float3 tint,float3 emission,float3 absorption,float thickness,float4 coefficients,float normal_strength,uint4 words,float opacity,float input_weight,bool transmission){
    packed_LayerFields result=base;
    float opacity_weight=(words.x&1048576u)!=0u?(opacity>0.501960813999176?1.0:0.0):opacity;
    float raw_weight=input_weight*((words.x&128u)!=0u?opacity_weight:1.0);
    if((words.x|words.y)==0u||raw_weight<0.003921568859368563)return result;
    float3 layer_color=color.rgb*tint;float layer_reflectance=color.a*coefficients.x+coefficients.y,layer_smoothness=packed.r*coefficients.z+coefficients.w;
    float2 layer_xy=packed_diamond_normal(packed,normal_strength).xy;
    if((words.x&262144u)!=0u){float off_diagonal=128.0*0.007843137718737125-1.0;layer_xy=float2(dot(layer_xy,float2(1,off_diagonal)),dot(layer_xy,float2(off_diagonal,1)));}
    float color_weight=(words.x&16u)!=0u?raw_weight:0.0;
    switch(words.x&3u){
    case 0u:result.emission=lerp(base.emission,emission,(words.x&64u)!=0u?raw_weight:0.0);result.albedo=lerp(base.albedo,layer_color,color_weight);result.reflectance=lerp(base.reflectance,layer_reflectance,color_weight);break;
    case 1u:result.albedo=base.albedo*lerp(float3(1,1,1),layer_color,color_weight);break;
    case 2u:{float3 c=2.0*lerp(float3(0.5,0.5,0.5),sqrt(max(layer_color,0.0)),color_weight);result.albedo=base.albedo*(c+(1.0-c)*base.albedo);break;}
    default:break;
    }
    float normal_weight=(words.x&4194336u)==4194336u?raw_weight:0.0,smoothness_weight=(words.x&16777248u)==16777248u?raw_weight:0.0;
    float absorption_weight=(words.x&1024u)!=0u?raw_weight:0.0,thickness_weight=(words.x&2048u)!=0u?raw_weight:0.0;
    switch(words.x&12u){
    case 0u:
        if(transmission){result.absorption=lerp(base.absorption,absorption,absorption_weight);result.thickness=lerp(base.thickness,thickness,thickness_weight);}
        result.normal_xy=lerp(base.normal_xy,layer_xy,normal_weight);result.smoothness=lerp(base.smoothness,layer_smoothness,smoothness_weight);break;
    case 4u:{
        if(transmission){result.absorption=base.absorption+absorption*absorption_weight;result.thickness=base.thickness+thickness*thickness_weight;}
        result.normal_xy=base.normal_xy+layer_xy*normal_weight;float a=base.smoothness,b=layer_smoothness,sum=a+b,squares=a*a+b*b;
        float combined=saturate((-0.5378680229187012+sum*1.2011669874191284-squares*0.6588339805603027-a*b*0.2197120040655136)/(1.0-sum*0.10325700044631958+squares*0.2540990114212036-a*b*0.9708290100097656));
        result.smoothness=lerp(a,combined,smoothness_weight);break;
    }
    case 8u:
        if(transmission){result.absorption=base.absorption+absorption*absorption_weight;result.thickness=base.thickness+thickness*thickness_weight;}
        result.normal_xy=base.normal_xy+layer_xy*normal_weight;result.smoothness=lerp(base.smoothness,layer_smoothness,smoothness_weight);break;
    default:break;
    }return result;
}

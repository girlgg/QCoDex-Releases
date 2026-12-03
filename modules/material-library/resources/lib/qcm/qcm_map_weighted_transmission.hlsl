// Weighted local Ready and retained base coverage. Native BRDF tables, scene
// overlay and auxiliary MRT remain unobserved by this NoScreen projection.
// requires: qcm_map_transport
struct qcm_map_weighted_surface {qcm_map_layer local;float3 ready;SurfaceLitSide side;float base_weight;};
qcm_map_weighted_surface qcm_map_weighted_make(qcm_map_layer local,float3 ready,SurfaceLitSide side,float base_weight){qcm_map_weighted_surface value={local,ready,side,base_weight};return value;}
SurfaceLitSide qcm_map_retro_surface(uint4 words,uint4 r86,float4 sampled){
    float retro=0.0;if(qcm_map_layer_bit(words.x,18u)){float blue=qcm_map_layer_bit(words.x,24u)?1.0:sampled.b;retro=blue*f16tof32((r86.w>>22u)<<5u);}
    SurfaceLitSide side=(SurfaceLitSide)0;side.retro_gain=retro;side.angular_diffuse_enabled=true;return side;
}
qcm_map_weighted_surface qcm_map_weighted_surface_fold(qcm_map_weighted_surface previous,qcm_map_weighted_surface current,uint4 words,float weight){
    SurfaceLitSide side=qcm_map_layer_side_blend(previous.side,current.side,words,weight,0u),result_side=(SurfaceLitSide)0;
    result_side.retro_gain=side.retro_gain;result_side.angular_diffuse_enabled=true;
    return qcm_map_weighted_make(qcm_map_layer_blend(previous.local,current.local,words.x,weight),qcm_map_ready_fold(previous.ready,current.ready,words.x,weight),result_side,previous.base_weight);
}
SurfaceLitAttributes qcm_map_weighted_surface_attributes(Surface s,qcm_map_weighted_surface value,uint4 prefix){
    // This output alone reconstructs the positive unit hemisphere.
    float z=sqrt(max(1.0-dot(value.local.xy,value.local.xy),0.0));
    SurfaceLitAttributes result=(SurfaceLitAttributes)0;result.albedo=value.local.rgb;result.reflectance=value.local.s;result.smoothness=value.local.g;result.normal=qcm_map_layer_world_normal(s,value.local.xy,z,1u,prefix);result.material_valid=true;
    result.occlusion=value.local.o;result.emissive=value.local.e;result.opacity=1.0;result.coverage=1.0;result.side=value.side;return result;
}
float qcm_map_weighted_transmission_alpha(Surface s,SurfaceLitAttributes attributes,qcm_map_weighted_surface value,uint4 prefix){
    float3 ready=value.ready;if(qcm_map_layer_bit(prefix.y,22u))ready=surface_lit_ready_backlight_pow(ready,1.0/max(saturate(dot(attributes.normal,s.view_dir)),0.001));
    // Original global BRDF LUT remains an independent frame producer. Keep
    // the declared analytic preview energy; do not identify it with T71.
    float3 f0=surface_lit_f0(attributes);float energy=1.0-max(f0.x,max(f0.y,f0.z));
    precise float3 first=(ready*energy-1.0)*value.base_weight+1.0,second=(first-1.0)*value.base_weight+1.0;
    return 1.0-dot(second,float3(0.3333333432674408,0.3333333432674408,0.3333333432674408));
}
bool qcm_map_weighted_finite(float value){return value==value&&abs(value)<=3.4028234663852886e38;}
bool qcm_map_weighted_finite3(float3 value){return qcm_map_weighted_finite(value.x)&&qcm_map_weighted_finite(value.y)&&qcm_map_weighted_finite(value.z);}

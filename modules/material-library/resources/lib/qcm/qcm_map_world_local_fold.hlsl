// Current packet operands and pure local operations. No captured layout,
// instance tuple, shader identity or scene producer is reconstructed here.
// requires: qcm_map_layers, qcm_map_coverage
struct qcm_map_world_packet {uint4 words;uint4 r86;uint4 r87;uint4 r88;uint4 r89;uint4 r90;uint4 r93;float4 uv;};
qcm_map_world_packet qcm_map_world_packet_make(uint4 words,uint4 r86,uint4 r87,uint4 r88,uint4 r89,uint4 r90,uint4 r93,float4 uv){qcm_map_world_packet p={words,r86,r87,r88,r89,r90,r93,uv};return p;}
float qcm_map_world_weight(float4 color,uint flags,uint ordinal,bool4 available,float gate){
    uint selector=(flags>>4u)&7u,lane=selector==4u?ordinal:selector;float value=1.0;
    switch(lane){case 0u:if(available.x)value=color.x;break;case 1u:if(available.y)value=color.y;break;case 2u:if(available.z)value=color.z;break;case 3u:if(available.w)value=color.w;break;default:break;}
    return value*gate;
}
bool qcm_map_world_emission_consumed(uint layer,uint flags){return qcm_map_layer_bit(flags,9u)&&(layer==0u||(flags&3u)<=1u);}
float4 qcm_map_world_sample_emission(uint layer,float2 uv){switch(layer){case 0u:return sample_l0_emissive(uv);case 1u:return sample_l1_emissive(uv);case 2u:return sample_l2_emissive(uv);case 3u:return sample_l3_emissive(uv);default:return float4(0,0,0,0);}}
float4 qcm_map_world_sample_color(uint layer,float2 uv){switch(layer){case 0u:return sample_l0_color(uv);case 1u:return sample_l1_color(uv);case 2u:return sample_l2_color(uv);case 3u:return sample_l3_color(uv);default:return float4(1,1,1,1);}}
float4 qcm_map_world_sample_normal(uint layer,float2 uv){switch(layer){case 0u:return sample_l0_normal(uv);case 1u:return sample_l1_normal(uv);case 2u:return sample_l2_normal(uv);case 3u:return sample_l3_normal(uv);default:return float4(0,0.5,1,0.5);}}
float4 qcm_map_world_sample_tint_mask(uint layer,float2 uv){switch(layer){case 0u:return sample_l0_tint_mask(uv);case 1u:return sample_l1_tint_mask(uv);case 2u:return sample_l2_tint_mask(uv);case 3u:return sample_l3_tint_mask(uv);default:return float4(1,1,1,1);}}
float4 qcm_map_world_sample_gate(uint layer,float2 uv){switch(layer){case 1u:return sample_l1_gate(uv);case 2u:return sample_l2_gate(uv);case 3u:return sample_l3_gate(uv);default:return float4(1,1,1,1);}}
float4 qcm_map_world_sample_mask(uint layer,float2 uv){switch(layer){case 1u:return sample_l1_mask(uv);case 2u:return sample_l2_mask(uv);case 3u:return sample_l3_mask(uv);default:return float4(1,1,1,1);}}
float4 qcm_map_world_sample_height(uint layer,float2 uv){switch(layer){case 1u:return sample_l1_height(uv);case 2u:return sample_l2_height(uv);case 3u:return sample_l3_height(uv);default:return float4(1,1,1,1);}}
float4 qcm_map_world_sample_side(uint layer,float2 uv){switch(layer){case 0u:return sample_l0_side(uv);case 1u:return sample_l1_side(uv);case 2u:return sample_l2_side(uv);default:return float4(0,0,0,0);}}

SurfaceLitSide qcm_map_world_side_local(float3 rgb,uint4 words,uint4 r86,uint4 r87,uint4 r90,uint4 r93,float4 sampled_side,bool colour_needed,bool fold_needed){
    float3 side_rgb=0.0;float shape=0.0,amount=0.0,gain=0.0,presence=qcm_map_layer_bit(words.y,17u)?1.0:0.0;
    // Presence is execution.word1, independent of amount/gain. Preserve latent
    // 14-only RGB when later17 additive auxiliary blends can consume it.
    if((words.x&0x74000u)!=0u){
        float red=qcm_map_layer_bit(words.x,24u)?1.0:sampled_side.r,blue=qcm_map_layer_bit(words.x,24u)?1.0:sampled_side.b;
        float luminance=dot(rgb,float3(0.2125999927520752,0.7152000069618225,0.0722000002861023));float3 normalized_rgb=1.0;
        if(luminance>0.00000011899999918796311){float reciprocal=1.0/luminance;normalized_rgb=saturate(reciprocal*rgb);}
        if(colour_needed){float3 colour=qcm_map_layer_packed3(r93.y);side_rgb=colour+(normalized_rgb-colour)*qcm_map_layer_byte(r87.x,3u);}
        if(fold_needed&&qcm_map_layer_bit(words.x,17u)){amount=qcm_map_layer_byte(r86.z,3u)*red;shape=f16tof32(r90.w&65535u);}
        if(fold_needed&&qcm_map_layer_bit(words.x,18u))gain=blue*f16tof32((r86.w>>22u)<<5u);
    }SurfaceLitSide result={side_rgb,shape,amount,presence,gain,false};return result;
}
SurfaceLitAttributes qcm_map_world_local_fold(Surface s,qcm_map_world_packet packets[4],bool4 available,bool auxiliary,uint facing,bool numeric_side,bool weight_scale_reference,float weight_scale,bool static_uv,bool continuous_weight=false,bool angular_basis=false){
    qcm_map_layer accumulator=(qcm_map_layer)0;SurfaceLitSide side=surface_lit_side_defaults();bool amount_possible=false;
    if(numeric_side)for(uint layer=0u;layer<params.layer_count;++layer){
        uint4 words=packets[layer].words;bool layer_enabled=auxiliary?qcm_map_auxiliary_colour(words):qcm_map_nonzero_control_words(words);
        amount_possible=amount_possible||(layer_enabled&&(layer==0u||((words.x>>2u)&3u)!=3u)&&qcm_map_layer_bit(words.x,17u));
    }
    for(uint layer=0u;layer<params.layer_count;++layer){
        qcm_map_world_packet p=packets[layer];bool layer_enabled=auxiliary?qcm_map_auxiliary_colour(p.words):qcm_map_nonzero_control_words(p.words);
        if(!layer_enabled)continue;float2 uv=s.uv_layers[layer]*p.uv.xy+p.uv.zw;
        if(static_uv)uv=qcm_map_layer_static_uv(s.uv_layers[layer],p.uv,p.words);
        float weight=1.0;
        if(layer!=0u){
            float initial=qcm_map_world_weight(s.color,p.words.x,layer,available,qcm_map_world_sample_gate(layer,float2(0,0)).r);
            if(weight_scale_reference&&qcm_map_layer_bit(p.words.x,28u))initial*=weight_scale;
            float height=1.0,mask=1.0;
            if(qcm_map_layer_bit(p.words.x,11u))height=qcm_map_world_sample_height(layer,uv).r;
            if(qcm_map_layer_bit(p.words.x,10u))mask=qcm_map_world_sample_mask(layer,uv).r;
            weight=qcm_map_layer_weight_fold(initial,p.words.x,mask,height,p.r86.w);
        }
        float4 colour=1.0,normal=float4(0,0.5,1,0.5),tint=1.0,emission=0.0;
        if(qcm_map_layer_bit(p.words.x,7u))colour=qcm_map_world_sample_color(layer,uv);
        if(qcm_map_layer_bit(p.words.x,8u))normal=qcm_map_world_sample_normal(layer,uv);
        if(qcm_map_layer_bit(p.words.x,12u))tint=qcm_map_world_sample_tint_mask(layer,uv);
        if(qcm_map_world_emission_consumed(layer,p.words.x))emission=qcm_map_world_sample_emission(layer,uv);
        qcm_map_layer current=qcm_map_layer_local(p.words,p.r86,p.r87,p.r88,p.r89,colour,normal,tint,emission);
        if(layer!=0u&&qcm_map_layer_bit(p.words.x,8u)){
            float4 transform=s.normal_transforms[layer-1u];
            if(angular_basis){
                transform=qcm_map_layer_angular_frame(transform.x,s.normal_transform_signs[layer-1u]);
            }
            current=qcm_map_layer_make(current.rgb,current.s,current.g,float2(dot(current.xy,transform.xy),dot(current.xy,transform.zw)),current.o,current.e);
        }
        SurfaceLitSide current_side=surface_lit_side_defaults();
        if(numeric_side){
            bool fold_needed=layer==0u||((p.words.x>>2u)&3u)!=3u;
            bool colour_needed=amount_possible&&(layer==0u?(p.words.x&0x74000u)!=0u:qcm_map_layer_bit(p.words.x,17u)&&fold_needed);
            float4 sampled=0.0;
            if(fold_needed&&(p.words.x&0x60000u)!=0u&&!qcm_map_layer_bit(p.words.x,24u))sampled=qcm_map_world_sample_side(layer,uv);
            current_side=qcm_map_world_side_local(current.rgb,p.words,p.r86,p.r87,p.r90,p.r93,sampled,colour_needed,fold_needed);
        }
        if(layer==0u){accumulator=current;side=current_side;}
        else if(continuous_weight||weight>=0.003921568859368563){accumulator=qcm_map_layer_blend(accumulator,current,p.words.x,weight);if(numeric_side)side=qcm_map_layer_side_blend(side,current_side,p.words,weight,0u);}
    }
    SurfaceLitAttributes result = qcm_map_layer_surface_output(s, accumulator, params.prefix_words, facing, float3(0, 0, 0), side);
    if (result.material_valid) {
        engine_map_decal_surface(s, result.albedo, result.normal, result.reflectance, result.smoothness, result.occlusion);
    }
    return result;
}
uint qcm_map_world_local_coverage(Surface s,bool selected_argb,bool static_uv){
    uint kind=params.coverage_kind;if(kind==0u)return 0xffffffffu;
    float2 uv=s.uv_layers[0]*params.l0_uv.xy+params.l0_uv.zw;if(static_uv)uv=qcm_map_layer_static_uv(s.uv_layers[0],params.l0_uv,params.l0_words);
    float2 dx=ddx_fine(uv)*params.coverage_derivative_scale,dy=ddy_fine(uv)*params.coverage_derivative_scale,kdx=dx*params.coverage_width,kdy=dy*params.coverage_width;
    // This specific source has no zero-width floor.
    float width=sqrt(max(dot(kdx,kdx),dot(kdy,kdy)));uint selector=(params.l0_words.x>>4u)&7u;float scalar=1.0;
    if(selected_argb){switch(selector){case 0u:case 4u:scalar=s.color.a;break;case 1u:scalar=s.color.r;break;case 2u:scalar=s.color.g;break;case 3u:scalar=s.color.b;break;default:break;}}
    else if(kind>=2u&&selector!=5u)scalar=s.color.x;
    uint count=max(frame.light_count.z,1u),mask=0u;
    for(uint i=0u;i<min(count,4u);++i){float2 offset=engine_sample_offset(count,i);float red=sample_l0_coverage_mask(uv+offset.x*dx+offset.y*dy).r,value=red;
        if(!selected_argb&&kind==3u)value=qcm_map_smooth_coverage(red,width);
        if(value*scalar>0.5019608139991751)mask|=1u<<i;
    }return mask;
}

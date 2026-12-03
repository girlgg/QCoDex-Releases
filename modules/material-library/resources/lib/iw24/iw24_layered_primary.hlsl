// requires: iw24_packed_decode, iw24_packed_native_types, mat_core
// Each own profile qualifies its layer producers and modes; time/instance inputs remain provider-owned.
struct iw24_LayerPrimaryFields {
    float3 colour;
    float reflectance;
    float smoothness;
    float2 normal_xy;
    float occlusion;
    float angular_gain;
};
/** @brief 从原 C8.y 半字位域解码局部 RGB 发光；原图及运行期分支资格由调用方核验。 */
float3 iw24_layer_intrinsic_emission(float3 sample_value,uint4 words){
    uint packed=words.y;
    float3 coefficients=f16tof32(uint3((packed<<4u)&32752u,(packed>>7u)&32752u,(packed>>22u)<<5u));
    precise float3 intrinsic=sample_value*coefficients;
    return intrinsic;
}
float2 iw24_static_layer_uv(float2 uv,uint4 words,uint4 control){
    // The original zero velocities/1x1 sequence are checked before publication.
    // Keep the centred transform even when its source scale is half2(1,1).
    precise float2 centred=uv-0.5;
    centred=centred*iw24_half2(control.w);
    centred=centred+0.5;
    float angle=f16tof32((words.z>>22u)<<5u);
    float2 scale=f16tof32(uint2((words.z<<4u)&32752u,(words.z>>7u)&32752u));
    precise float2 scaled=centred*scale;
    float sine=sin(angle),cosine=cos(angle);
    precise float x=cosine*scaled.x;
    x=mad(-sine,scaled.y,x);
    precise float y=sine*scaled.x;
    y=mad(cosine,scaled.y,y);
    return float2(x,y)+iw24_half2(words.w);
}
float iw24_layer_angular_gain(uint4 words,uint4 coefficients,float4 mask){
    if((words.x&16384u)==0u)return 0.0;
    precise float value=mask.r*asfloat(0x3b808081u);
    if((words.x&2097152u)!=0u)value=asfloat(0x3b808081u);
    return value*float(coefficients.z>>24u);
}
/** @brief 使用已核原图遮罩保留 byte-square 染色与既有主局部解码；不读取原生 packet。 */
iw24_LayerPrimaryFields iw24_unpack_layer_primary_tint_mask(float4 colour,float4 normal,uint4 words,
    uint4 coefficients,uint4 tint,float4 angular_mask,float tint_mask){
    iw24_LayerPrimaryFields result;
    precise float3 tint_value=float3(tint.x&255u,(tint.x>>8u)&255u,(tint.x>>16u)&255u);
    tint_value=tint_value*asfloat(0x3b808081u);
    tint_value=tint_value*tint_value;
    // 原 mask 由各自已核调用方提供；旧入口仍显式选择 literal1。
    precise float3 tint_delta=tint_value-1.0;
    precise float3 tint_factor=tint_mask*tint_delta;
    tint_factor=tint_factor+1.0;
    result.colour=tint_factor*colour.rgb;
    precise float reflectance=colour.a*float(coefficients.x&255u);
    reflectance=reflectance+float((coefficients.x>>8u)&255u);
    result.reflectance=reflectance*asfloat(0x3b808080u);
    precise float smoothness=normal.r*float(coefficients.y&255u);
    smoothness=smoothness+float((coefficients.y>>8u)&255u);
    result.smoothness=smoothness*asfloat(0x3b808080u);
    result.normal_xy=iw24_native_diamond_normal(normal,coefficients.y).xy;
    result.occlusion=normal.b;
    result.angular_gain=iw24_layer_angular_gain(words,coefficients,angular_mask);
    return result;
}
/** @brief 保留旧调用方已核 literal-one 染色支，数值体与次序由同一纯核承担。 */
iw24_LayerPrimaryFields iw24_unpack_layer_primary(float4 colour,float4 normal,uint4 words,
    uint4 coefficients,uint4 tint,float4 angular_mask){
    return iw24_unpack_layer_primary_tint_mask(colour,normal,words,coefficients,tint,angular_mask,1.0);
}
/// @brief 保留独立核验的 colour2 开方、权重、双乘基础颜色序列；不夹紧原始层颜色。
float3 iw24_layer_colour_mode2(float3 base,float3 layer,float colour_weight){
    precise float3 value=sqrt(layer);
    value=value-0.5;
    value=value*colour_weight;
    value=value+0.5;
    value=value*2.0;
    precise float3 complement=1.0-value;
    complement=complement*base;
    complement=complement+value;
    return complement*base;
}

/** @brief 按各自已核程序启用位保留无颜色 / 无法线分支的原始常量。
 * @note 与已核原始图像及字节系数解码共用；不制造实例、纹理或运行期默认值。
 */
iw24_LayerPrimaryFields iw24_unpack_optional_layer_primary_tint_mask(float4 colour,float4 normal,uint4 words,
    uint4 coefficients,uint4 tint,float4 angular_mask,float tint_mask){
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary_tint_mask(colour,normal,words,
        coefficients,tint,angular_mask,tint_mask);
    if((words.x&16u)==0u){
        fields.colour=1.0;
        fields.reflectance=asfloat(0x3d11e05fu);
    }
    if((words.x&32u)==0u){
        fields.normal_xy=0.0;
        fields.smoothness=asfloat(0x3eb33333u);
        fields.occlusion=1.0;
    }
    return fields;
}
/** @brief 旧逐层入口保持原 literal-one 染色支及所有关闭分支常量。 */
iw24_LayerPrimaryFields iw24_unpack_optional_layer_primary(float4 colour,float4 normal,uint4 words,
    uint4 coefficients,uint4 tint,float4 angular_mask){
    return iw24_unpack_optional_layer_primary_tint_mask(colour,normal,words,
        coefficients,tint,angular_mask,1.0);
}

/** @brief 保留各自已核 mode0 的原始颜色与反射率插值；其他字段由自身 normal 模式处理。 */
iw24_LayerPrimaryFields iw24_fold_layer_colour0_primary(iw24_LayerPrimaryFields base,
    iw24_LayerPrimaryFields layer,uint4 words,float weight){
    float colour_weight=(words.x&16u)!=0u?weight:0.0;
    precise float3 colour_delta=layer.colour-base.colour;
    precise float3 colour_add=colour_weight*colour_delta;
    base.colour=colour_add+base.colour;
    precise float reflectance_delta=layer.reflectance-base.reflectance;
    precise float reflectance_add=colour_weight*reflectance_delta;
    base.reflectance=reflectance_add+base.reflectance;
    return base;
}

/** @brief 逐字保留已核 normal0 的独立法线、AO、光泽与角度插值；不重复颜色或反射率混合。 */
iw24_LayerPrimaryFields iw24_fold_layer_normal0_primary(iw24_LayerPrimaryFields base,
    iw24_LayerPrimaryFields layer,uint4 words,float weight){
    float normal_weight=(words.x&4194336u)==4194336u?weight:0.0;
    float occlusion_weight=(words.x&8388640u)==8388640u?weight:0.0;
    float smoothness_weight=(words.x&16777248u)==16777248u?weight:0.0;
    float angular_weight=(words.x&16384u)!=0u?weight:0.0;
    precise float2 normal_delta=layer.normal_xy-base.normal_xy;
    precise float2 normal_add=normal_weight*normal_delta;
    base.normal_xy=normal_add+base.normal_xy;
    precise float occlusion_delta=layer.occlusion-base.occlusion;
    precise float occlusion_add=occlusion_weight*occlusion_delta;
    base.occlusion=occlusion_add+base.occlusion;
    precise float smoothness_delta=layer.smoothness-base.smoothness;
    precise float smoothness_add=smoothness_weight*smoothness_delta;
    base.smoothness=smoothness_add+base.smoothness;
    precise float angular_delta=layer.angular_gain-base.angular_gain;
    precise float angular_add=angular_weight*angular_delta;
    base.angular_gain=angular_add+base.angular_gain;
    return base;
}

iw24_LayerPrimaryFields iw24_fold_layer_primary(iw24_LayerPrimaryFields base,
    iw24_LayerPrimaryFields layer,uint4 words,float weight){
    // Each original producer has a separate enable bit, including AO vs normal.
    base=iw24_fold_layer_colour0_primary(base,layer,words,weight);
    return iw24_fold_layer_normal0_primary(base,layer,words,weight);
}


/** @brief 保留各自核验的 normal4 独立权重、相加法线、最小 AO 与有理光泽。
 * @note 各程序独立核对模式与原字；颜色、发光与附加响应由其实际消费者分别处理。
 */
iw24_LayerPrimaryFields iw24_fold_layer_normal4_primary(iw24_LayerPrimaryFields base,
    iw24_LayerPrimaryFields layer,uint4 words,float weight){
    float normal_weight=(words.x&4194336u)==4194336u?weight:0.0;
    float occlusion_weight=(words.x&8388640u)==8388640u?weight:0.0;
    float smoothness_weight=(words.x&16777248u)==16777248u?weight:0.0;
    float angular_weight=(words.x&16384u)!=0u?weight:0.0;
    precise float2 normal_add=normal_weight*layer.normal_xy;
    base.normal_xy=normal_add+base.normal_xy;
    precise float occlusion=min(base.occlusion,layer.occlusion);
    occlusion=occlusion-base.occlusion;
    occlusion=occlusion*occlusion_weight;
    base.occlusion=occlusion+base.occlusion;
    precise float sum=layer.smoothness+base.smoothness;
    precise float first=sum*asfloat(0x3f99bfd7u);
    precise float base_squared=base.smoothness*base.smoothness;
    precise float layer_squared=layer.smoothness*layer.smoothness;
    precise float squares=layer_squared+base_squared;
    precise float second=squares*asfloat(0x3f28a958u);
    precise float cross=base.smoothness*asfloat(0xbe60fc2fu);
    cross=cross*layer.smoothness;
    precise float numerator=cross+asfloat(0xbf09b1b8u);
    numerator=numerator+first;
    numerator=numerator-second;
    precise float third=sum*asfloat(0x3dd37868u);
    precise float fourth=squares*asfloat(0x3e821944u);
    precise float other_cross=base.smoothness*asfloat(0xbf788840u);
    other_cross=other_cross*layer.smoothness;
    precise float denominator=other_cross+1.0;
    denominator=denominator-third;
    denominator=denominator+fourth;
    precise float smoothness=numerator/denominator;
    smoothness=isnan(smoothness)?0.0:saturate(smoothness);
    smoothness=smoothness-base.smoothness;
    smoothness=smoothness*smoothness_weight;
    base.smoothness=smoothness+base.smoothness;
    precise float angular_add=angular_weight*layer.angular_gain;
    base.angular_gain=angular_add+base.angular_gain;
    return base;
}

/** @brief 合并已分别核验的 colour2 与 normal4；颜色位、反射率与发光仍按原消费者分离。 */
iw24_LayerPrimaryFields iw24_fold_layer_colour2_normal4_primary(iw24_LayerPrimaryFields base,
    iw24_LayerPrimaryFields layer,uint4 words,float weight){
    float colour_weight=(words.x&16u)!=0u?weight:0.0;
    base.colour=iw24_layer_colour_mode2(base.colour,layer.colour,colour_weight);
    return iw24_fold_layer_normal4_primary(base,layer,words,weight);
}

/** @brief 保留各自核验的原生深度遮罩自身的静态 UV；不套用颜色层的居中 / 扰动 / 时间变换。 */
float2 iw24_distorted_prepass_uv(float2 uv,uint4 words){
    float angle=f16tof32((words.z>>22u)<<5u);
    float2 scale=f16tof32(uint2((words.z<<4u)&32752u,(words.z>>7u)&32752u));
    precise float2 scaled=uv*scale;
    float sine=sin(angle),cosine=cos(angle);
    precise float x=cosine*scaled.x;
    x=mad(-sine,scaled.y,x);
    precise float y=sine*scaled.x;
    y=mad(cosine,scaled.y,y);
    return float2(x,y)+iw24_half2(words.w);
}

/** @brief 保留 PS1c1ce 原始 normal-mode8 的加法、AO 最小值及光滑度插值。
 * @note 资格由提供方独立核对；原始位仍分别控制三个权重，不套用 mode4 的有理光滑度公式。
 */
iw24_LayerPrimaryFields iw24_fold_layer_normal8_primary(iw24_LayerPrimaryFields base,
    iw24_LayerPrimaryFields layer,uint4 words,float weight){
    float normal_weight=(words.x&4194336u)==4194336u?weight:0.0;
    float occlusion_weight=(words.x&8388640u)==8388640u?weight:0.0;
    float smoothness_weight=(words.x&16777248u)==16777248u?weight:0.0;
    precise float2 normal_add=normal_weight*layer.normal_xy;
    base.normal_xy=normal_add+base.normal_xy;
    precise float occlusion=min(base.occlusion,layer.occlusion);
    occlusion=occlusion-base.occlusion;
    occlusion=occlusion*occlusion_weight;
    base.occlusion=occlusion+base.occlusion;
    precise float smoothness=layer.smoothness-base.smoothness;
    smoothness=smoothness_weight*smoothness;
    base.smoothness=smoothness+base.smoothness;
    return base;
}

/** @brief 原 colour-ramp 自身的整数估计与单次修正；不是主灯的 bit-Sqrt。 */
float iw24_layer_remap_sqrt(float value){
    float estimate=asfloat(1597463174-(asint(value)>>1));
    precise float half_value=value*0.5;
    precise float squared=estimate*estimate;
    precise float product=squared*half_value;
    precise float correction=1.5-product;
    precise float scaled=estimate*value;
    return scaled*correction;
}
/** @brief 在已核原图、色板与 half 参数边界还原文件局部颜色和光泽 remap。 */
iw24_LayerPrimaryFields iw24_unpack_layer_remap_primary(float4 colour,float4 normal,uint4 words,
    uint4 coefficients,uint4 tint,uint4 control,float4 angular_mask,float tint_mask){
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary_tint_mask(colour,normal,words,
        coefficients,tint,angular_mask,tint_mask);
    if((words.x&67108864u)!=0u){
        precise float4 first=float4(tint.x&255u,(tint.x>>8u)&255u,(tint.x>>16u)&255u,tint.x>>24u);
        first=first*asfloat(0x3b808081u);
        precise float4 second=float4(tint.y&255u,(tint.y>>8u)&255u,(tint.y>>16u)&255u,tint.y>>24u);
        second=second*asfloat(0x3b808081u);
        float3 gain=f16tof32(uint3(tint.z&65535u,tint.z>>16u,tint.w&65535u));
        float3 root=float3(iw24_layer_remap_sqrt(colour.r),iw24_layer_remap_sqrt(colour.g),
            iw24_layer_remap_sqrt(colour.b));
        precise float3 remapped=root-second.rgb;
        remapped=remapped*gain;
        remapped=remapped+first.rgb;
        remapped=saturate(remapped);
        remapped=remapped*remapped;
        precise float3 delta=remapped-colour.rgb;
        delta=delta*tint_mask;
        fields.colour=delta+colour.rgb;
        precise float reflectance=first.a+fields.reflectance;
        reflectance=reflectance-second.a;
        reflectance=saturate(reflectance);
        reflectance=reflectance-fields.reflectance;
        reflectance=reflectance*tint_mask;
        fields.reflectance=reflectance+fields.reflectance;
    }
    if((words.x&134217728u)!=0u){
        float gain=f16tof32(control.x&65535u);
        float centre=f16tof32(control.x>>16u);
        float offset=f16tof32(control.y&65535u);
        precise float smoothness=fields.smoothness-centre;
        smoothness=smoothness*gain;
        smoothness=smoothness+offset;
        fields.smoothness=saturate(smoothness);
    }
    return fields;
}

/** @brief 已核局部字段在实际参考几何帧中生成唯一表面；不读取任何 programme 纹理或私有记录。
 * @param[in] face_sign 调用方自身已证的真实正反面符号；原单面调用方显式传 literal1。
 * @note 返回具体 packed 表面，不依赖双材质或各向异性模型的 PackedLitAttributes 别名。
 */
iw24_PackedLitAttributes iw24_layer_primary_surface(Surface s,iw24_LayerPrimaryFields fields,float face_sign){
    precise float squared=dot(fields.normal_xy,fields.normal_xy);
    precise float z=1.0-0.6*squared;
    float3 local=normalize(float3(fields.normal_xy,z));
    iw24_PackedLitAttributes a=(iw24_PackedLitAttributes)0;
    a.albedo=fields.colour;a.reflectance=fields.reflectance;a.smoothness=saturate(fields.smoothness);
    a.normal=mat_apply_normal(s,float3(local.xy,local.z*face_sign),1.0);a.opacity=1.0;a.output_opacity=1.0;
    a.native_occlusion=fields.occlusion;a.native_angular_gain=fields.angular_gain;
    return a;
}

// requires: iw24_layered_primary
/** @brief 保留 PS3678 第一层 colour1 / normal8 的独立原生启用位与运算次序。
 * @note 提供方限定本程序模式；基础反射率与发光按原消费分支保持。
 */
iw24_LayerPrimaryFields iw24_fold_3678_colour1_normal8(iw24_LayerPrimaryFields base,
    iw24_LayerPrimaryFields layer,uint4 words,float weight){
    float colour_weight=(words.x&16u)!=0u?weight:0.0;
    precise float3 colour=layer.colour-1.0;
    colour=colour_weight*colour;
    colour=colour+1.0;
    base.colour=colour*base.colour;
    float normal_weight=(words.x&4194336u)==4194336u?weight:0.0;
    float occlusion_weight=(words.x&8388640u)==8388640u?weight:0.0;
    float smoothness_weight=(words.x&16777248u)==16777248u?weight:0.0;
    float angular_weight=(words.x&16384u)!=0u?weight:0.0;
    precise float2 normal=normal_weight*layer.normal_xy;
    base.normal_xy=normal+base.normal_xy;
    precise float occlusion=min(base.occlusion,layer.occlusion);
    occlusion=occlusion-base.occlusion;
    occlusion=occlusion*occlusion_weight;
    base.occlusion=occlusion+base.occlusion;
    precise float smoothness=layer.smoothness-base.smoothness;
    smoothness=smoothness_weight*smoothness;
    base.smoothness=smoothness+base.smoothness;
    precise float angular=angular_weight*layer.angular_gain;
    base.angular_gain=angular+base.angular_gain;
    return base;
}

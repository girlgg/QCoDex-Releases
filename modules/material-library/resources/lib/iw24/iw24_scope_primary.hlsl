// requires: iw24_primary_brdf
/** @brief PS95eb 自身原色、帧增益与独立眼距样本的有序乘法；不供应任何帧默认值。 */
float3 iw24_scope_colour(float3 primary,float3 gain,float3 relief,bool sensor){
    precise float3 composed=primary*gain;
    composed=composed*relief;
    if(sensor){
        float3 luma=float3(asfloat(0x3e59b3d0u),asfloat(0x3f371759u),asfloat(0x3d93dd98u));
        return float3(dot(composed,luma),1.0,dot(relief,luma));
    }
    return composed;
}
/** @brief 保留 PS95eb 原传感选择的两类分支；screen/cutoff 只在原 bit2 分支消费。 */
bool iw24_scope_sensor(uint flags,float screen_red,float cutoff){
    bool active=(flags&3u)!=0u;
    bool screen_enabled=(flags&4u)!=0u;
    if(active&&screen_enabled){
        precise float complement=1.0-screen_red;
        return complement<cutoff;
    }
    return active&&!screen_enabled;
}
/** @brief VS855 原眼距 UV 最后两分量的有序算术；投影由真实原生 producer 提供。
 * @note controls 是原 cb3[258].xyz，eye/projected 分别对应独立实例眼投影与顶点位置投影；不从主 UV 构造它们。
 */
float2 iw24_scope_eye_relief_uv(float2 primary,float3 controls,float2 eye,float2 projected){
    precise float2 centred=primary-0.5;
    centred=centred*controls.z;
    centred=centred+0.5;
    precise float eye_x=controls.x*eye.x;
    precise float eye_y=controls.x*eye.y;
    precise float x=centred.x+eye_x;
    precise float y=centred.y-eye_y;
    precise float projected_x=controls.y*projected.x;
    precise float projected_y=controls.y*projected.y;
    return float2(x-projected_x,y+projected_y);
}
/** @brief PS538 自身普通输出的视角 loss；原 C38 RGB 与 BA 能量不同于 Beer 或厚度插值。 */
float3 iw24_scope_anisotropic_loss(float coverage,float energy,float3 lobe_colour,float frame_weight){
    precise float3 delta=energy*lobe_colour;
    delta=delta-1.0;
    precise float coverage_squared=coverage*coverage;
    precise float3 loss=coverage_squared*delta;
    loss=loss*frame_weight;
    return -0.0-loss;
}

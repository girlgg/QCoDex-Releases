// requires: iw24_layered_primary
/** @brief 消费调用方已按各自原序计算的居中坐标，保留作者缩放、时间滚动与旋转。
 * @param[in] seconds 显式工作台 shader-time 秒值，不代表原生当前时钟或未恢复的 wrap/floor 处理。
 */
float2 iw24_distorted_uv_tail(float2 centred,uint4 words,uint4 control,float seconds){
    precise float2 centred_value=centred*iw24_half2(control.w);
    centred_value=centred_value+0.5;
    precise float milliseconds=seconds*1000.0;
    precise float2 velocity=iw24_half2(control.z)*asfloat(0x3a83126fu);
    precise float2 phase=velocity*milliseconds;
    phase=frac(phase);
    precise float2 offset=phase+iw24_half2(words.w);
    precise float angular_velocity=f16tof32(control.y>>16u)*asfloat(0x3a83126fu);
    precise float angular_phase=angular_velocity*milliseconds;
    angular_phase=frac(angular_phase);
    precise float angle=angular_phase*asfloat(0x40c90fdbu);
    angle=angle+f16tof32((words.z>>22u)<<5u);
    float2 scale=f16tof32(uint2((words.z<<4u)&32752u,(words.z>>7u)&32752u));
    precise float2 scaled=centred_value*scale;
    float sine=sin(angle),cosine=cos(angle);
    precise float x=cosine*scaled.x;
    x=mad(-sine,scaled.y,x);
    precise float y=sine*scaled.x;
    y=mad(cosine,scaled.y,y);
    return offset+float2(x,y);
}

/** @brief 保留基础分支先 disturbance*strength、再减0.5、再加原 UV 的运算次序。 */
float2 iw24_distorted_reference_uv(float2 uv,float2 disturbance,float strength,uint4 words,uint4 control,float seconds){
    precise float2 centred=disturbance*strength;
    centred=centred-0.5;
    centred=centred+uv;
    return iw24_distorted_uv_tail(centred,words,control,seconds);
}
/** @brief 保留各层先原 UV+disturbance*strength、再减0.5 的独立运算次序。 */
float2 iw24_distorted_layer_uv(float2 uv,float2 disturbance,float strength,uint4 words,uint4 control,float seconds){
    precise float2 amount=disturbance*strength;
    precise float2 centred=uv+amount;
    centred=centred-0.5;
    return iw24_distorted_uv_tail(centred,words,control,seconds);
}

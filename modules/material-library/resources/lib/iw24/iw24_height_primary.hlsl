// requires: iw24_layered_primary
/** @brief 保留 PS9f7c 高度曲线的原始除法、NaN 饱和端点与位指数顺序。
 * @note 阈值由实际提供方参考请求供应；width/power 的有限转换域由该独立 profile 核验。
 */
float iw24_height_saturate(float value){
    // DXIL Saturate(NaN)=0; make that selection explicit for the SPIR-V backend.
    return isnan(value)?0.0:saturate(value);
}
float iw24_height_curve(float sampled,float threshold,float width,float power,bool direct_edge,bool triangular){
    precise float half_width=width*0.5;
    float edge=direct_edge?threshold:1.0-threshold;
    precise float distance=0.5-abs(0.5-edge);
    half_width=min(half_width,distance);
    precise float delta=sampled-edge;
    delta=delta+half_width;
    precise float denominator=half_width*2.0;
    precise float ratio=delta/denominator;
    float ramp=iw24_height_saturate(ratio);
    float scale=triangular?4.0:1.0,factor=triangular?1.0:0.0;
    precise float scaled=ramp*scale;
    precise float complement=ramp*factor;
    complement=1.0-complement;
    precise float curved=scaled*complement;
    precise float exponent=float(asint(curved));
    exponent=exponent-1065292416.0;
    exponent=exponent*power;
    exponent=exponent+1065292416.0;
    return iw24_height_saturate(asfloat(int(exponent)));
}

/** @brief 按 PS3ceb 原指令从插值几何法线和当前视线构造高度视角余弦。
 * @note raw_normal 是原始插值载荷，不使用扰动后的材质法线；view 指向当前观察位置。
 */
float iw24_height3ceb_view_cosine(float3 raw_normal,float3 view){
    precise float squared=dot(raw_normal,raw_normal);
    float inverse=asfloat(1597250115-(asint(squared)>>1));
    precise float3 normal=raw_normal*inverse;
    return dot(view,normal);
}

/** @brief 保留 PS3ceb 的视角选择、幂、原权重及末尾倍率的运算次序。 */
float iw24_height3ceb_view_weight(float weight,float cosine,uint4 words,uint4 control){
    if((words.y&64u)==0u)return weight;
    precise float complement=1.0-cosine;
    float selected=(words.y&128u)!=0u?complement:cosine;
    float projected=iw24_height_saturate(selected);
    float power=f16tof32(control.x>>16u);
    precise float exponent=log2(projected);
    exponent=exponent*power;
    float angular=exp2(exponent);
    precise float result=angular*weight;
    result=result*f16tof32(control.y&65535u);
    return iw24_height_saturate(result);
}

/** @brief 保留 PS3ceb 自身的毫秒换算、独立滚动相位和居中旋转次序。
 * @param[in] seconds 显式工作台 shader-time，单位秒；不代表原游戏当前时钟。
 * @note 提供方另行核验 1x1 序列与作者 UV 分支，不补造实例覆盖或第二 UV。
 */
float2 iw24_height3ceb_layer_uv(float2 uv,uint4 words,uint4 control,float seconds){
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
    float sine=sin(angle),cosine=cos(angle);
    precise float2 centered=uv-0.5;
    centered=centered*iw24_half2(control.w);
    centered=centered+0.5;
    float2 scale=f16tof32(uint2((words.z<<4u)&32752u,(words.z>>7u)&32752u));
    precise float2 scaled=centered*scale;
    precise float x=cosine*scaled.x;
    x=mad(-sine,scaled.y,x);
    precise float y=sine*scaled.x;
    y=mad(cosine,scaled.y,y);
    return offset+float2(x,y);
}

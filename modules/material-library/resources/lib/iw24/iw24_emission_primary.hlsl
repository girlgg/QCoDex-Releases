/** @brief 按 PS1c1ce 的独立 resource96 alpha 混合额外发光，不用基础 coverage 代替。
 * @param[in] gain 已由原 resource108 和显式工作台曝光请求解释的增益。
 */
float3 iw24_extra_emission_mix(float3 base,float4 sampled,float curve,uint4 tint,float gain){
    precise float3 colour=float3(tint.x&255u,(tint.x>>8u)&255u,(tint.x>>16u)&255u);
    colour=colour*asfloat(0x3b808081u);
    colour=saturate(colour);
    precise float3 emitted=curve*sampled.rgb;
    precise float3 coefficient=colour*gain;
    emitted=coefficient*emitted;
    precise float3 delta=emitted-base;
    delta=delta*sampled.a;
    return delta+base;
}

/**
 * @brief 按已核人物发光层的独立原生次序计算动态 UV。
 * @param[in] uv 原始作者 UV；不接收已经执行 base UV 变换的坐标。
 * @param[in] seconds 显式工作台 shader-time 秒值；不是观测到的原生帧时钟。
 * @param[in] pan 两轴速度。
 * @param[in] rotation 初始角度和角速度，单位为度及度每秒。
 * @param[in] scale 两轴缩放。
 * @param[in] offset 中心偏移。
 * @param[in] frequency 两轴正弦漂移频率和余弦宽度频率。
 * @param[in] width 余弦宽度的两个原始端点；不补 epsilon 或改写原生除法。
 * @note 对应 c52d 第一活动层；调用方独立核原字、分支、时间及视差是否启用。
 */
float2 iw24_emission_animated_uv(float2 uv,float seconds,float2 pan,float2 rotation,
    float2 scale,float2 offset,float3 frequency,float2 width){
    precise float2 centred=uv-0.5;
    precise float2 translated=centred+offset;
    precise float2 scaled=translated*scale;
    precise float angle=seconds*rotation.y;
    angle=angle+rotation.x;
    angle=angle*asfloat(0x3c8efa35u);
    float sine=sin(angle),cosine=cos(angle);
    float2 rotated=float2(dot(float2(cosine,sine),scaled),dot(float2(-sine,cosine),scaled));
    precise float2 velocity=scale*pan;
    precise float2 panned=rotated+velocity*seconds;
    precise float pulse=cos(seconds*frequency.z)*0.5;
    pulse=0.5-pulse;
    precise float span=width.y-width.x;
    precise float denominator=pulse*span;
    denominator=denominator+width.x;
    precise float2 divided=panned/denominator;
    precise float2 drift=sin(seconds*frequency.xy)*0.5;
    drift=drift+0.5;
    float2 enabled=float2(frequency.x<asfloat(0x38d1b717u)?0.0:1.0,
        frequency.y<asfloat(0x38d1b717u)?0.0:1.0);
    precise float2 drift_scale=scale*enabled;
    precise float2 shift=drift_scale*drift;
    precise float2 result=divided+0.5;
    return result+shift;
}

/** @brief 保留 57dc 独立扰动贴图坐标的速度乘法、缩放及相加次序。 */
float2 iw24_emission_disturbance_uv(float2 uv,float seconds,float2 pan,float2 scale){
    precise float2 translated=seconds*pan;
    precise float2 scaled=scale*uv;
    return translated+scaled;
}

/** @brief 按 57dc 自身 R95 的 RG 两通道原系数恢复 UV 扰动，不套用 distorted 的中心减法。 */
float2 iw24_emission_disturbance(float2 sample_value){
    precise float x=sample_value.r*asfloat(0x3a880000u);
    x=x+asfloat(0xba088889u);
    precise float y=sample_value.g*asfloat(0x3af1c71cu);
    y=y+asfloat(0xba72b9d6u);
    return float2(x,y);
}

/** @brief 原作者 UV 加原活动发光层强度乘扰动；不施加额外中心、饱和或归一化。 */
float2 iw24_emission_disturbed_uv(float2 uv,float2 disturbance,float strength){
    precise float2 delta=strength*disturbance;
    return uv+delta;
}

/** @brief 从 PS1c1ce 的 resource113 原字生成额外发光曲线的真实采样坐标。
 * @param[in] seconds 提供方显式请求的工作台秒值，不代表观测到的游戏时钟。
 * @note 原乘数是 f32(0x3b000080)，不是 1/65535；保留原字、乘加和 frac 次序。
 */
float2 iw24_emission_curve_uv(uint4 words,float seconds){
    precise float u=float(words.w&255u)*asfloat(0x3b808081u);
    precise float phase=float((words.w>>8u)&255u)*asfloat(0x3b808081u);
    phase=frac(phase);
    precise float frequency=float(words.z&65535u)*asfloat(0x3b000080u);
    precise float time=frequency*seconds;
    return float2(u,time+phase);
}

/** @brief 保留 PS1c1ce resource99 采样后的绝对值、log2、指数和幅值次序。 */
float iw24_emission_curve(float sampled,uint4 words){
    precise float exponent=float(words.z>>16u)*asfloat(0x3b000080u);
    precise float minimum=float((words.w>>16u)&255u)*asfloat(0x3b808081u);
    precise float maximum=float(words.w>>24u)*asfloat(0x3b808081u);
    maximum=maximum+1.0;
    precise float value=log2(abs(sampled));
    value=exponent*value;
    value=exp2(value);
    precise float range=maximum-minimum;
    value=value*range;
    return value+minimum;
}

/** @brief 原 C108 本地增益及其独立 bit0 曝光；不合并最终 C36 曝光门。
 * @param[in] exposure 显式工作台倍率；不代表原生 cb3[4].x 观测值。
 */
float iw24_emission_gain(uint4 controls,float exposure){
    float gain=asfloat(controls.x);
    if((controls.w&1u)!=0u)gain=exposure*gain;
    return gain;
}

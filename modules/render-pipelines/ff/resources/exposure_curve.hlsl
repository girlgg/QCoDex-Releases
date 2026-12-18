struct ExposureCurve {
    float4 scene_minimum;
    float4 target_maximum;
};
[[vk::binding(26,0)]] ConstantBuffer<ExposureCurve> ff_curve;

// 三点以场景对数亮度和 2.2 编码中灰拟合。返回未加用户补偿的自然对数增益。
float ff_log_gain(float mean) {
    float3 ev = ff_curve.scene_minimum.xyz;
    float3 target = exp2(ff_curve.target_maximum.xyz/2.2);
    float mid = (ev.y-ev.x)/(ev.z-ev.x);
    float ratio = (target.y-target.x)/max(target.z-target.x,1e-7);
    float power = log(clamp(ratio,1e-6,0.999999))/log(clamp(mid,1e-6,0.999999));
    float scene_ev = mean*1.44269504 + 2.84 + log2(1000.0);
    float t = max(0,(scene_ev-ev.x)/(ev.z-ev.x));
    float stops = 2.2*log2(lerp(target.x,target.z,pow(t,power)));
    float bounded = clamp(stops,ff_curve.scene_minimum.w,ff_curve.target_maximum.w);
    return log(0.18)+bounded*0.69314718-mean;
}

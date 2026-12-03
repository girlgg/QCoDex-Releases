// requires: iw24_primary_brdf, iw24_height_primary, iw24_packed_native_types
/** @brief 各自已核层混合后的薄膜标量与局部光学属性；不存放原生 bank 或资源索引。 */
struct iw24_ThinFilmAttributes {
    iw24_PackedLitAttributes surface;
    float film;
};
/** @brief 保留原半精度对、所传通道的乘法与加法次序；通道由自身程序核验。 */
float iw24_thin_film_scalar(float alpha,uint4 words,uint4 optical){
    if((words.x&4096u)==0u)return 0.0;
    precise float value=f16tof32(optical.w&65535u)*alpha;
    return value+f16tof32(optical.w>>16u);
}
/** @brief 保留各自已核 normal-mode 的独立薄膜权重和非 mode0 加法。 */
float iw24_fold_thin_film(float base,float layer,uint4 words,float weight){
    float enabled=(words.x&4096u)!=0u?weight:0.0;
    if((words.x&12u)==0u){
        precise float delta=layer-base;
        delta=enabled*delta;
        return delta+base;
    }
    precise float added=enabled*layer;
    return added+base;
}
/** @brief 将原 source34 的已采样 RGB 接到自身 Fresnel 或 source33 能量；不选择 mip/SRV。 */
float3 iw24_thin_film_lookup(float3 base,float3 f0,float3 sampled){
    precise float3 centered=sampled-0.5;
    precise float3 gain=f0*4.0;
    gain=gain*(1.0-f0);
    precise float3 correction=gain*centered;
    return saturate(correction+base);
}

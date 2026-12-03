// requires: iw24_primary_brdf, iw24_packed_native_types, iw24_anisotropic_primary
/** @brief 两个独立材质组及第一组的覆盖权；不把两组提前合成标准 PBR 表面。
 * @note upper 是原 selector3 直接发布的 R3，lower 是 R0 / R1 / R2 组；方向只由 own e7a 使用。
 */
struct iw24_WeaponPairAttributes {
    iw24_PackedLitAttributes lower;
    iw24_PackedLitAttributes upper;
    float upper_weight;
    float upper_film;
    float lower_film;
    float3 direction;
    float anisotropy;
    uint anisotropic;
};
/** @brief e7a 第一组原零方向分布；保留除以 r4、再乘 r2 与平方的不同原序列。
 * @note 不因代数上近似各向同性而替换成 iw24_primary_dv；dot 的三个零来自该 PS 自身。
 */
float iw24_weapon_pair_zero_axis_dv(float roughness,float nh_squared,float3 half_vector,float nv,float nl_absolute){
    precise float r2=roughness*roughness;
    precise float r4=r2*r2;
    precise float inverse=1.0-r4;
    precise float nv_squared=nv*nv;
    precise float av=nv_squared*inverse;
    av=av+r4;
    precise float bv=iw24_primary_sqrt(av)+nv;
    precise float axis=dot(float3(0.0,0.0,0.0),half_vector);
    precise float axis_squared=axis*axis;
    precise float rest=1.0-nh_squared;
    rest=rest-axis_squared;
    precise float projected=axis_squared/r4;
    projected=projected+nh_squared;
    precise float other=rest/r4;
    precise float distribution=projected+other;
    precise float nl_squared=nl_absolute*nl_absolute;
    precise float al=nl_squared*inverse;
    al=al+r4;
    precise float bl=iw24_primary_sqrt(al)+nl_absolute;
    precise float width=r2*distribution;
    precise float denominator=width*width;
    denominator=bv*denominator;
    denominator=denominator*bl;
    return asfloat(0x3f850000u)/denominator;
}
/** @brief 第一组的逐通道 Beer 传输；127 哨兵和原始 -log2(e) 均独立保留。 */
float3 iw24_weapon_pair_beer(float3 absorption,float thickness,float nl_absolute){
    precise float distance=thickness/max(nl_absolute,asfloat(0x3a83126fu));
    precise float3 power=absorption*asfloat(0xbfb8aa3bu);
    power=power*distance;
    return select(absorption<127.0,saturate(exp2(power)),float3(0.0,0.0,0.0));
}
/** @brief 将第一组覆盖、能量及 Beer 折成原逐 RGB 下行量的平方；不替换为 opacity。 */
float3 iw24_weapon_pair_transfer(float3 beer,float upper_energy,float upper_weight){
    precise float3 transfer=beer*upper_energy;
    transfer=transfer-1.0;
    transfer=transfer*upper_weight;
    transfer=transfer+1.0;
    return transfer*transfer;
}
/** @brief 保留两套原 diffuse / specular 累积与最终同灯相加；不从最终 HDR 反求任何分量。
 * @param[in] upper_energy 第一组自身 BA / 可选 film 能量。
 * @param[in] lower_energy 第二组自身 BA / 可选 film 能量。
 * @note 第一组与第二组的各自原 Cd、Fresnel、DV、horizon、权重均独立；lower_weight 原已核为1。
 */
float3 iw24_weapon_pair_response(float3 upper_cd,float3 lower_cd,float3 upper_fresnel,float3 lower_fresnel,
    float upper_dv,float lower_dv,float upper_horizon,float lower_horizon,float upper_energy,float lower_energy,
    float upper_angular,float lower_angular,float angular_power,float upper_weight,float lower_weight,float3 transfer_squared){
    precise float3 upper_specular=upper_fresnel*upper_dv;
    precise float upper_grazing=angular_power*upper_angular;
    upper_grazing=upper_energy*upper_grazing;
    precise float3 upper_grazing_rgb=upper_grazing*iw24_primary_angular_colour(upper_cd);
    upper_specular=upper_grazing_rgb+upper_specular;
    precise float3 upper_diffuse=upper_weight*upper_cd;
    upper_diffuse=upper_diffuse*upper_horizon;
    upper_diffuse=upper_diffuse*upper_energy;
    precise float upper_scale=upper_horizon*upper_weight;
    upper_specular=upper_scale*upper_specular;
    precise float3 lower_energy_rgb=lower_energy*transfer_squared;
    precise float3 lower_specular=lower_dv*transfer_squared;
    lower_specular=lower_specular*lower_fresnel;
    precise float lower_grazing=angular_power*lower_angular;
    precise float3 lower_grazing_rgb=lower_energy_rgb*lower_grazing;
    lower_grazing_rgb=lower_grazing_rgb*iw24_primary_angular_colour(lower_cd);
    lower_specular=lower_grazing_rgb+lower_specular;
    precise float3 lower_diffuse=lower_weight*lower_cd;
    lower_diffuse=lower_diffuse*lower_horizon;
    lower_diffuse=lower_diffuse*lower_energy_rgb;
    precise float3 diffuse=lower_diffuse+upper_diffuse;
    precise float lower_scale=lower_horizon*lower_weight;
    lower_specular=lower_scale*lower_specular;
    precise float3 specular=lower_specular+upper_specular;
    return specular+diffuse;
}

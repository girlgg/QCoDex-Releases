// requires: mat_core, iw24_weapon_optical_primary, iw24_height_optical_primary
/** @brief 自身 PS77c 的两份独立局部表面；帧值须由真实来源提供，不由模型参考策略生成。 */
struct iw24_WeaponTwoSurfaceAttributes {
    iw24_PackedLitAttributes surface0;
    iw24_PackedLitAttributes surface1;
    float film0;
    float film1;
    float frame_weight;
    float output_opacity;
};
/** @brief 各自原字解码后的独立表面；coverage由自身VS通道映射传入，不猜实体输入。 */
iw24_PackedLitAttributes iw24_weapon_two_surface_inputs(Surface s,float4 colour,float4 normal_sample,
    float3 absorption_sample,float4 angular,uint4 words,uint4 coefficients,uint4 optical,uint4 tint,float coverage){
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(colour,normal_sample,words,coefficients,tint,angular);
    iw24_HeightOpticalFields transport=iw24_unpack_height_optical(absorption_sample,angular,words,coefficients,optical,true);
    precise float squared=dot(fields.normal_xy,fields.normal_xy);
    precise float z=1.0-0.6*squared;
    float3 local=normalize(float3(fields.normal_xy,z));
    iw24_PackedLitAttributes result=(iw24_PackedLitAttributes)0;
    result.albedo=fields.colour;result.reflectance=fields.reflectance;result.smoothness=saturate(fields.smoothness);
    result.normal=mat_apply_normal(s,local,1.0);result.opacity=coverage;
    result.native_occlusion=fields.occlusion;result.native_angular_gain=fields.angular_gain;
    result.absorption=min(transport.absorption,127.0);result.thickness=transport.thickness;
    result.native_scatter_colour=transport.scatter_colour;
    return result;
}
/** @brief 原15节点单次视向传输；两次迭代由自身固定调用方按1→0执行。 */
float3 iw24_weapon_two_view_step(float3 beer,float energy,float coverage,float3 previous){
    precise float3 value=beer*energy;
    value=value-1.0;
    value=value*coverage;
    value=value+1.0;
    return value*previous;
}
/** @brief 原12节点最终 scalar alpha；保留独立 base coverage 与原生255.x乘法。 */
float iw24_weapon_two_alpha(float3 accumulated,float base_coverage,float frame_weight){
    precise float3 value=accumulated-1.0;
    value=value*base_coverage;
    value=value+1.0;
    precise float mean=dot(value,float3(0.3333333432674408,0.3333333432674408,0.3333333432674408));
    precise float alpha=1.0-mean;
    return frame_weight*alpha;
}
/** @brief 自身77c的视向组合；源数组实际按R1、R0分别读取，不能退化为单表面。 */
float iw24_weapon_two_opacity(Surface s,iw24_WeaponTwoSurfaceAttributes a){
    float nv1=saturate(dot(normalize(a.surface1.normal),s.view_dir));
    float3 accumulated=iw24_weapon_two_view_step(iw24_weapon_optical_view_beer(a.surface1,nv1),
        iw24_weapon_optical_energy(a.surface1,a.film1,nv1),a.surface1.opacity,float3(1,1,1));
    float nv0=saturate(dot(normalize(a.surface0.normal),s.view_dir));
    accumulated=iw24_weapon_two_view_step(iw24_weapon_optical_view_beer(a.surface0,nv0),
        iw24_weapon_optical_energy(a.surface0,a.film0,nv0),a.surface0.opacity,accumulated);
    return iw24_weapon_two_alpha(accumulated,a.surface0.opacity,a.frame_weight);
}
/** @brief 自身双表面的独立光照分量；保留原始漫反射和镜面累积器。 */
struct iw24_WeaponTwoLightComponents {
    float3 diffuse;
    float3 specular;
};
/** @brief 保留自身前向分量的coverage次序；不提前把diffuse与specular相加。 */
iw24_WeaponTwoLightComponents iw24_weapon_two_front(iw24_PackedLitAttributes surface,float film,float3 n,float3 v,float3 l,
    float raw_nl,float3 transmission_squared,float3 energy){
    float3 h=normalize(v+l);
    float nh=dot(n,h),nv=saturate(dot(n,v)),vh=dot(v,h);
    float dv=iw24_primary_dv(iw24_077_roughness(surface),nh*nh,nv,abs(raw_nl));
    float3 f0=iw24_077_f0(surface),cd=iw24_077_diffuse(surface);
    float square=saturate(surface.thickness*surface.thickness);
    float power=iw24_primary_thickness_power(1.0-abs(vh),square);
    precise float3 fresnel=power*(1.0-f0)+f0;
    fresnel=iw24_weapon_optical_film(surface,film,fresnel,abs(vh));
    precise float3 weighted_dv=dv*transmission_squared;
    precise float3 weighted_specular=weighted_dv*fresnel;
    // Unit DV retains the already multiplied source specular; finite*x1 is unchanged.
    iw24_PrimaryFrontComponents terms=iw24_primary_front_components(cd,weighted_specular,1.0,raw_nl,vh,
        energy,surface.native_occlusion,surface.native_angular_gain,1.0);
    precise float3 diffuse=cd*surface.opacity;
    diffuse=diffuse*terms.horizon;
    diffuse=diffuse*energy;
    // Both own C0/C1.bit15 are clear: the native additional-diffuse multiplier is1.
    precise float diffuse_multiplier=1.0;
    diffuse=diffuse*diffuse_multiplier;
    precise float specular_weight=terms.horizon*surface.opacity;
    precise float3 specular=specular_weight*terms.specular;
    iw24_WeaponTwoLightComponents result;
    result.diffuse=diffuse;result.specular=specular;
    return result;
}
/** @brief 自身77c前向双表面；R1光向T先平方，再分别进入R0的DV与energy。 */
iw24_WeaponTwoLightComponents iw24_weapon_two_components(iw24_WeaponTwoSurfaceAttributes a,float3 v,float3 l){
    float3 n1=normalize(a.surface1.normal),n0=normalize(a.surface0.normal);
    float nl1=dot(n1,l),nl0=dot(n0,l);
    float energy1=iw24_weapon_optical_energy(a.surface1,a.film1,nl1);
    precise float3 transmission=iw24_weapon_two_view_step(
        iw24_weapon_optical_view_beer(a.surface1,nl1),energy1,a.surface1.opacity,float3(1,1,1));
    precise float3 transmission_squared=transmission*transmission;
    iw24_WeaponTwoLightComponents response1=(iw24_WeaponTwoLightComponents)0;
    iw24_WeaponTwoLightComponents response0=(iw24_WeaponTwoLightComponents)0;
    if(nl1>0.0){
        response1=iw24_weapon_two_front(a.surface1,a.film1,n1,v,l,nl1,float3(1,1,1),energy1.xxx);
    }
    if(nl0>0.0){
        float energy0=iw24_weapon_optical_energy(a.surface0,a.film0,nl0);
        precise float3 weighted_energy=energy0*transmission_squared;
        response0=iw24_weapon_two_front(a.surface0,a.film0,n0,v,l,nl0,transmission_squared,weighted_energy);
    }
    iw24_WeaponTwoLightComponents result;
    result.diffuse=(response0.diffuse+response1.diffuse)/PI;
    result.specular=(response0.specular+response1.specular)/PI;
    return result;
}
/** @brief 路径积分器的单光向BRDF入口；proposal/PDF由已有引擎合同独立提供。 */
float3 iw24_weapon_two_brdf(iw24_WeaponTwoSurfaceAttributes a,float3 v,float3 l){
    iw24_WeaponTwoLightComponents value=iw24_weapon_two_components(a,v,l);
    return value.diffuse+value.specular;
}

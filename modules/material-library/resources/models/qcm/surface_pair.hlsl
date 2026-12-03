
/** @brief 两组独立初始化的原生局部表面；覆盖、透射与每组 C/S/G/N 分别保存。 */
struct qcm_SurfacePairAttributes {
    SurfaceLitAttributes first;
    SurfaceLitAttributes second;
    uint4 prefix;
    bool material_valid;
};
typedef qcm_SurfacePairAttributes MaterialAttributes;

/** @brief 由模型拥有可选方向输入的引擎绑定；普通材质入口只调用统一表面步骤。 */
void qcm_pair_apply_direction(Surface s,uint ordinal,float2 uv,inout SurfaceLitAttributes a) {
#ifdef QCODEX_TEXTURE_l1_direction
    if (ordinal==1u) {
        float4 direction_sample = sample_l1_direction(uv);
        // The owning R84 basis applies the native tangent sign twice.
        // PrefixR9 is not read by this programme; no instance N offset is supplied.
        float3 tangent = s.world_tangent.xyz;
        float3 bitangent = cross(s.raw_world_normal,tangent)*s.world_tangent.w;
        qcm_r84_Directions directions = qcm_r84_directions(direction_sample,params.l1_r93.x,
            a.normal,tangent,bitangent,0.0);
        directions.first = directions.second;
        qcm_r84_Vector reflection = qcm_r84_reflection(directions,a.normal,-s.view_dir,true);
        a.material_valid = a.material_valid&&engine_l1_direction_is_resident()
            &&directions.issues==0u&&reflection.issues==0u;
        a.directional_enabled = true;
        a.directional_first = float4(directions.second,directions.b);
        a.directional_second = directions.second;
        a.environment_reflection = float4(reflection.value,1.0);
    }
#endif
}

/** @brief 当前组原生积分能量；Source35 的通道解释随已核实的局部算法选择。 */
float3 qcm_pair_energy(SurfaceLitAttributes a, float cosine, float roughness, float3 f0) {
    if (a.native_lighting_profile == 5u || a.native_lighting_profile == 6u) {
        return surface_lit_fitted_energy(a,cosine,1.0-roughness,f0);
    }
    precise float4 integrated = surface_lit_native_energy(cosine,1.0-roughness);
    return integrated.b*f0+integrated.a;
}

/** @brief 原生组间光能传递；角度幂、掠射项和持久覆盖不替换为初始化混合权重。 */
float3 qcm_pair_transfer(SurfaceLitAttributes first, float3 n, float3 v, float3 l,
    float roughness, float3 f0, uint prefix_y) {
    precise float raw_nl = dot(n,l);
    precise float3 energy = qcm_pair_energy(first,raw_nl,roughness,f0);
    precise float escape = 1.0-max(energy.r,max(energy.g,energy.b));
    precise float3 sum = v+l;
    precise float length_squared = dot(sum,sum);
    precise float vh = length_squared>0.0 ? dot(v,sum*rsqrt(length_squared)) : 0.0;
    precise float remain = 1.0-surface_lit_side_grazing(first.side,vh);
    precise float remaining_energy = remain*escape;
    precise float3 transmission = first.transmittance;
    if ((prefix_y&0x400000u)!=0u) {
        transmission = surface_lit_ready_backlight_pow(transmission,1.0/max(abs(raw_nl),0.001));
    }
    return qcm_native_transmission_transfer(transmission,remaining_energy,first.coverage);
}

/** @brief 第二组独立 Ready 背向瓣；灯宽及代表方向由工作台光源适配拥有。
 * @note mfp_back_lobe 保留各程序自身的启用状态；R84 方向输入不替代 MFP，也不制造非零扩散颜色。
 */
float3 qcm_pair_ready_back(SurfaceLitAttributes a, float3 n, float3 v, float3 l,
    float roughness, float3 f0, uint prefix_y) {
    precise float back_nl = saturate(-dot(n,l));
    precise float nv = saturate(dot(n,v));
    if (back_nl<=0.0 || nv<=0.0) {
        return 0.0;
    }
    precise float luminance = dot(a.mfp_back_lobe.xyz,float3(0.2125999927520752,0.7152000069618225,0.0722000002861023));
    precise float shape = saturate(luminance+roughness*(f0.g*4.7037506103515625+0.427946001291275));
    precise float3 direction = l-reflect(-v,n);
    precise float length_squared = dot(direction,direction);
    if (length_squared<=0.0) {
        return 0.0;
    }
    precise float3 h = direction*rsqrt(length_squared);
    precise float nh = dot(-n,h);
    precise float distribution = surface_lit_native_distribution(shape,nh*nh,nv,back_nl);
    if (a.native_lighting_profile == 6u) {
        distribution = surface_lit_fitted_directional_distribution(a,shape,h,nh*nh,nv,back_nl);
    }
    precise float3 energy = qcm_pair_energy(a,back_nl,shape,f0);
    precise float escape = 1.0-max(energy.r,max(energy.g,energy.b));
    precise float3 transmission = a.transmittance;
    if ((prefix_y&0x400000u)!=0u) {
        transmission = surface_lit_ready_backlight_pow(transmission,1.0/max(back_nl,0.001));
    }
    return transmission*((escape*back_nl)*distribution/PI);
}

/** @brief 两组采用同一个已核实的局部核，第二组消费原生组间传递的平方。
 * @param[out] coefficient 第一组显式 diffuse 颜色的系数；两组 F0 均保留真实输入。
 * @param[out] non_diffuse 其余独立项，包含第二组的完整实际响应，不从最终 HDR 相减求得。
 */
float3 qcm_pair_brdf_components(qcm_SurfacePairAttributes a, float3 v, float3 l,
    float first_roughness, float second_roughness, out float3 coefficient, out float3 non_diffuse) {
    float3 first_n = normalize(a.first.normal);
    float3 second_n = normalize(a.second.normal);
    float3 first_diffuse = surface_lit_diffuse(a.first);
    float3 second_diffuse = surface_lit_diffuse(a.second);
    float3 first_f0 = surface_lit_f0(a.first);
    float3 second_f0 = surface_lit_f0(a.second);
    float3 first_coefficient;
    float3 first_non_diffuse;
    float3 first = surface_lit_native_brdf_components(a.first,first_n,v,l,
        first_diffuse,first_roughness,first_f0,first_coefficient,first_non_diffuse);
    float3 second_coefficient;
    float3 second_non_diffuse;
    float3 second = surface_lit_native_brdf_components(a.second,second_n,v,l,
        second_diffuse,second_roughness,second_f0,second_coefficient,second_non_diffuse);
    second += qcm_pair_ready_back(a.second,second_n,v,l,second_roughness,second_f0,a.prefix.y);
    precise float3 transfer = qcm_pair_transfer(a.first,first_n,v,l,first_roughness,first_f0,a.prefix.y);
    precise float3 squared = transfer*transfer;
    precise float3 receiving = (second*squared)*a.second.coverage;
    coefficient = first_coefficient*a.first.coverage;
    non_diffuse = first_non_diffuse*a.first.coverage+receiving;
    return first*a.first.coverage+receiving;
}

/** @brief 同一工作台帧下的显式两组分量；环境积分沿现有工作台近似，不宣称原生 SG/SH。 */
SurfaceLitLightingComponents qcm_pair_lighting_components(Surface s, qcm_SurfacePairAttributes a) {
    if (!a.material_valid) {
        discard;
    }
    float first_roughness = surface_lit_raster_roughness(a.first);
    float second_roughness = surface_lit_raster_roughness(a.second);
    float3 lit = 0.0;
    float3 coefficient = 0.0;
    float3 non_diffuse = 0.0;
    for (uint i=0u;i<frame.light_count.x;++i) {
        LightGpu light = lights[i];
        float3 l;
        float attenuation;
        scene_light_sample(light,s.world_position,l,attenuation);
        float3 current_coefficient;
        float3 current_non_diffuse;
        float3 current = qcm_pair_brdf_components(a,s.view_dir,l,first_roughness,second_roughness,
            current_coefficient,current_non_diffuse);
        float3 radiance = light.radiance.xyz*attenuation;
        lit += current*radiance;
        coefficient += current_coefficient*radiance;
        non_diffuse += current_non_diffuse*radiance;
    }
    if (frame.environment.y>0.0) {
        float3 first_n = normalize(a.first.normal);
        float3 second_n = normalize(a.second.normal);
        float3 first_lit = 0.0;
        float3 first_coefficient = 0.0;
        float3 first_non_diffuse = 0.0;
        float3 second_lit = 0.0;
        float3 second_coefficient = 0.0;
        float3 second_non_diffuse = 0.0;
        surface_lit_accumulate_environment_components(first_lit,a.first,first_n,s.view_dir,
            surface_lit_diffuse(a.first),first_roughness,surface_lit_f0(a.first),first_coefficient,first_non_diffuse);
        surface_lit_accumulate_environment_components(second_lit,a.second,second_n,s.view_dir,
            surface_lit_diffuse(a.second),second_roughness,surface_lit_f0(a.second),second_coefficient,second_non_diffuse);
        float3 transfer = qcm_pair_transfer(a.first,first_n,s.view_dir,s.view_dir,
            first_roughness,surface_lit_f0(a.first),a.prefix.y);
        float3 receiving = (second_lit*(transfer*transfer))*a.second.coverage;
        lit += first_lit*a.first.coverage+receiving;
        coefficient += first_coefficient*a.first.coverage;
        non_diffuse += first_non_diffuse*a.first.coverage+receiving;
    }
    float3 emission = a.first.emissive*a.first.coverage+a.second.emissive*a.second.coverage;
    SurfaceLitLightingComponents result = {lit+emission,coefficient,non_diffuse+emission};
    return result;
}

float engine_opacity(qcm_SurfacePairAttributes a) {
    return 1.0;
}

float3 engine_debug(Surface s, qcm_SurfacePairAttributes a, float mode) {
    if (!a.material_valid) {
        discard;
    }
    if (mode==1.0) {
        return a.first.albedo;
    }
    if (mode==2.0) {
        return normalize(a.first.normal)*0.5+0.5;
    }
    if (mode==3.0) {
        return surface_lit_raster_roughness(a.first);
    }
    if (mode==4.0) {
        return surface_lit_f0(a.first);
    }
    if (mode==5.0) {
        return a.first.coverage;
    }
    return a.first.emissive+a.second.emissive;
}

float3 engine_shade(Surface s, qcm_SurfacePairAttributes a, bool scene) {
    return qcm_pair_lighting_components(s,a).combined;
}

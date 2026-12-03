// requires: mat_core, iw24_eye_types
// File-local FF24 optics; object axes and the static pupil retain the explicit preview scope.
float3 iw24_eye_diamond(float4 packed,bool native_coefficients,uint4 tint_words){
    float2 encoded;
    if(native_coefficients){
        precise float strength=float((tint_words.w>>16u)&255u)*asfloat(0x3b808080u);
        encoded=packed.ga-0.5;
        encoded=encoded*strength;
        encoded=encoded+0.5;
        encoded=encoded*2.0;
        encoded=encoded-1.0;
    }else{
        encoded=params.normal_strength*(packed.ga*2.0-1.0);
    }
    float2 xy=float2((encoded.x+encoded.y)*0.5,(encoded.x-encoded.y)*0.5);
    return normalize(float3(xy,1.0-abs(xy.x)-abs(xy.y)));
}
float3 iw24_eye_colour(float4 packed,float scale,bool native_coefficients,uint4 tint_words){
    float reflectance=packed.a*params.reflectance.x+params.reflectance.y;
    if(native_coefficients){
        precise float value=packed.a*float(tint_words.z&255u);
        value=value+float((tint_words.z>>8u)&255u);
        reflectance=value*asfloat(0x3b808080u);
    }
    float metal_mask=saturate(1.0-saturate(reflectance-0.1)*1.1111111640930176);
    return saturate(packed.rgb*metal_mask)*scale;
}
/** @brief D591自身0430顶点图的10/10/9原字解码；保留原乘法分组与分支。 */
void iw24_eye_source_decode(uint packed,out float3 n,out float4 t){
    precise float x=float(packed&1023u)*asfloat(0x3ab53240u)-asfloat(0x3f3504f3u);
    precise float y=float((packed>>10u)&1023u)*asfloat(0x3ab53240u)-asfloat(0x3f3504f3u);
    precise float z=float((packed>>20u)&511u)*asfloat(0x3b355fa3u)-asfloat(0x3f3504f3u);
    float d=sqrt(1.0-saturate(dot(float3(x,y,z),float3(x,y,z))));
    float4 q;
    uint largest=packed>>30u;
    if(largest==0u){q=float4(d,x,y,z);}
    else if(largest==1u){q=float4(x,d,y,z);}
    else{q=float4(x,y,largest==2u?d:z,largest==2u?z:d);}
    precise float yy=q.y*q.y;
    precise float yy2=yy*2.0;
    precise float tx=1.0-yy2;
    precise float zz=q.z*q.z;
    precise float zz2=zz*2.0;
    tx=tx-zz2;
    precise float nx=(q.w*q.y+q.z*q.x)*2.0;
    precise float ty=(q.w*q.z+q.y*q.x)*2.0;
    precise float y2=q.y*2.0;
    precise float x2=q.x*2.0;
    precise float ny=y2*q.z-x2*q.w;
    precise float tz=x2*q.z-y2*q.w;
    precise float xx=q.x*q.x;
    precise float xx2=xx*2.0;
    precise float nz=1.0-xx2;
    nz=nz-yy2;
    n=float3(nx,ny,nz);
    t=float4(tx,ty,tz,(packed&0x20000000u)!=0u?-1.0:1.0);
}

/** @brief D591自身静态瞳孔的有序局部UV值；不含原生camera/pose查表。 */
struct iw24_EyeSourceUV {
    float2 iris,outer,shifted;
    float iris_weight,sclera_weight,outer_factor,edge_weight;
};
/** @brief 保留原291局部图的除法、两次mad、原分支与末尾phi顺序。 */
iw24_EyeSourceUV iw24_eye_source_uv(float2 uv,float2 iris,float4 controls,
    float3 incoming,float3 n,float3 axis_u,float3 axis_v,float3 axis_w,float source_scale){
    precise float iris_radius=iris.x*0.5;
    precise float pupil_radius=controls.x*0.1679999977350235;
    precise float2 centered=uv-0.5;
    precise float xx=centered.x*centered.x;
    precise float yy=centered.y*centered.y;
    float radius=sqrt(yy+xx);
    float inverse_radius=1.0/max(radius,9.999999747378752e-6);
    precise float radial_x=inverse_radius*centered.x;
    precise float radial_y=centered.y*inverse_radius;
    precise float radial_delta=radius-iris_radius;
    precise float radial_extent=0.5-iris_radius;
    precise float radial_position=radial_delta/radial_extent;
    float remapped;
    if(radial_position<0.0){
        precise float relative=radius/iris_radius;
        remapped=relative*0.20000000298023224;
    }else{
        precise float capped=min(radial_position,0.9900000095367432);
        precise float scaled=capped*0.30000001192092896;
        remapped=scaled+0.20000000298023224;
    }
    precise float2 base_uv=float2(remapped*radial_x+0.5,remapped*radial_y+0.5);
    precise float transition=iris.y*0.10000000149011612;
    precise float upper=transition+0.1679999977350235;
    precise float lower=0.1679999977350235-transition;
    precise float logistic_delta=remapped-lower;
    precise float logistic_extent=upper-lower;
    precise float logistic_position=logistic_delta/logistic_extent;
    precise float logistic_scale=logistic_position*18.76485824584961;
    precise float logistic_exponent=9.382430076599121-logistic_scale;
    precise float logistic_value=exp2(logistic_exponent);
    precise float logistic_denominator=logistic_value+1.0;
    precise float logistic_ratio=1.0030009746551514/logistic_denominator;
    precise float logistic_offset=logistic_ratio-0.001500000013038516;
    float iris_weight=saturate(logistic_offset);
    precise float sclera_weight=1.0-iris_weight;
    precise float height_squared=remapped*remapped;
    precise float height_curve=height_squared*23.749998092651367;
    precise float height_value=1.0-height_curve;
    precise float height=saturate(height_value)*0.12700000405311584;
    precise float cosine=dot(n,-incoming);
    precise float k=cosine*0.7520999908447266;
    precise float low=k-0.7520999908447266;
    precise float high=k+0.7520999908447266;
    precise float discriminant=low*high;
    precise float discriminant_one=discriminant+1.0;
    precise float delta=k-sqrt(discriminant_one);
    precise float3 normal_term=delta*n;
    precise float3 incoming_term=incoming*0.7520999908447266;
    precise float3 refracted=normal_term+incoming_term;
    precise float denominator=dot(-axis_w,-refracted);
    precise float ray_distance=height/denominator;
    precise float3 shifted_ray=refracted*ray_distance;
    precise float projection_x=shifted_ray.x*axis_u.x;
    projection_x=mad(shifted_ray.y,axis_u.y,projection_x);
    projection_x=mad(shifted_ray.z,axis_u.z,projection_x);
    precise float projection_y=shifted_ray.x*axis_v.x;
    projection_y=mad(shifted_ray.y,axis_v.y,projection_y);
    projection_y=mad(shifted_ray.z,axis_v.z,projection_y);
    precise float factor=0.7418397068977356/source_scale;
    precise float weighted_factor=factor*sclera_weight;
    precise float shift_x=weighted_factor*projection_x;
    precise float shift_y=weighted_factor*projection_y;
    precise float2 shifted=float2(base_uv.x+shift_x,base_uv.y-shift_y);
    precise float2 shifted_center=shifted-0.5;
    precise float sxx=shifted_center.x*shifted_center.x;
    precise float syy=shifted_center.y*shifted_center.y;
    float shifted_radius=sqrt(syy+sxx);
    float inverse_shifted=1.0/max(shifted_radius,9.999999747378752e-6);
    precise float direction_x=inverse_shifted*shifted_center.x;
    precise float direction_y=shifted_center.y*inverse_shifted;
    precise float pupil_delta=shifted_radius-pupil_radius;
    precise float pupil_extent=0.20000000298023224-pupil_radius;
    precise float pupil_position=pupil_delta/pupil_extent;
    float pupil_remapped;
    if(pupil_position<0.0){
        precise float relative=shifted_radius/pupil_radius;
        pupil_remapped=relative*0.03999999910593033;
    }else{
        precise float capped=min(pupil_position,0.9900000095367432);
        precise float scaled=capped*0.1599999964237213;
        pupil_remapped=scaled+0.03999999910593033;
    }
    precise float outer_ramp=remapped-0.20000000298023224;
    precise float outer_ramp_scaled=outer_ramp*3.3333332538604736;
    precise float outer_ramp_sat=saturate(outer_ramp_scaled);
    precise float outer_subtract=outer_ramp_sat*0.04200000315904617;
    precise float outer_add=remapped+0.04200000315904617;
    precise float outer_difference=outer_add-outer_subtract;
    precise float outer_radius=max(outer_difference,0.21000000834465027);
    precise float edge_start=iris_radius-0.03200000151991844;
    precise float edge_delta=radius-edge_start;
    precise float edge_extent=0.5320000052452087-iris_radius;
    precise float edge_ratio=edge_delta/edge_extent;
    precise float edge_curve=edge_delta*9.090909004211426;
    precise float edge_value=1.0-edge_curve;
    precise float edge_sat=saturate(edge_value);
    precise float edge_log=log2(edge_sat);
    precise float edge_power=edge_log*4.0;
    precise float edge_exp=exp2(edge_power);
    precise float edge_normalized=saturate(edge_exp);
    precise float edge_double=edge_normalized*2.0;
    precise float edge_cubic=3.0-edge_double;
    precise float edge_square=edge_normalized*edge_normalized;
    iw24_EyeSourceUV result;
    result.iris=float2(direction_x*pupil_remapped+0.5,direction_y*pupil_remapped+0.5);
    result.outer=float2(outer_radius*radial_x+0.5,outer_radius*radial_y+0.5);
    result.shifted=shifted;result.iris_weight=iris_weight;result.sclera_weight=sclera_weight;
    result.outer_factor=saturate(edge_ratio);result.edge_weight=edge_square*edge_cubic;
    return result;
}

/** @brief 自身原帧分支不正交化原N/T；既有调用方保留原mat_apply_normal路径。 */
float3 iw24_eye_source_normal(Surface s,float3 local){
    precise float squared=dot(s.raw_world_normal,s.raw_world_normal);
    precise float inverse=asfloat(1597250115-(asint(squared)>>1));
    precise float3 n=s.raw_world_normal*inverse;
    precise float3 b=cross(s.raw_world_normal,s.world_tangent.xyz)*s.world_tangent.w;
    precise float reflected=dot(float3(0.0,0.0,2.0),float3(-local.xy,local.z));
    precise float3 expanded=float3(local.xy*2.0,(reflected-local.z)*2.0);
    float3 decoded=normalize(expanded);
    precise float3 combined=decoded.x*s.world_tangent.xyz;
    combined=mad(decoded.y,b,combined);
    combined=mad(decoded.z,n,combined);
    return normalize(combined);
}
/** @brief ownPS虹膜法线的两次FMad与normalize；原Source32轴已由独立文件pose准备。 */
float3 iw24_eye_source_iris_normal(float3 local,float3 u,float3 v,float3 w){
    precise float3 value=local.x*u;
    value=mad(-local.y,v,value);
    value=mad(-local.z,w,value);
    return normalize(value);
}
/** @brief 原局部双UV纯组合；实际原帧输入只由独立programme选择，旧wrapper传false。 */
iw24_EyeAttributes iw24_evaluate_eye_frame(Surface s,bool native_coefficients,uint4 tint_words,bool source_frame){
    float3 n=s.world_normal,incoming=-s.view_dir;
    if(source_frame){
        precise float squared=dot(s.raw_world_normal,s.raw_world_normal);
        precise float inverse=asfloat(1597250115-(asint(squared)>>1));
        n=normalize(s.raw_world_normal*inverse);
    }
    float3 axis_u=-engine_column3(s.object_to_world,2u),axis_v=engine_column3(s.object_to_world,0u),axis_w=engine_column3(s.object_to_world,1u);
    float2 centered=s.uv-0.5;float radius=length(centered);float2 radial_dir=centered/max(radius,9.999999747378752e-6);
    float iris_radius=params.iris.x*0.5,pupil_radius=params.eye_controls.x*0.1679999977350235,radial_position=(radius-iris_radius)/(0.5-iris_radius),remapped_radius;
    if(radial_position<0.0)remapped_radius=(radius/iris_radius)*0.20000000298023224;
    else remapped_radius=min(radial_position,0.9900000095367432)*0.30000001192092896+0.20000000298023224;
    float2 base_uv=radial_dir*remapped_radius+0.5;float transition=params.iris.y*0.10000000149011612,logistic_x=(remapped_radius-(0.1679999977350235-transition))/(2.0*transition);
    float iris_weight=saturate(1.0030009746551514/(exp2(9.382430076599121-logistic_x*18.76485824584961)+1.0)-0.001500000013038516),sclera_weight=1.0-iris_weight;
    float height=saturate(1.0-remapped_radius*remapped_radius*23.749998092651367)*0.12700000405311584,ndv=dot(n,s.view_dir),eta=0.7520999908447266,k=eta*ndv;
    float3 refracted=incoming*eta+n*(k-sqrt((k-eta)*(k+eta)+1.0)),shift=refracted*(height/dot(axis_w,refracted));
    float factor=0.7418397068977356*sclera_weight/max(s.object_scale,1e-6);float2 shifted_uv=base_uv+factor*float2(dot(shift,axis_u),-dot(shift,axis_v)),shifted=shifted_uv-0.5;
    float shifted_radius=length(shifted);float2 shifted_dir=shifted/max(shifted_radius,9.999999747378752e-6);float pupil_position=(shifted_radius-pupil_radius)/(0.20000000298023224-pupil_radius),pupil_remapped;
    if(pupil_position<0.0)pupil_remapped=(shifted_radius/pupil_radius)*0.03999999910593033;
    else pupil_remapped=min(pupil_position,0.9900000095367432)*(0.20000000298023224-0.03999999910593033)+0.03999999910593033;
    float2 iris_uv=shifted_dir*pupil_remapped+0.5;
    float outer_radius=max(remapped_radius+0.04200000315904617-saturate((remapped_radius-0.20000000298023224)*3.3333332538604736)*0.04200000315904617,0.21000000834465027);
    float2 outer_uv=radial_dir*outer_radius+0.5;float outer_factor=saturate((radius-iris_radius+0.03200000151991844)/(0.5320000052452087-iris_radius));
    iw24_EyeSourceUV original_uv=(iw24_EyeSourceUV)0;
    if(source_frame){
        original_uv=iw24_eye_source_uv(s.uv,params.iris,params.eye_controls,incoming,n,axis_u,axis_v,axis_w,s.object_scale);
        iris_uv=original_uv.iris;outer_uv=original_uv.outer;shifted_uv=original_uv.shifted;
        iris_weight=original_uv.iris_weight;sclera_weight=original_uv.sclera_weight;outer_factor=original_uv.outer_factor;
    }
    float3 outer_raw=iw24_eye_colour(sample_color(outer_uv),params.tint_scale.x,native_coefficients,tint_words);float green_factor=1.0-0.8999999761581421*saturate((outer_factor+1.0)*0.5)*params.eye_controls.z;
    float2 outer_green=outer_raw.gb*green_factor;float attenuation=1.0-0.8999999761581421*params.eye_controls.y*saturate(1.0-outer_raw.b*4.0);
    float3 outer_color=float3(outer_raw.r,outer_green*attenuation),iris_color=iw24_eye_colour(sample_color(iris_uv),params.tint_scale.y,native_coefficients,tint_words),albedo=iris_color+(outer_color-iris_color)*iris_weight;
    float3 iris_local=iw24_eye_diamond(sample_normal(iris_uv),native_coefficients,tint_words),iris_normal=normalize(axis_u*iris_local.x-axis_v*iris_local.y-axis_w*iris_local.z),diffuse_normal=normalize(n+(iris_normal-n)*sclera_weight);
    if(source_frame){
        precise float green_source=saturate((outer_factor+1.0)*0.5)*params.eye_controls.z;
        precise float2 green=outer_raw.gb*(-0.8999999761581421);
        green=green*green_source;
        green=green+outer_raw.gb;
        precise float attenuation_source=params.eye_controls.y*(-0.8999999761581421);
        attenuation_source=attenuation_source*saturate(1.0-outer_raw.b*4.0);
        precise float2 removed=attenuation_source*green;
        green=removed+green;
        outer_color=float3(outer_raw.r,green);
        albedo=iris_color+(outer_color-iris_color)*iris_weight;
        iris_normal=iw24_eye_source_iris_normal(iris_local,axis_u,axis_v,axis_w);
        diffuse_normal=normalize(n+(iris_normal-n)*sclera_weight);
    }
    float3 cornea_local=iw24_eye_diamond(sample_normal(outer_uv),native_coefficients,tint_words);float t=saturate(outer_factor*3.3333332538604736),normal_weight=(t*t*0.23999999463558197)*(3.0-t*2.0);
    float3 cornea_smoothed=normalize(float3(cornea_local.xy*normal_weight,1.0+normal_weight*(cornea_local.z-1.0))),cornea_normal=source_frame?iw24_eye_source_normal(s,cornea_smoothed):mat_apply_normal(s,cornea_smoothed,1.0);
    float x=params.eye_controls.w,xx=x*x,xxx=xx*x;
    float3 f0=float3(0.020020000636577606-0.0033100000582635403*x+0.13527999818325043*xx-0.08595000207424164*xxx,0.019950000569224358-0.0007800000021234155*x+0.17281000316143036*xx-0.12687000632286072*xxx,0.01964000053703785+0.016119999811053276*x+0.1985200047492981*xx-0.18121999502182007*xxx);
    float roughness=packed_eye_roughness(n);
    iw24_EyeAttributes a=(iw24_EyeAttributes)0;
    a.albedo=albedo;a.diffuse_normal=diffuse_normal;a.specular_normal=cornea_normal;
    a.roughness=roughness;a.f0=f0;a.geometric_normal=n;a.iris_normal=iris_normal;
    a.axis_a=axis_u;a.axis_b=axis_v;a.axis_c=axis_w;
    a.sclera_colour=outer_color;a.iris_colour=iris_color;
    a.iris_uv=iris_uv;
    a.scatter_plane=0.7874999642372131*(iris_uv+shifted_uv-1.0);
    if(source_frame){
        precise float2 sum=iris_uv+shifted_uv;
        precise float2 scaled=sum*0.7874999642372131;
        a.scatter_plane=scaled-0.7874999642372131;
    }
    a.sclera_weight=iris_weight;a.fresnel_fit=params.eye_controls.w;
    float edge_q=saturate(1.0-(0.03200000151991844-iris_radius+radius)*9.090909004211426);
    float edge_v=saturate(exp2(log2(edge_q)*4.0));
    a.edge_weight=edge_v*edge_v*(3.0-2.0*edge_v);
    if(source_frame)a.edge_weight=original_uv.edge_weight;
    return a;
}

/** @brief 旧入口保留原参数与数值路径，不授予新的实例/顶点帧能力。 */
iw24_EyeAttributes iw24_evaluate_eye(Surface s,bool native_coefficients,uint4 tint_words){
    return iw24_evaluate_eye_frame(s,native_coefficients,tint_words,false);
}

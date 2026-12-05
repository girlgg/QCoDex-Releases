// FF25 local-layer operations. The provider owns packet storage and gates;
// these functions consume current operands, not captured offsets or identity.
// requires: mat_core, qcm_layered, qcm_layer_color, qcm_layer_weight, qcm_material_uv, rain_sample
// SurfaceLitSide belongs to the selected surface_lit model. Lighting/scene services and
// the old authored preview omissions are unchanged by this language port.
struct qcm_map_layer {float3 rgb;float s;float g;float2 xy;float o;float3 e;};
qcm_map_layer qcm_map_layer_make(float3 rgb,float s,float g,float2 xy,float o,float3 e){qcm_map_layer result={rgb,s,g,xy,o,e};return result;}
float2 qcm_map_half2(uint word){return float2(f16tof32(word&65535u),f16tof32(word>>16u));}
bool qcm_map_layer_bit(uint word,uint bit){return ((word>>bit)&1u)!=0u;}
float qcm_map_layer_fade(float4 operands,float3 normal,float3 view,float distance_squared,float distance_multiplier){
    float cosine=dot(normalize(normal),normalize(view));
    precise float angular=saturate(cosine*cosine*operands.z+operands.w);
    precise float distance=saturate((operands.x-distance_multiplier*distance_squared)*operands.y);return distance*angular;
}
float qcm_map_layer_byte(uint word,uint lane){return float((word>>(lane*8u))&255u)*0.003921568859368563;}
float3 qcm_map_layer_packed3(uint word){return float3(f16tof32((word<<4u)&32752u),f16tof32((word>>7u)&32752u),f16tof32((word>>22u)<<5u));}
float4 qcm_map_layer_transform(uint4 words){return float4(qcm_map_layer_packed3(words.z).xy,qcm_map_half2(words.w));}
bool qcm_map_nonzero_control_words(uint4 words){return (words.x|words.y)!=0u;}
bool qcm_map_auxiliary_colour(uint4 words){return qcm_map_nonzero_control_words(words)&&!qcm_map_layer_bit(words.y,23u);}
bool qcm_map_layer_active(uint4 words){return qcm_map_layer_bit(words.y,13u)&&(words.x|words.y)!=0u;}

float3 qcm_map_layer_side_rgb(float3 rgb,uint4 r87,uint4 r93){
    float luminance=dot(rgb,float3(0.2125999927520752,0.7152000069618225,0.0722000002861023));
    float3 normalized_rgb=1.0;if(luminance>0.00000011899999918796311){float reciprocal=1.0/luminance;normalized_rgb=saturate(reciprocal*rgb);}
    float3 colour=qcm_map_layer_packed3(r93.y);return colour+(normalized_rgb-colour)*qcm_map_layer_byte(r87.x,3u);
}
SurfaceLitSide qcm_map_layer_side_local(float3 rgb,uint4 words,uint4 r86,uint4 r87,uint4 r90,uint4 r93,float4 sample_value,uint source_mode){
    float3 side_rgb=0.0;float shape=0.0,amount=0.0,retro=0.0;
    // Execution17 presence is independent of material17 colour and amount.
    float presence=source_mode==0u&&qcm_map_layer_bit(words.y,17u)?1.0:0.0;
    float red=qcm_map_layer_bit(words.x,24u)?1.0:sample_value.r,blue=qcm_map_layer_bit(words.x,24u)?1.0:sample_value.b;
    if(qcm_map_layer_bit(words.x,17u)){
        side_rgb=qcm_map_layer_side_rgb(rgb,r87,r93);
        amount=red*qcm_map_layer_byte(r86.z,3u);shape=f16tof32(r90.w&65535u);
    }
    if(qcm_map_layer_bit(words.x,18u))retro=blue*f16tof32((r86.w>>22u)<<5u);
    SurfaceLitSide result={side_rgb,shape,amount,presence,retro,false};return result;
}
float2 qcm_map_layer_static_uv(float2 raw,float4 transform,uint4 words){
    // Static VS scale/rotation/offset precedes the separate colour PS mapping.
    float2 scaled=raw*transform.xy;float angle=f16tof32((words.z>>22u)<<5u);
    if(angle==0.0)return scaled+transform.zw;float sine=sin(angle),cosine=cos(angle);
    return float2(cosine*scaled.x-sine*scaled.y,sine*scaled.x+cosine*scaled.y)+transform.zw;
}
float2 qcm_map_layer_atlas_uv(float2 uv,uint4 r86,float atlas_phase){
    float2 dimensions=float2(float((r86.x>>16u)&255u),float(r86.x>>24u));
    if(any(dimensions>1.0)){float cell=floor(dimensions.x*dimensions.y*frac(atlas_phase)),ratio=cell/dimensions.x;
        float fraction=frac(abs(ratio));float x=(ratio>=-ratio?fraction:-fraction)*dimensions.x;
        return (frac(uv)+float2(x,floor(ratio)))/dimensions;
    }return uv;
}
float2 qcm_map_layer_uv(float2 raw,float4 transform,uint4 words,uint4 r86,uint4 r89,float atlas_phase){
    return qcm_material_uv_transform(raw,transform.xy,f16tof32((words.z>>22u)<<5u),transform.zw,qcm_map_half2(r89.w),
        float2(float((r86.x>>16u)&255u),float(r86.x>>24u)),atlas_phase,qcm_map_layer_bit(words.y,30u));
}
float2 qcm_map_layer_source_uv(Surface s,uint4 words,uint layer,uint source_mode){
    if(source_mode==1u)return s.uv_layers[0];
    if(source_mode==2u){if(layer!=0u)return s.uv_layers[1];return s.uv;}
    if(qcm_map_layer_bit(words.x,21u))return s.uv_layers[1];return s.uv;
}
float2 qcm_map_layer_authored_uv(float2 raw,float4 transform,uint4 words,uint4 r86,uint4 r89,uint4 r90,float atlas_phase){
    float2 source=raw;if(qcm_map_layer_bit(words.y,6u)){
        float3 affine=qcm_map_layer_packed3(r90.x);float sine=sin(affine.z),cosine=cos(affine.z);
        float2 rotated=float2(cosine*source.x-sine*source.y,sine*source.x+cosine*source.y);source=rotated*affine.xy+qcm_map_half2(r90.y);
    }
    float4 local=transform;if(qcm_map_layer_bit(words.y,22u))local=float4(1.0,1.0,local.zw);
    return qcm_map_layer_uv(source,local,words,r86,r89,atlas_phase);
}
/** @brief 按原插值角和三角形镜像符号重建逐像素法线基底。 */
float4 qcm_map_layer_angular_frame(float angle, float sign){
    float sine, cosine;
    sincos(angle, sine, cosine);
    return float4(cosine, -sign * sine, sine, sign * cosine);
}
qcm_map_layer qcm_map_layer_source_frame(qcm_map_layer local,uint4 words,float4 frame,uint layer,uint source_mode){
    if(source_mode==1u)return local;
    bool secondary=source_mode==2u?layer!=0u:qcm_map_layer_bit(words.x,21u);
    if(secondary&&qcm_map_layer_bit(words.x,8u))return qcm_map_layer_make(local.rgb,local.s,local.g,float2(dot(local.xy,frame.xy),dot(local.xy,frame.zw)),local.o,local.e);
    return local;
}
float3 qcm_map_layer_world_normal(Surface s,float2 xy,float z,uint face_policy,uint4 prefix_words){
    float normal_sign=1.0,tangent_sign=1.0;
    if(face_policy!=0u){normal_sign=s.front_facing?1.0:-1.0;if(face_policy==2u)tangent_sign=normal_sign;
        if(!s.front_facing&&qcm_map_layer_bit(prefix_words.y,12u))tangent_sign=-tangent_sign;
    }return mat_apply_normal(s,normalize(float3(xy*tangent_sign,z*normal_sign)),1.0);
}
qcm_map_layer qcm_map_layer_local(uint4 words,uint4 r86,uint4 r87,uint4 r88,uint4 r89,float4 color,float4 normal,float4 tint_mask,float4 emission){
    uint flags=words.x;float3 rgb=1.0,emissive=0.0;float reflectance=0.035614367574453354,smoothness=0.3499999940395355,occlusion=1.0;float2 xy=0.0;
    float mask=qcm_map_layer_bit(flags,12u)?tint_mask.r:1.0;
    float3 tint=float3(qcm_map_layer_byte(r88.x,0u),qcm_map_layer_byte(r88.x,1u),qcm_map_layer_byte(r88.x,2u));
    float3 reference=float3(qcm_map_layer_byte(r88.y,0u),qcm_map_layer_byte(r88.y,1u),qcm_map_layer_byte(r88.y,2u));
    float3 slope=float3(qcm_map_half2(r88.z),f16tof32(r88.w&65535u));
    if(qcm_map_layer_bit(flags,7u)){
        // C alpha is encoded reflectance S, independently of opacity.
        precise float s=(color.a*float(r86.x&255u)+float((r86.x>>8u)&255u))*0.003921568393707275;
        if(qcm_map_layer_bit(flags,29u)){
            float3 remapped=saturate((qcm_native_approx_sqrt(color.rgb)-reference)*slope+tint);
            rgb=color.rgb+(remapped*remapped-color.rgb)*mask;
            float delta=(float(r88.x>>24u)-float(r88.y>>24u))*0.003921568859368563;
            reflectance=s+(saturate(s+delta)-s)*mask;
        }else if(qcm_map_layer_bit(flags,31u)){
            float3 q=0.5+(sqrt(tint)-0.5)*mask,root=sqrt(color.rgb);
            precise float3 value=((1.0-2.0*q)*root+2.0*q)*root;rgb=value*value;reflectance=s;
        }else{rgb=(1.0+(tint*tint-1.0)*mask)*color.rgb;reflectance=s;}
    }else{rgb=1.0;reflectance=0.035614367574453354;}
    if(qcm_map_layer_bit(flags,8u)){
        precise float g=(normal.r*float(r86.y&255u)+float((r86.y>>8u)&255u))*0.003921568393707275;smoothness=g;
        if(qcm_map_layer_bit(flags,30u)){float2 coefficients=qcm_map_half2(r89.x);float remapped=saturate((g-coefficients.y)*coefficients.x+f16tof32(r89.y&65535u));smoothness=g+(remapped-g)*mask;}
        float strength=float((r86.y>>16u)&255u)*0.003921568393707275;
        precise float u=(0.5+(normal.g-0.5)*strength)*2.0-1.0,v=(0.5+(normal.a-0.5)*strength)*2.0-1.0;
        float x=(u+v)*0.5,y=(u-v)*0.5;float3 n=float3(x,y,1.0-abs(x)-abs(y));xy=n.xy*rsqrt(dot(n,n));occlusion=normal.b;
    }else{smoothness=0.3499999940395355;xy=0.0;occlusion=1.0;}
    // Emission's runtime/debug gains keep their old neutral preview values.
    if(qcm_map_layer_bit(flags,9u))emissive=emission.rgb*qcm_map_layer_packed3(r87.y);else emissive=0.0;
    return qcm_map_layer_make(rgb,reflectance,smoothness,xy,occlusion,emissive);
}
float qcm_map_layer_g_fit(float g,float previous){
    precise float sum=g+previous,square=g*g+previous*previous,product=g*previous;
    precise float numerator=-0.5378680229187012-0.2197120040655136*product+1.2011669874191284*sum-0.6588339805603027*square;
    precise float denominator=1.0-0.9708290100097656*product-0.10325700044631958*sum+0.2540990114212036*square;return saturate(numerator/denominator);
}
qcm_map_layer qcm_map_layer_blend(qcm_map_layer previous,qcm_map_layer current,uint flags,float weight){
    float3 rgb=previous.rgb,emissive=previous.e;float reflectance=previous.s,smoothness=previous.g,occlusion=previous.o;float2 xy=previous.xy;
    float color_weight=qcm_map_layer_bit(flags,7u)?weight:0.0,emissive_weight=qcm_map_layer_bit(flags,9u)?weight:0.0;uint mode=flags&3u;
    if(mode==0u){rgb=previous.rgb+(current.rgb-previous.rgb)*color_weight;reflectance=previous.s+(current.s-previous.s)*color_weight;emissive=previous.e+(current.e-previous.e)*emissive_weight;}
    else if(mode==1u){rgb=(1.0+(current.rgb-1.0)*color_weight)*previous.rgb;emissive=(1.0+(current.e-1.0)*emissive_weight)*previous.e;}
    else if(mode==2u){float3 q=0.5+(sqrt(current.rgb)-0.5)*color_weight;rgb=((1.0-2.0*q)*previous.rgb+2.0*q)*previous.rgb;}
    bool normal_enabled=qcm_map_layer_bit(flags,8u);float normal_weight=normal_enabled&&qcm_map_layer_bit(flags,25u)?weight:0.0;
    float occlusion_weight=normal_enabled&&qcm_map_layer_bit(flags,26u)?weight:0.0,smoothness_weight=normal_enabled&&qcm_map_layer_bit(flags,27u)?weight:0.0;uint aux=(flags>>2u)&3u;
    if(aux==0u){xy=previous.xy+(current.xy-previous.xy)*normal_weight;occlusion=previous.o+(current.o-previous.o)*occlusion_weight;smoothness=previous.g+(current.g-previous.g)*smoothness_weight;}
    else if(aux==1u){xy=previous.xy+current.xy*normal_weight;occlusion=previous.o+(min(previous.o,current.o)-previous.o)*occlusion_weight;smoothness=previous.g+(qcm_map_layer_g_fit(current.g,previous.g)-previous.g)*smoothness_weight;}
    else if(aux==2u){xy=previous.xy+current.xy*normal_weight;occlusion=previous.o+(min(previous.o,current.o)-previous.o)*occlusion_weight;smoothness=previous.g+(current.g-previous.g)*smoothness_weight;}
    return qcm_map_layer_make(rgb,reflectance,smoothness,xy,occlusion,emissive);
}
float qcm_map_layer_color_weight(float4 color,uint flags,uint layer,float gate,uint weight_uses_vertex_color){float value=1.0;if(weight_uses_vertex_color!=0u)value=qcm_layer_color(color,flags,layer);return value*gate;}
float qcm_map_layer_weight_fold(float initial,uint flags,float mask,float height,uint shape_word){
    float weight=initial;if(qcm_map_layer_bit(flags,11u))weight=qcm_map_layer_height_weight(height,weight,shape_word);
    if(qcm_map_layer_bit(flags,10u))weight*=qcm_map_layer_bit(flags,23u)?(mask>0.501960813999176?1.0:0.0):mask;return weight;
}
float qcm_map_layer_weight(float4 color,uint flags,uint layer,float gate,float mask,float height,uint shape_word,uint weight_uses_vertex_color){
    float initial=qcm_map_layer_color_weight(color,flags,layer,gate,weight_uses_vertex_color);return qcm_map_layer_weight_fold(initial,flags,mask,height,shape_word);
}
float qcm_map_layer_view_weight(float initial,uint execution,uint4 operands,float3 normal,float3 view){
    if(!qcm_map_layer_bit(execution,9u))return initial;float cosine=dot(normal,normalize(view));float facing=qcm_map_layer_bit(execution,10u)?1.0-cosine:cosine;
    float exponent=qcm_map_half2(operands.x).y,gain=f16tof32(operands.y&65535u);return saturate(gain*initial*exp2(log2(saturate(facing))*exponent));
}
float qcm_map_layer_side_presence(float previous,uint4 words,float weight,uint source_mode){
    uint flags=words.x;float current_presence=source_mode==0u&&qcm_map_layer_bit(words.y,17u)?1.0:0.0,presence=previous;
    if((flags&3u)==0u&&qcm_map_layer_bit(flags,7u))presence=(current_presence-presence)*weight+presence;return presence;
}
SurfaceLitSide qcm_map_layer_side_blend(SurfaceLitSide previous,SurfaceLitSide current,uint4 words,float weight,uint source_mode){
    uint flags=words.x,aux=(flags>>2u)&3u;float side_weight=weight*(qcm_map_layer_bit(flags,17u)?1.0:0.0),retro_weight=weight*(qcm_map_layer_bit(flags,18u)?1.0:0.0);
    float3 rgb=previous.rgb;float shape=previous.shape,amount=previous.amount,retro=previous.retro_gain;
    if(aux==0u){shape=(current.shape-previous.shape)*side_weight+previous.shape;rgb=(current.rgb-previous.rgb)*side_weight+previous.rgb;amount=(current.amount-previous.amount)*side_weight+previous.amount;retro=(current.retro_gain-previous.retro_gain)*retro_weight+previous.retro_gain;}
    else if(aux==1u||aux==2u){shape=(current.shape-previous.shape)*side_weight+previous.shape;rgb=current.rgb*side_weight+previous.rgb;amount=current.amount*side_weight+previous.amount;retro=current.retro_gain*retro_weight+previous.retro_gain;}
    float presence=qcm_map_layer_side_presence(previous.presence,words,weight,source_mode);SurfaceLitSide result={rgb,shape,amount,presence,retro,false};return result;
}
SurfaceLitAttributes qcm_map_layer_surface_transport_output(Surface s,qcm_map_layer local,uint4 prefix,uint facing,float3 ready,float4 mfp,SurfaceLitSide side){
    float z=1.0-0.6000000238418579*dot(local.xy,local.xy);float3 normal=qcm_map_layer_world_normal(s,local.xy,z,facing,prefix);
    SurfaceLitAttributes result=(SurfaceLitAttributes)0;result.albedo=local.rgb;result.reflectance=local.s;result.smoothness=local.g;result.normal=normal;result.material_valid=true;
    result.occlusion=local.o;result.emissive=local.e;result.opacity=1.0;result.coverage=1.0;result.thin_back_transmission=ready;result.mfp_back_lobe=mfp;result.side=side;return result;
}
SurfaceLitAttributes qcm_map_layer_surface_output(Surface s,qcm_map_layer local,uint4 prefix,uint facing,float3 ready,SurfaceLitSide side){return qcm_map_layer_surface_transport_output(s,local,prefix,facing,ready,float4(0,0,0,0),side);}

/** @brief FF25 材质对湿润和区域积水的静态表面响应。 */
float qcm_map_wet_response(float reflectance, float smoothness, float2 authored_response, bool prefers_smooth) {
    float response = authored_response.y;
    if (response < 0.0) {
        const float preference = authored_response.x >= 0.0 ? authored_response.x : float(prefers_smooth);
        const float surface_smoothness = lerp(saturate(smoothness), 1.0, preference);
        const float range = saturate((reflectance - 0.1) * 10.0);
        const float reflectance_fade = range * range * (3.0 - 2.0 * range);
        response = saturate((asfloat(0x3f19999au) - surface_smoothness) * asfloat(0x40555555u)) *
            (1.0 - reflectance_fade);
    }
    return response;
}

/** @brief FF25 表面基底湿度的漫反射响应，共用 PS6E91 和 PSB2DFC2 已核验的多项式。 */
float3 qcm_map_wet_diffuse(float3 diffuse_colour, float response, float base_wetness) {
    const float3 wet = saturate(diffuse_colour * (asfloat(0x3f515c31u) * diffuse_colour +
        asfloat(0x3e40efddu)) + asfloat(0x3c887301u));
    return lerp(diffuse_colour, wet, base_wetness * response);
}

float3 qcm_map_wet_diffuse(float3 diffuse_colour, float reflectance, float smoothness,
    float2 authored_response, bool prefers_smooth, float base_wetness) {
    return qcm_map_wet_diffuse(
        diffuse_colour, qcm_map_wet_response(reflectance, smoothness, authored_response, prefers_smooth), base_wetness);
}
// Source-packed output keeps raw sample-interpolated N/T magnitudes. The
// completed lighting operation owns normalization, not each source column.
float3 qcm_map_raw_source_normal(Surface s,float2 xy,float z,uint4 prefix){
    float3 raw_n=s.material_values[0].xyz;float4 tangent=s.material_values[1];float face=s.front_facing?1.0:-1.0;
    float flip=!s.front_facing&&qcm_map_layer_bit(prefix.y,12u)?-1.0:1.0;float3 t=tangent.xyz*flip,b=cross(raw_n,tangent.xyz)*tangent.w*flip;
    float inverse_length=rsqrt(dot(float3(xy,z),float3(xy,z)));precise float3 first=(z*inverse_length)*(raw_n*face),second=(xy.x*inverse_length)*t+first;return second+(xy.y*inverse_length)*b;
}
struct qcm_map_six_demand {bool colour;bool normal;bool tint;bool emission;bool frame;bool weight;};
qcm_map_six_demand qcm_map_layer_six_demand(uint4 words,uint layer){
    uint flags=words.x;bool later=layer!=0u,colour=qcm_map_layer_bit(flags,7u)&&(!later||(flags&3u)!=3u),aux=!later||((flags>>2u)&3u)!=3u;
    bool normal=qcm_map_layer_bit(flags,8u)&&aux&&(!later||qcm_map_layer_bit(flags,25u)||qcm_map_layer_bit(flags,26u)||qcm_map_layer_bit(flags,27u));
    bool smoothness=normal&&(!later||qcm_map_layer_bit(flags,27u)),tint=qcm_map_layer_bit(flags,12u)&&(colour||(smoothness&&qcm_map_layer_bit(flags,30u)));
    bool emission=qcm_map_layer_bit(flags,9u)&&(!later||(flags&3u)<=1u);
    qcm_map_six_demand result={colour,normal,tint,emission,later&&normal&&qcm_map_layer_bit(flags,25u),later&&(colour||normal||emission)};return result;
}
qcm_map_layer qcm_map_layer_six_blend(qcm_map_layer previous,qcm_map_layer current,uint flags,float weight){
    float3 rgb=previous.rgb,emissive=previous.e;float reflectance=previous.s,occlusion=previous.o,smoothness=previous.g;float2 xy=previous.xy;uint mode=flags&3u;
    if(qcm_map_layer_bit(flags,7u)){
        if(mode==0u){rgb=previous.rgb+(current.rgb-previous.rgb)*weight;reflectance=previous.s+(current.s-previous.s)*weight;}
        else if(mode==1u)rgb=(1.0+(current.rgb-1.0)*weight)*previous.rgb;
        else if(mode==2u){float3 q=0.5+(sqrt(current.rgb)-0.5)*weight;rgb=((1.0-2.0*q)*previous.rgb+2.0*q)*previous.rgb;}
    }
    if(qcm_map_layer_bit(flags,9u)){if(mode==0u)emissive=previous.e+(current.e-previous.e)*weight;else if(mode==1u)emissive=(1.0+(current.e-1.0)*weight)*previous.e;}
    uint aux=(flags>>2u)&3u;
    if(qcm_map_layer_bit(flags,8u)&&aux!=3u){
        if(qcm_map_layer_bit(flags,25u)){if(aux==0u)xy=previous.xy+(current.xy-previous.xy)*weight;else xy=previous.xy+current.xy*weight;}
        if(qcm_map_layer_bit(flags,26u)){if(aux==0u)occlusion=previous.o+(current.o-previous.o)*weight;else occlusion=previous.o+(min(previous.o,current.o)-previous.o)*weight;}
        if(qcm_map_layer_bit(flags,27u)){if(aux==1u)smoothness=previous.g+(qcm_map_layer_g_fit(current.g,previous.g)-previous.g)*weight;else smoothness=previous.g+(current.g-previous.g)*weight;}
    }return qcm_map_layer_make(rgb,reflectance,smoothness,xy,occlusion,emissive);
}
float2 qcm_map_layer_split_height_uv(float2 raw,float2 local,uint4 words,uint4 operands){
    if(!qcm_map_layer_bit(words.y,6u))return local;float3 affine=qcm_map_layer_packed3(operands.x);float sine=sin(affine.z),cosine=cos(affine.z);
    float2 rotated=float2(cosine*raw.x-sine*raw.y,sine*raw.x+cosine*raw.y);return rotated*affine.xy+qcm_map_half2(operands.y);
}
float2 qcm_map_layer_split_local_uv(float2 raw,float4 transform,uint4 words,uint4 tile,uint4 uv_words,float phase){
    float4 local=transform;if(qcm_map_layer_bit(words.y,22u))local=float4(1.0,1.0,local.zw);return qcm_map_layer_uv(raw,local,words,tile,uv_words,phase);
}
float qcm_map_layer_split_height_weight(float4 colour,uint4 words,uint layer,float gate,float mask,float height,uint shape,uint4 affine){
    float weight=qcm_map_layer_color_weight(colour,words.x,layer,gate,1u);
    if(qcm_map_layer_bit(words.x,11u)){if(qcm_map_layer_bit(words.y,16u))weight=height*weight;else{float sampled=height;if(qcm_map_layer_bit(words.y,6u)&&affine.z!=0u)sampled=1.0-sampled;weight=qcm_map_layer_height_weight(sampled,weight,shape);}}
    if(qcm_map_layer_bit(words.x,10u))weight*=qcm_map_layer_bit(words.x,23u)?(mask>0.501960813999176?1.0:0.0):mask;return weight;
}

/** @brief PS6e91 的原 Y6 文件二维 pass 与作者 UV；EXEC20 只选择 unit 缩放，原角度保持。
 * @param[out] height_uv 原 R75 的选择坐标：Y6 置位取 main UV 之前的文件 pass，否则取完整作者 UV。
 * @note scope0 仅关闭共享数值核中无关的 F323 分支，不表示原生 scope/实例行；所有输入均来自原字段。
 */
qcm_F323Uv qcm_map6e91_static_uv(uint4 words,uint4 uv_words,uint4 pass_words,float2 primary,out float2 height_uv){
    bool pass_enabled=(words.y&64u)!=0u;
    precise float2 file_pass=primary;
    if(pass_enabled){
        precise float3 decoded=qcm_f323_packed3(pass_words.x);
        precise float sine=sin(decoded.z);
        precise float cosine=cos(decoded.z);
        precise float minus_sine=-0.0-sine;
        precise float rx=cosine*primary.x;
        precise float ry=sine*primary.x;
        precise float rotated_x=mad(minus_sine,primary.y,rx);
        precise float rotated_y=mad(cosine,primary.y,ry);
        precise float scaled_x=rotated_x*decoded.x;
        precise float scaled_y=rotated_y*decoded.y;
        precise float offset_x=qcm_f323_half_lo(pass_words.y);
        precise float offset_y=qcm_f323_half_hi(pass_words.y);
        file_pass=float2(offset_x+scaled_x,offset_y+scaled_y);
    }
    if((words.y&1048576u)!=0u){
        words.z=(words.z&0xffc00000u)|0x001e03c0u;
    }
    qcm_F323Uv result=qcm_f323_uv(words,uv_words,file_pass,0u,0u);
    height_uv=pass_enabled?file_pass:result.value;
    return result;
}
/** @brief 本 PS mode0 的原 subtract→weight multiply→add；自身 colour3 CFG 直接保留 RGB/S。
 * @note current_ready 只核实际保留通道；不把已跳过 RGB 的中间值变为 N/G 发布条件。
 */
qcm_F323Layer qcm_map6e91_fold0(qcm_F323Layer previous,qcm_F323Layer current,float4 weights,bool colour_carried,bool current_ready){
    qcm_F323Layer result=previous;
    if(!colour_carried){
        precise float3 dc=current.rgb-previous.rgb;
        precise float3 wc=weights.x*dc;
        result.rgb=wc+previous.rgb;
        precise float ds=current.s-previous.s;
        precise float ws=weights.x*ds;
        result.s=ws+previous.s;
    }
    precise float2 dn=current.xy-previous.xy;
    precise float2 wn=weights.y*dn;
    result.xy=wn+previous.xy;
    precise float do_channel=current.o-previous.o;
    precise float wo=weights.z*do_channel;
    result.o=wo+previous.o;
    precise float dg=current.g-previous.g;
    precise float wg=weights.w*dg;
    result.g=wg+previous.g;
    result.valid=previous.valid&&current_ready;
    return result;
}
/** @brief 自身 bit29 的原 RGB/S 消费链；只复用 sampled/tint/reference/slope 的纯数值近似平方根核。
 * @note 保留原 delta→mask multiply→add，S 是 reflectance 而不是几何透明度。
 */
qcm_F323Layer qcm_map6e91_colour_remap(qcm_F323Layer current,float4 colour,uint4 coefficients,uint4 tint_words,float mask){
    precise float3 tint=float3(qcm_f323_byte(tint_words.x,0u),qcm_f323_byte(tint_words.x,1u),qcm_f323_byte(tint_words.x,2u));
    precise float3 reference=float3(qcm_f323_byte(tint_words.y,0u),qcm_f323_byte(tint_words.y,1u),qcm_f323_byte(tint_words.y,2u));
    precise float3 slope=float3(qcm_f323_half_lo(tint_words.z),qcm_f323_half_hi(tint_words.z),qcm_f323_half_lo(tint_words.w));
    precise float3 square=qcm_layer_tint(colour.rgb,tint,reference,slope,1u);
    precise float3 delta=square-colour.rgb;
    precise float3 weighted=delta*mask;
    current.rgb=weighted+colour.rgb;
    precise float s_product=colour.a*float(coefficients.x&255u);
    precise float s_sum=s_product+float((coefficients.x>>8u)&255u);
    precise float s0=s_sum*asfloat(0x3b808080u);
    precise float alpha_difference=float(tint_words.x>>24u)-float(tint_words.y>>24u);
    precise float alpha=alpha_difference*asfloat(0x3b808081u);
    precise float alpha_sum=s0+alpha;
    precise float alpha_sat=saturate(alpha_sum);
    precise float alpha_delta=alpha_sat-s0;
    precise float alpha_weighted=alpha_delta*mask;
    current.s=alpha_weighted+s0;
    current.valid=current.valid&&qcm_f323_finite3(slope)&&qcm_f323_finite3(square)
        &&qcm_f323_finite3(delta)&&qcm_f323_finite3(weighted)&&qcm_f323_finite(s0)
        &&qcm_f323_finite(alpha_sum)&&qcm_f323_finite(alpha_delta)&&qcm_f323_finite(alpha_weighted);
    return current;
}
/** @brief 自身后层 normal1/2 的加法 XY 与 AO min；RGB/S 独立选择 colour0–3，G 分别拟合或线性。
 * @note current_ready 只核本实际分支保留的通道；不把未消费 RGB 的数值状态变成 N/G 发布门。
 */
qcm_F323Layer qcm_map6e91_fold_additive_normal(qcm_F323Layer previous,qcm_F323Layer current,float4 weights,uint colour_mode,bool fit_gloss,bool current_ready){
    qcm_F323Layer result=previous;
    if(colour_mode==1u||colour_mode==2u){
        result.rgb=qcm_layer_blend_unthresholded(previous.rgb,current.rgb,weights.x,colour_mode);
    }else if(colour_mode==0u){
        precise float3 colour_delta=current.rgb-previous.rgb;
        precise float3 colour_weighted=weights.x*colour_delta;
        result.rgb=colour_weighted+previous.rgb;
        precise float s_delta=current.s-previous.s;
        precise float s_weighted=weights.x*s_delta;
        result.s=s_weighted+previous.s;
    }
    precise float2 weighted_normal=weights.y*current.xy;
    result.xy=weighted_normal+previous.xy;
    precise float ao_min=min(previous.o,current.o);
    precise float ao_delta=ao_min-previous.o;
    precise float ao_weighted=ao_delta*weights.z;
    result.o=ao_weighted+previous.o;
    precise float fitted=current.g;
    if(fit_gloss){fitted=qcm_map_layer_g_fit(current.g,previous.g);}
    precise float g_delta=fitted-previous.g;
    precise float g_weighted=g_delta*weights.w;
    result.g=g_weighted+previous.g;
    result.valid=previous.valid&&current_ready&&qcm_f323_finite(fitted)
        &&qcm_f323_finite(g_delta)&&qcm_f323_finite(g_weighted);
    return result;
}
/** @brief 自身 R91.w 辅助高度曲线；零宽端点区分首层 -1 与后层 .5，不使用 epsilon。
 * @note 对应 tracking 后续帧消费者仍不进入本局部光照响应；真实字段和数学未替换成默认值。
 */
float qcm_map6e91_height_tracking(float height,uint word,bool first){
    precise float width=qcm_f323_half_lo(word);
    if(width==0.0){return first?-1.0:0.5;}
    precise float upper=qcm_f323_half_hi(word);
    precise float selected=width<0.0?1.0-height:height;
    precise float magnitude=abs(width);
    precise float product=upper*8327808.0;
    precise float bits_value=1065292416.0-product;
    precise float fitted=asfloat(int(bits_value));
    precise float extent=magnitude*fitted;
    precise float low=saturate(0.5-extent);
    precise float high=saturate(extent+0.5);
    precise float numerator=selected-low;
    precise float difference=high-low;
    precise float reciprocal=asfloat(2129859010-asint(difference));
    return saturate(reciprocal*numerator);
}
/** @brief FF25 PS6e91 和 PS010a 共用的静态基底湿度响应，只计入局部漫反射。 */
/// @brief 同一次局部求值中产生的作者坐标、原控制字与实际层权重。
struct qcm_Map6e91LayerSample {
    float2 uv;
    float weight;
    uint flags;
    uint4 coefficient;
};

/** @brief 执行 PS6E91 局部表面，并返回有源层实际使用的坐标和权重。
 * @param[out] layer_samples 已执行层的采样参数；关闭层不发布原标志。
 */
SurfaceLitAttributes qcm_map6e91_evaluate(Surface s, out qcm_Map6e91LayerSample layer_samples[4]) {
    for (uint k = 0u; k < 4u; ++k) {
        layer_samples[k] = (qcm_Map6e91LayerSample)0;
    }
    SurfaceLitAttributes a=surface_lit_defaults(s);
    a.material_valid=false;
    if(!engine_source_record_validated()||params.layer_count<1u||params.layer_count>4u
        ||params.source_native_lighting_profile!=2u||params.source_rgb_reflectance!=1u){return a;}
    uint4 words[4]={params.l0_words,params.l1_words,params.l2_words,params.l3_words};
    uint4 r86[4]={params.l0_r86,params.l1_r86,params.l2_r86,params.l3_r86};
    uint4 r87[4]={params.l0_r87,params.l1_r87,params.l2_r87,params.l3_r87};
    uint4 r88[4]={params.l0_r88,params.l1_r88,params.l2_r88,params.l3_r88};
    uint4 r89[4]={params.l0_r89,params.l1_r89,params.l2_r89,params.l3_r89};
    uint4 r90[4]={params.l0_r90,params.l1_r90,params.l2_r90,params.l3_r90};
    uint4 r91[4]={params.l0_r91,params.l1_r91,params.l2_r91,params.l3_r91};
    qcm_F323Layer accumulated=(qcm_F323Layer)0;
    accumulated.valid=true;
    bool valid=true;
    bool ordinal_angles = params.source_model_ordinal_angles != 0u;
    for(uint k=0u;k<params.layer_count;++k){
        if((words[k].y&4096u)==0u){
            // 原未启用分支直接保留所有前层通道；R81 的来源预读仍独立要求，不添加有限值乘零消费者。
            bool gate_resident=k==0u?engine_l0_gate_is_resident():(k==1u?engine_l1_gate_is_resident():(k==2u?engine_l2_gate_is_resident():engine_l3_gate_is_resident()));
            valid=valid&&gate_resident;
            continue;
        }
        float2 height_uv;
        // PS6E91 按 bit21 选次级 UV，角度程序按后层序号选各自的文件 UV。
        float2 source_uv=(words[k].x&2097152u)!=0u?s.uv_layers[1]:s.uv;
        if (ordinal_angles) {
            source_uv = s.uv_layers[k];
        }
        qcm_F323Uv uv=qcm_map6e91_static_uv(words[k],r89[k],r90[k],source_uv,height_uv);
        // 未启用 sample 的实参不进入核；RGB/S 与 N/G/AO 使用自身 bit7/8 的原 literal phi。
        float4 colour=float4(0,0,0,0),normal_sample=float4(0,0,0,0);
        bool colour_enabled=(words[k].x&128u)!=0u;
        bool normal_enabled=(words[k].x&256u)!=0u;
        float4 tint_mask=float4(1,1,1,1);
        bool tint_mask_enabled=(words[k].x&4096u)!=0u;
        bool side_needed=(words[k].x&475136u)!=0u;
        bool height_enabled=(words[k].x&2048u)!=0u;
        bool weight_mask_enabled=k!=0u&&(words[k].x&1024u)!=0u;
        float weight_mask_sample=0.0;
        float height_sample=0.0;
        float gate;
        bool resident;
        if(k==0u){
            if(colour_enabled){colour=sample_l0_color(uv.value);}
            if(normal_enabled){normal_sample=sample_l0_normal(uv.value);}
            gate=1.0;
            resident=true;
            if(params.source_base_gate_read!=0u){
                gate=sample_l0_gate(s.uv).r;
                resident=engine_l0_gate_is_resident();
            }
            if(normal_enabled){resident=resident&&engine_l0_normal_is_resident();}
            if(colour_enabled){resident=resident&&engine_l0_color_is_resident();}
            if(side_needed){resident=resident&&engine_l0_side_is_resident();}
            if ((words[k].x & 512u) != 0u) {
                resident = resident && qcm_map6e91_emission_ready(0u, uv.value);
            }
            if(height_enabled){
                height_sample=sample_l0_height(height_uv).r;
                resident=resident&&engine_l0_height_is_resident();
            }
            if(tint_mask_enabled){
                tint_mask=sample_l0_tint_mask(uv.value);
                resident=resident&&engine_l0_tint_mask_is_resident();
            }
        }else if(k==1u){
            if(colour_enabled){colour=sample_l1_color(uv.value);}
            if(normal_enabled){normal_sample=sample_l1_normal(uv.value);}
            gate=sample_l1_gate(s.uv).r;
            resident=engine_l1_gate_is_resident();
            if(normal_enabled){resident=resident&&engine_l1_normal_is_resident();}
            if(colour_enabled){resident=resident&&engine_l1_color_is_resident();}
            if(weight_mask_enabled){
                weight_mask_sample=sample_l1_mask(uv.value).r;
                resident=resident&&engine_l1_mask_is_resident();
            }
            if(side_needed){resident=resident&&engine_l1_side_is_resident();}
            if ((words[k].x & 512u) != 0u) {
                // R98.y 三路作者倍率已核为零，原 R89 仍按当前层 UV 采样并核有限值。
                resident = resident && r87[k].y == 0u && qcm_map6e91_emission_ready(1u, uv.value);
            }
            if(height_enabled){
                height_sample=sample_l1_height(height_uv).r;
                resident=resident&&engine_l1_height_is_resident();
            }
            if(tint_mask_enabled){
                tint_mask=sample_l1_tint_mask(uv.value);
                resident=resident&&engine_l1_tint_mask_is_resident();
            }
        }else if(k==2u){
            if(colour_enabled){colour=sample_l2_color(uv.value);}
            if(normal_enabled){normal_sample=sample_l2_normal(uv.value);}
            gate=sample_l2_gate(s.uv).r;
            resident=engine_l2_gate_is_resident();
            if(normal_enabled){resident=resident&&engine_l2_normal_is_resident();}
            if(colour_enabled){resident=resident&&engine_l2_color_is_resident();}
            if(weight_mask_enabled){
                weight_mask_sample=sample_l2_mask(uv.value).r;
                resident=resident&&engine_l2_mask_is_resident();
            }
            if(side_needed){resident=resident&&engine_l2_side_is_resident();}
            if ((words[k].x & 512u) != 0u) {
                // 已核 R109.y 的三个零系数在原权重下仍保持零，R105 保留原 UV 和有限纹素检查。
                resident = resident && r87[k].y == 0u && qcm_map6e91_emission_ready(2u, uv.value);
            }
            if(height_enabled){
                height_sample=sample_l2_height(height_uv).r;
                resident=resident&&engine_l2_height_is_resident();
            }
            if(tint_mask_enabled){
                tint_mask=sample_l2_tint_mask(uv.value);
                resident=resident&&engine_l2_tint_mask_is_resident();
            }
        }else{
            if(colour_enabled){colour=sample_l3_color(uv.value);}
            if(normal_enabled){normal_sample=sample_l3_normal(uv.value);}
            gate=sample_l3_gate(s.uv).r;
            resident=engine_l3_gate_is_resident();
            if(normal_enabled){resident=resident&&engine_l3_normal_is_resident();}
            if(colour_enabled){resident=resident&&engine_l3_color_is_resident();}
            if(weight_mask_enabled){
                weight_mask_sample=sample_l3_mask(uv.value).r;
                resident=resident&&engine_l3_mask_is_resident();
            }
            if(side_needed){resident=resident&&engine_l3_side_is_resident();}
            if ((words[k].x & 512u) != 0u) {
                // R120.y 为零时仍从第四层的原 R121 取样，确认原纹素有限。
                resident = resident && r87[k].y == 0u && qcm_map6e91_emission_ready(3u, uv.value);
            }
            if(height_enabled){
                height_sample=sample_l3_height(height_uv).r;
                resident=resident&&engine_l3_height_is_resident();
            }
            if(tint_mask_enabled){
                tint_mask=sample_l3_tint_mask(uv.value);
                resident=resident&&engine_l3_tint_mask_is_resident();
            }
        }
        float3 tint=float3(qcm_f323_byte(r88[k].x,0u),qcm_f323_byte(r88[k].x,1u),qcm_f323_byte(r88[k].x,2u));
        qcm_F323Layer current=qcm_f323_layer_local(words[k],r86[k],r87[k],r88[k],r89[k],tint,
            colour,normal_sample,tint_mask,float4(0,0,0,0),k==0u);
        // 原 %1329–1333 先选层 RGB 再计算侧向颜色的亮度。
        if((words[k].x&536870912u)!=0u){
            current=qcm_map6e91_colour_remap(current,colour,r86[k],r88[k],tint_mask.r);
        }
        if (k == 0u && (words[k].x & 131072u) != 0u) {
            // 原首层以强制权重一发布文件的侧向通道。
            resident = resident && qcm_map6e91_prepare_side(
                current.rgb, words[k], r86[k], r87[k], uv.value, k, a.side);
        }
        const bool ordinal_frame = ordinal_angles && k != 0u;
        if (normal_enabled && (ordinal_frame || (words[k].x & 2097152u) != 0u)) {
            // 原四字节列保留幅度。角度程序使用各层插值角及三角形符号，再执行相同的两次点积。
            float4 frame = s.normal_transforms[0];
            if (ordinal_frame) {
                frame = qcm_map_layer_angular_frame(s.normal_transforms[k-1u].x, s.normal_transform_signs[k-1u]);
            }
            qcm_map_layer transformed=qcm_map_layer_source_frame(
                qcm_map_layer_make(current.rgb,current.s,current.g,current.xy,current.o,current.e),
                words[k],frame,k,ordinal_frame ? 2u : 0u);
            current.xy=transformed.xy;
            current.valid=current.valid&&qcm_f323_finite2(current.xy);
        }
        // 读取原 selector。3 选 COLOR.w，4 使用层号。首层 fold 独立强制一。
        precise float selected=qcm_layer_color(s.color,words[k].x,k);
        precise float later_weight=gate*selected;
        if(k!=0u&&(words[k].y&512u)!=0u){
            // 原 %278 的视向使用参考相机和有向原几何法线，R91.x/y 保留原指数与倍率。
            const float3 oriented_normal=s.raw_world_normal*(s.front_facing?1.0:-1.0);
            const float view_dot=dot(s.view_dir,oriented_normal);
            const float view_term=(words[k].y&1024u)!=0u?1.0-view_dot:view_dot;
            precise float view_power=exp2(log2(saturate(view_term))*qcm_f323_half_hi(r91[k].x));
            precise float weighted_gate=abs(qcm_f323_half_lo(r91[k].y))*later_weight;
            later_weight=saturate(weighted_gate*view_power);
        }
        if (height_enabled && k != 0u) {
            if ((words[k].y & 32768u) != 0u) {
                // 原 %691 直接以高度样本乘已有权重，保留 Y6 已选择的采样坐标。
                later_weight = height_sample * later_weight;
            } else {
                // 原 Y6 与 R90.z 只在重算分支决定是否先取 1-height。
                precise float retained_height = height_sample;
                if ((words[k].y & 64u) != 0u && r90[k].z != 0u) {
                    retained_height = 1.0 - height_sample;
                }
                later_weight = qcm_map_layer_height_weight(retained_height, later_weight, r86[k].w);
            }
        }
        // 自身 %812/%813：先选原 bit23 ordered 阈值，再以 mask 为左乘数乘 height/gate 权重。
        if(weight_mask_enabled){
            float thresholded=weight_mask_sample>asfloat(0x3f008081u)?1.0:0.0;
            float mask_value=(words[k].x&8388608u)!=0u?thresholded:weight_mask_sample;
            later_weight=mask_value*later_weight;
        }
        // 首层 R74/R91 只通向外部 tracking；声明仍真准备，不构造本局部 finite/发布消费者。
        float weight=k==0u?1.0:later_weight;
        layer_samples[k].uv = uv.value;
        layer_samples[k].weight = weight;
        layer_samples[k].flags = words[k].x;
        layer_samples[k].coefficient = r86[k];
        uint colour_mode=k==0u?0u:words[k].x&3u;
        uint normal_mode=k==0u?0u:(words[k].x>>2u)&3u;
        if (k == 2u && normal_mode != 3u && (words[k].x & 131072u) != 0u) {
            SurfaceLitSide layer_side;
            const bool side_resident = qcm_map6e91_prepare_side(
                current.rgb, words[k], r86[k], r87[k], uv.value, k, layer_side);
            resident = resident && side_resident;
            if (side_resident) {
                // 原 %1784–1794 的形状插值与颜色、幅度累加共用该层实际权重。
                // Y16 的角向漫反射权重独立于侧向光学通道。
                const float previous_presence = a.side.presence;
                a.side = qcm_map_layer_side_blend(a.side, layer_side, words[k], weight, 1u);
                a.side.presence = previous_presence;
            }
        }
        bool colour_carried=k!=0u&&colour_mode==3u;
        bool normal_carried=k!=0u&&normal_mode==3u;
        bool normal_slice_valid=qcm_f323_finite(current.g)&&qcm_f323_finite2(current.xy)&&qcm_f323_finite(current.o);
        bool colour_slice_valid=qcm_f323_finite3(current.rgb)&&all(current.rgb>=float3(0,0,0))&&qcm_f323_finite(current.s);
        // 各自原 CFG 的跳过通道不形成局部 finite 消费者；原 bit7/8/12 预读来源仍独立准备。
        bool current_ready=colour_carried?normal_slice_valid:(normal_carried?colour_slice_valid:current.valid);
        bool local_layer_valid=colour_carried?normal_slice_valid:(normal_carried?colour_slice_valid:qcm_f323_layer_valid(current));
        valid=valid&&uv.valid&&resident&&local_layer_valid&&qcm_f323_finite(weight);
        // 自身 %1581/%1692..94：首层原强制一；后层 colour7 与 normal8/25/26/27 各自选择。
        float colour_weight=k==0u||colour_enabled?weight:0.0;
        float normal_weight=k==0u||(normal_enabled&&(words[k].x&33554432u)!=0u)?weight:0.0;
        float ao_weight=k==0u||(normal_enabled&&(words[k].x&67108864u)!=0u)?weight:0.0;
        float gloss_weight=k==0u||(normal_enabled&&(words[k].x&134217728u)!=0u)?weight:0.0;
        float4 weights=float4(colour_weight,normal_weight,ao_weight,gloss_weight);
        if (colour_mode == 0u) {
            // 原 %1501/%1613–1615 只随颜色模式 0 更新漫反射的角度响应权重。
            const float presence = (words[k].y & 65536u) != 0u ? 1.0 : 0.0;
            precise float delta = presence - a.side.presence;
            precise float weighted_delta = colour_weight * delta;
            a.side.presence = weighted_delta + a.side.presence;
        }
        if (normal_carried && (colour_mode == 1u || colour_mode == 2u)) {
            // PS6E91 %1685/%1690 分别保留反射率与法线通道，RGB 沿原 %1622 或 %1651 合成。
            accumulated.rgb = qcm_layer_blend_unthresholded(accumulated.rgb, current.rgb, weights.x, colour_mode);
            accumulated.valid=accumulated.valid&&current_ready;
        }else if(normal_carried){
            // 自身 %1690 直接到 %1836：XY/AO/G 原 phi 保留前层，不改写成乘零。
            qcm_F323Layer previous=accumulated;
            accumulated=qcm_map6e91_fold0(previous,current,weights,colour_carried,current_ready);
            accumulated.xy=previous.xy;
            accumulated.o=previous.o;
            accumulated.g=previous.g;
        }else if(k!=0u&&(normal_mode==1u||normal_mode==2u)){
            accumulated=qcm_map6e91_fold_additive_normal(accumulated,current,weights,colour_mode,normal_mode==1u,current_ready);
        }else if(colour_mode==1u||colour_mode==2u){
            // PS6E91 %1619–1677 的 colour1/2 修改累计 RGB，%1685 保留 S，法线独立执行 mode0。
            const float3 colour=qcm_layer_blend_unthresholded(accumulated.rgb,current.rgb,weights.x,colour_mode);
            accumulated=qcm_map6e91_fold0(accumulated,current,weights,true,current_ready);
            accumulated.rgb=colour;
        }else{
            accumulated=qcm_map6e91_fold0(accumulated,current,weights,colour_carried,current_ready);
        }
    }
    qcm_CharacterNormal normal=qcm_character_normal_frame(s.raw_world_normal,s.world_tangent.xyz,
        s.world_tangent.w,s.front_facing,params.prefix.y,accumulated.xy);
    a.material_valid=valid&&qcm_f323_layer_valid(accumulated)&&normal.computed==1u&&normal.issues==0u;
    if(a.material_valid){
        a.albedo=accumulated.rgb;
        a.reflectance=accumulated.s;a.smoothness=accumulated.g;
        a.occlusion=accumulated.o;a.normal=normal.value;
        // PS6E91 %2106 and PS010AC7 %2100 bypass the projected decal fold on C8.X29.
        if ((params.prefix.x & 0x20000000u) == 0u) {
            engine_map_decal_surface(s, a.albedo, a.normal, a.reflectance, a.smoothness, a.occlusion);
        }
    }
    // 已核 E 与 MFP 的作者倍率为零，真实源图绑定和有限输入按各自条件核验。
    // 侧向响应和 R78 预读沿实际作者输入准备，原生帧光与写入仍有独立来源。
    a.side.angular_diffuse_enabled=true;
    if(params.source_geometric_normal_filter!=0u){
        float scale=params.preview_normal_derivative_scale;
        float3 geometric=s.raw_world_normal*(s.front_facing?1.0:-1.0);
        float length_squared=dot(geometric,geometric);
        a.material_valid=a.material_valid&&qcm_character_finite(scale)&&scale>=0.0
            &&qcm_character_finite(length_squared)&&length_squared>0.0;
        a.geometric_roughness_filter=float4(geometric*rsqrt(length_squared),scale);
    }
    surface_lit_rgb_reflectance(a);
    return a;
}

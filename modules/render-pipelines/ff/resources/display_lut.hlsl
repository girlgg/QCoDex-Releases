// FF24 通用显示表的 SDR 分支。输入为线性 Rec.709，创作调色在 PQ / Rec.2020 域执行。
[[vk::binding(25,0), vk::image_format("rgba16f")]] RWTexture3D<float4> ff_output_lut;

float ff_scene_spline(float x) {
    // 两段二次 B 样条共享 18% 灰连接点，横轴以 2 为底，纵轴以 10 为底。
    const float knots[10] = {-4,-4,-3.15737653,-0.48525,1.84773242,
                             -0.71854824,2.0810306,3.6681242,4,4};
    float z = log2(max(x,5.96046e-8));
    bool low = z < -2.473931;
    float u = clamp(low ? z*0.2+3.494786 : z/6+0.412322,0,3);
    int i = min(2,int(u));
    float t = u-i;
    i += low ? 0 : 5;
    float3 weights = float3(0.5*(1-t)*(1-t),0.5+t-t*t,0.5*t*t);
    return exp2(3.3219281*dot(weights,float3(knots[i],knots[i+1],knots[i+2])));
}

float3 ff_rendering_transform(float3 rgb) {
    float3 ap0 = mul(float3x3(0.679086,0.157701,0.163213,
        0.0460019,0.859054,0.0949433,-0.00057392,0.0284678,0.972106),rgb);
    float high = max(ap0.r,max(ap0.g,ap0.b));
    float low = min(ap0.r,min(ap0.g,ap0.b));
    float sat = (max(high,1e-10)-max(low,1e-10))/max(high,0.01);
    float chroma = sqrt(max(0,dot(ap0,ap0-ap0.gbr)));
    float yc = (ap0.r+ap0.g+ap0.b+1.75*chroma)/3;
    float t = max(0,1-abs(2.5*(sat-0.4)));
    float glow = 0.025*(1+sign(sat-0.4)*(1-t*t));
    ap0 *= 1+glow*saturate(0.08/max(yc,1e-8)-0.5);
    // 红色修正的 B 样条支撑域为正负 67.5 度。
    float hue = high > low ? abs(degrees(atan2(1.73205081*(ap0.g-ap0.b),2*ap0.r-ap0.g-ap0.b))) : 0;
    float h = min(hue/33.75,2);
    float red = h < 1 ? 2.0/3-h*h+0.5*h*h*h : (2-h)*(2-h)*(2-h)/6;
    ap0.r += (0.03-ap0.r)*0.27*sat*red;
    float3 ap1 = max(0,mul(float3x3(1.45144,-0.236511,-0.214929,
        -0.0765538,1.17623,-0.099676,0.00831613,-0.00603245,0.997716),max(ap0,0)));
    ap1 = lerp(ap1,dot(ap1,float3(0.27223,0.67408,0.05369)).xxx,0.04);
    float3 rendered = float3(ff_scene_spline(ap1.r),ff_scene_spline(ap1.g),ff_scene_spline(ap1.b));
    float3 reference = mul(float3x3(0.695452,0.140679,0.163869,
        0.0447945,0.859671,0.0955343,-0.00552587,0.00402521,1.0015),rendered);
    return max(0,mul(float3x3(1.49041,-0.266171,-0.224239,
        -0.0801675,1.18217,-0.102,0.00322759,-0.0347765,1.03155),reference));
}

float3 ff_sdr(float3 rendered) {
    // 静态预览的有效白点由参考显示表中性轴反推，非显示器峰值。
    float3 scaled = rendered*0.003;
    float3 shoulder = select(scaled<0.15,scaled,1-0.85*exp((0.15-scaled)/0.85));
    const float3 luma = float3(0.2627,0.678,0.0593);
    float y = dot(scaled,luma);
    float mapped = dot(shoulder,luma);
    float3 color = scaled*(mapped/max(1e-10,y));
    const float3x3 to709 = float3x3(1.6605,-0.5877,-0.0728,-0.1246,1.133,-0.0084,-0.0182,-0.1006,1.1187);
    float3 output709 = mul(to709,color);
    float peak = max(output709.r,max(output709.g,output709.b));
    float gamut = mapped>=1 ? 0.5 : 0.5*max(0,peak-1)/max(1e-8,peak-mapped);
    float highlight = y<2.5 ? y*0.2 : 1-0.5*exp(1-0.4*y);
    float desaturate = max(gamut,0.88*highlight-0.08);
    return pow(saturate(lerp(output709,mapped.xxx,desaturate)),1.0/2.2);
}

[numthreads(4,4,4)]
void ff_generate_display(uint3 id : SV_DispatchThreadID) {
    float3 scene = exp2(float3(id)*(20.0/63)-10)-1.0/1024;
#ifdef FF_MAP_GRADE
    float3 rgb = map_grade_rec2020(scene);
#else
    float3 rgb = mul(float3x3(0.6274,0.3293,0.0433,0.0691,0.9195,0.0114,0.0164,0.088,0.8956),scene);
#endif
    float3 display = ff_sdr(ff_rendering_transform(rgb));
    ff_output_lut[id] = float4(round(display*1023)/1023,1);
}

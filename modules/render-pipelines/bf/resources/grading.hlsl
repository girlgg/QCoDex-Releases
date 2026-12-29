// 27309814。ColorCubeInterpolateCS 639、csGenerateForPost 654、FinalPostMainRc2 2043。
// 两个中间图集均为每通道 10 位。线性缓冲按 x 最快排列，避免依赖设备的三维存储图像格式。
float3 bfDecodeCct(float3 c) {
    return select(c > 0.155251145, exp2(c * 17.5200005 - 9.72000027), c * 0.0948745236 - 0.00691687781);
}

float3 bfEncodeCct(float3 x) {
    return select(x > 0.0078125, log2(max(x, 0.0078125)) * 0.0570776239 + 0.55479455, x * 10.5402374 + 0.072905533);
}

float3 bfToAp1(float3 rgb) {
    return mul(float3x3(0.613097012,0.339522988,0.0473789982,
        0.0701939985,0.916354001,0.013452,
        0.0206160005,0.109569997,0.869814992),rgb);
}

float3 bfFromAp1(float3 x) {
    return mul(float3x3(1.70485902,-0.621715009,-0.0832990035,
        -0.130078003,1.14073396,-0.0105600003,
        -0.0239640009,-0.128975004,1.15301299),x);
}

[[vk::binding(5,0)]] StructuredBuffer<uint> gradeInput;

float3 bfLoadCube(uint3 xyz, uint size) {
    uint word = gradeInput[xyz.x + size * (xyz.y + size * xyz.z)];
    return float3((word >> uint3(0,10,20)) & 1023u) / 1023.0;
}

float3 bfSampleCube(float3 encoded, uint size) {
    float3 coord = saturate(encoded) * (size - 1);
    uint3 a = (uint3)coord;
    uint3 b = min(a + 1, size - 1);
    float3 f = frac(coord);
    float3 low = lerp(lerp(bfLoadCube(a,size), bfLoadCube(uint3(b.x,a.yz),size), f.x),
        lerp(bfLoadCube(uint3(a.x,b.y,a.z),size), bfLoadCube(uint3(b.xy,a.z),size), f.x), f.y);
    float3 high = lerp(lerp(bfLoadCube(uint3(a.xy,b.z),size), bfLoadCube(uint3(b.x,a.y,b.z),size), f.x),
        lerp(bfLoadCube(uint3(a.x,b.yz),size), bfLoadCube(b,size), f.x), f.y);
    return lerp(low, high, f.z);
}

#ifdef BF_GENERATE_GRADE
[[vk::binding(6,0)]] RWStructuredBuffer<uint> gradeOutput;
cbuffer GradeParameters : register(b7) {
    float4 gradeGlobal;
    float4 gradeShadows;
    float4 gradeMidtones;
    float4 gradeHighlights;
};

void bfStoreCube(uint3 id, uint size, float3 rgb) {
    uint3 c = (uint3)round(saturate(rgb) * 1023);
    gradeOutput[id.x + size * (id.y + size * id.z)] = c.x | (c.y << 10) | (c.z << 20) | 0xc0000000u;
}

// 3a890b88 与 f042e610 共享 PQ 编码和色度分解。线性白点使用 100。
float3 bfToPQ(float3 x) {
    float3 p = pow(max(x,0)*.01,.159301758);
    return pow((18.8515625*p+.8359375)/(18.6875*p+1),78.84375);
}

float3 bfFromPQ(float3 x) {
    float3 inv = pow(x,.0126833133);
    return pow(max(inv-.8359375,0)/(18.8515625-18.6875*inv),6.27739477)*100;
}

float3 bfToICtCp(float3 rgb) {
    float3 xyz = mul(float3x3(.412391,.357584,.180481, .212639,.715169,.072192, .019331,.119195,.950532),rgb);
    float3 lms = mul(float3x3(.3592,.6976,-.0358, -.1922,1.1004,.0755, .007,.0749,.8434),xyz);
    return mul(float3x3(.5,.5,0, 1.61370003,-3.32340002,1.70969999,
        4.37799978,-4.24550009,-.132499993),bfToPQ(lms));
}

float3 bfFromICtCp(float3 c) {
    float3 shifted = c.x + mul(float3x2(.00860514585,.111035608,-.00860514585,-.111035608,.560048878,-.320637465), c.yz);
    float3 xyz = mul(float3x3(2.0701799,-1.3264569,.206616014,
        .364988251,.680467367,-.0454217531, -.049595542,-.0494211614,1.18799591),bfFromPQ(shifted));
    return mul(float3x3(3.2409699,-1.53738296,-.498611003,
        -.969244003,1.87596798,.0415549986, .0556299984,-.203977004,1.05697203),xyz);
}

float3 bfGradeChroma(float3 rgb) {
    float3 c = bfToICtCp(rgb*.01);
    c.yz *= clamp(gradeGlobal.w,0,2);
    return bfFromICtCp(c)*100;
}

// f042e610 %112..140。SDR 输出模式 0、默认显示映射版本 4 和单位补偿。
float3 bfDisplayCurve(float3 x) {
    const float ceiling = 222.860947;
    const float pivot = (1 + sqrt(1.3))*.5;
    const float knee = pivot / exp2(.257);
    const float scale = pivot / pow(ceiling / (ceiling + knee),1.1);
    float3 y = scale * pow(x/(knee+x),1.1);
    return y*y/(y+.075);
}

[[vk::binding(8,0), vk::image_format("r11g11b10f")]] RWTexture2D<float4> displayMap;

[numthreads(32,2,1)]
void bfGenerateDisplayMap(uint3 id : SV_DispatchThreadID) {
    float3 rgb = f16tof32(min(id*1024u,31743u));
    float3 ictcp = bfToICtCp(rgb);
    float l = bfFromPQ(ictcp.x.xxx).x;
    float mapped = bfToPQ(bfDisplayCurve(l.xxx)).x;
    float white = bfDisplayCurve(222.860947.xxx).x;
    float avg = dot(rgb,0.333299994.xxx);
    float gate = saturate(1-bfDisplayCurve(avg.xxx).x/white);
    float2 chroma = ictcp.yz*sqrt(gate*gate*(3-2*gate));
    float3 hue = bfFromICtCp(float3(mapped,chroma));
    float weight = saturate(8*ictcp.z)*saturate(mapped-max(0,ictcp.x-.8));
    displayMap[uint2(id.x, id.y+32*id.z)] = float4(max(lerp(hue,bfDisplayCurve(rgb),weight),0),1);
}

// 单个输入、TextureAsset +38 等于 1。原始 Load 路径沿 Y 轴翻转，不走曲线重采样。
[numthreads(33,3,1)]
void bfInterpolateCube(uint3 id : SV_DispatchThreadID) {
    float3 base = bfLoadCube(uint3(id.x,32-id.y,id.z),33);
    float3 adjusted = bfEncodeCct(bfToAp1(bfFromAp1(bfDecodeCct(base)) * gradeGlobal.xyz));
    float3 c = bfEncodeCct(bfToAp1(bfGradeChroma(bfFromAp1(bfDecodeCct(adjusted)))));
    float3 rgb = bfFromAp1(bfDecodeCct(c));
    float3 dark = bfEncodeCct(bfToAp1(rgb * gradeShadows.rgb));
    float3 mid = bfEncodeCct(bfToAp1(rgb * gradeMidtones.rgb));
    float3 light = bfEncodeCct(bfToAp1(rgb * gradeHighlights.rgb));
    float3 a = smoothstep(0,.413588464,c);
    float3 b = smoothstep(.413588464,1,c);
    bfStoreCube(id,33,(1-a)*dark + saturate(a-b)*mid + b*light);
}

// 08e9ad6f %218..343、502..543。位初值、三次牛顿修正和两次有理式修正。
float bfGradeRoot(float x) {
    if (x == 0) return 0;
    float y = sign(x) * asfloat(asuint(abs(x)) / 3u + 709967975u);
    [unroll] for (int i=0;i<3;++i) y = (2*y + x/(y*y)) * .333333343;
    [unroll] for (int j=0;j<2;++j) {
        float cube = y*y*y;
        y *= (cube + 2*x)/(2*cube + x);
    }
    return y;
}

static const float3x3 bfGradeRgb = float3x3(
    4.0767417,-3.3077116,.230969936,
    -1.26843798,2.60975742,-.341319382,
    -.00419608643,-.703418612,1.70761466);

// %344..543。由色相确定首个越界通道，再用该通道导数修正饱和度上限。
float2 bfGradeCusp(float2 hue, float3 slope) {
    float4 terms;
    float mixed;
    float3 w;
    if (dot(hue,float2(-1.88170326,-.809364915)) > 1) {
        terms = float4(1.19086277,1.76576734,.596626401,.755151987);
        mixed = .567712426;
        w = bfGradeRgb[0];
    } else if (dot(hue,float2(1.81444108,-1.19445276)) > 1) {
        terms = float4(.739565134,-.459544033,.0828542709,.125410706);
        mixed = .145032033;
        w = bfGradeRgb[1];
    } else {
        terms = float4(1.35733652,-.00915799011,-1.1513021,-.505596042);
        mixed = .00692166993;
        w = bfGradeRgb[2];
    }
    float s = terms.x + terms.z*hue.y + hue.x*(terms.y+terms.w*hue.x+mixed*hue.y);
    float3 a = 1 + s*slope;
    float f = dot(w,a*a*a);
    float d = 3 * dot(w,slope*a*a);
    s -= d*f / (d*d - 3*f*dot(w,slope*slope*a));
    a = 1 + s*slope;
    float3 rgb = mul(bfGradeRgb,a*a*a);
    float l = bfGradeRoot(1/max(rgb.x,max(rgb.y,rgb.z)));
    return float2(l,l*s);
}

float3 bfGradeGamut(float3 rgb) {
    float3 scaled = rgb*.00448710285;
    if (all(scaled > 0) && all(scaled < 1)) return scaled;
    float3 v = mul(float3x3(.00184968009,.00240657921,.000230843463,
        .000950832793,.00305436878,.000481901196,
        .000396222225,.00126410148,.00282677938),rgb);
    float3 lab = mul(float3x3(.210454255,.793617785,-.00407204684,
        1.9779985,-2.42859221,.45059371,
        .0259040371,.782771766,-.808675766),float3(bfGradeRoot(v.x),bfGradeRoot(v.y),bfGradeRoot(v.z)));
    float c = max(1e-5,length(lab.yz));
    float2 hue = lab.yz/c;
    float delta = lab.x-.5;
    float e = .5+.05*c+abs(delta);
    float l0 = .5*(1+sign(delta)*(e-sqrt(e*e-2*abs(delta))));
    float3 slope = mul(float3x2(.396337777,.215803757,-.105561346,-.0638541728,-.0894841775,-1.29148555),hue);
    float2 cusp = bfGradeCusp(hue,slope);
    float dl = lab.x-l0;
    float t;
    // %544..682。下半部直接求交，上半部取三个通道中最先命中者。
    if (cusp.y*dl <= (cusp.x-l0)*c) {
        t = cusp.y*l0 / (cusp.x*c - cusp.y*dl);
    } else {
        t = cusp.y*(l0-1) / ((cusp.x-1)*c - cusp.y*dl);
        float3 ds = dl+c*slope;
        float3 a = lerp(l0,lab.x,t)+t*c*slope;
        float3 f = mul(bfGradeRgb,a*a*a)-1;
        float3 d = mul(bfGradeRgb,3*ds*a*a);
        float3 d2 = mul(bfGradeRgb,6*ds*ds*a);
        float3 u = d/(d*d-.5*f*d2);
        float3 dt = select(u >= 0,-f*u,3.40282347e38);
        t += min(dt.x,min(dt.y,dt.z));
    }
    float3 a = lerp(l0,lab.x,t)+t*c*slope;
    return mul(bfGradeRgb,a*a*a);
}

// 08e9ad6f %8..145、%724..759。无白平衡覆盖，首张图集有效。
[numthreads(32,2,1)]
void bfGenerateForPost(uint3 id : SV_DispatchThreadID) {
    float3 x = id;
    float3 linearValue = select(x/31 > .155251145,exp2(x*.565161288-9.72000027),x*.00306046847-.00691687781);
    float3 graded = bfSampleCube(bfEncodeCct(linearValue),33);
    float3 mapped = bfGradeGamut(bfFromAp1(bfDecodeCct(graded)));
    bfStoreCube(id,32,bfEncodeCct(mapped*222.860947));
}
#else

[[vk::binding(8,0)]] Texture2D<float4> displayMap;

// edf780d5 %23..53。以半浮点位模式查表，切片内按纹素中心过滤。
float3 bfDisplayMap(float3 rgb, SamplerState clampSampler) {
    float3 coord = min(31, f32tof16(clamp(rgb,0,65504))*(32.0/32767.0));
    float2 uv = (coord.xy+.5)/float2(32,1024);
    float z = floor(coord.z);
    float3 lo = displayMap.SampleLevel(clampSampler,uv+float2(0,z/32),0).rgb;
    float3 hi = displayMap.SampleLevel(clampSampler,uv+float2(0,min(z+1,31)/32),0).rgb;
    return lerp(lo,hi,frac(coord.z));
}

// 01f50213 %465..556。lutFilter=0 的单目标排列。
float3 bfFinalGrade(float3 rgb) {
    float3 encoded = bfEncodeCct(max(bfToAp1(rgb),0));
    return max(bfDecodeCct(bfSampleCube(encoded,32)),0);
}
#endif

// 27309814，0c662e7f、6bebb7f4、0a8565d9。位置先在局部空间弯曲和旋转，随后四权重蒙皮。
[[vk::binding(0,1)]] cbuffer BfBlades {
    uint4 surface_words[22];
    uint4 collection_words[33];
    uint4 blade_words[34];
    uint4 motion_words;
    float2 detail_uv_scale;
    uint draw_flags;
};
[[vk::binding(1,1)]] Texture2D<float4> patternMap;
[[vk::binding(2,1)]] SamplerState bladeSampler;
[[vk::binding(3,1)]] Texture2D<float4> grainB;
[[vk::binding(5,1)]] Texture2D<float4> grainA;
[[vk::binding(7,1)]] Texture2D<float4> controlsMap;
[[vk::binding(9,1)]] Texture2D<float4> normalMetalMap;
[[vk::binding(11,1)]] Texture2D<float4> albedoGlossMap;
[[vk::binding(13,1)]] Texture2D<float4> dustMap;
[[vk::binding(15,1)]] Texture2D<float4> rainMap;
[[vk::binding(17,1)]] Texture2D<float4> wetMap;
[[vk::binding(19,1)]] Texture2D<float4> streakMap;

uint bladeWord(uint offset) {
    return blade_words[offset / 16][(offset / 4) & 3];
}
float bladeScalar(uint offset) {
    return asfloat(bladeWord(offset));
}
float3 bladeColor(uint offset) {
    return float3(bladeScalar(offset),bladeScalar(offset+4),bladeScalar(offset+8));
}

struct BfBladeVertex {
    float4 color : TEXCOORD0;
    float4 uv : TEXCOORD1;
    float4 world : TEXCOORD2;
    float3 rowX : TEXCOORD3;
    float3 rowY : TEXCOORD4;
    float3 rowZ : TEXCOORD5;
    float3 source : TEXCOORD6;
    nointerpolation uint selector : TEXCOORD7;
    float4 clip : SV_Position;
};

float3 bladePosition(float3 local, float2 channels, float bend, float rotation, out float3x3 twist) {
    float3 center = asfloat(surface_words[15].yzw);
    float3 delta = local - center;
    float r = length(delta.xz);
    float weight = lerp(r,2,(1 - asfloat(surface_words[16].w)) * bend);
    center.y += r * weight * (2 * saturate(bend) - 1) * asfloat(surface_words[18].x);
    float tilt = radians(asfloat(surface_words[16].x));
    float3 axis = surface_words[17].y ? float3(-sin(tilt),cos(tilt),0) : float3(0,cos(tilt),sin(tilt));
    // 原程序对扇区号只做有序数判断。有限输入下它不改变角度，G 通道决定方向。
    float angle = surface_words[17].x ? rotation * asfloat(surface_words[18].y) * (1 - channels.x) : 0;
    twist = bfRotorMatrix(axis, radians(channels.y > 0.5 ? angle : -angle));
    return center + mul(twist,delta);
}

BfBladeVertex skinBlade(BfVertex input) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint at = bfInstanceAddress(index);
    uint base = bfTransformBase(at,false,0);
    BfSkin skin = bfSkinInputs(at,input.vertex,10,12);
    BfBladeVertex v;
    uint narrow = input.vertex * 4;
    float3 local = bfSkinPosition(at,input.vertex);
    v.color = float4((streams.Load(bfStreamOffset(at,9)+narrow) >> uint4(0,8,16,24)) & 255) / 255;
    float3x3 twist;
    float3 moved = bladePosition(local,v.color.xy,bladeScalar(116),bladeScalar(396),twist);
    float3 normal = bfHalf4(bfStreamOffset(at,2)+2*narrow).xyz;
    float4 tangent = bfHalf4(bfStreamOffset(at,3)+2*narrow);
    float3 t = mul(twist,bfSkinDirection(skin,base,-tangent.xyz));
    float3 b = mul(twist,bfSkinDirection(skin,base,tangent.w*cross(normal,-tangent.xyz)));
    float3 n = mul(twist,bfSkinDirection(skin,base,normal));
    v.rowX = float3(t.x,b.x,n.x);
    v.rowY = float3(t.y,b.y,n.y);
    v.rowZ = float3(t.z,b.z,n.z);
    v.source = float3(normal.y,local.y, lerp(1, surface_words[18].z ? v.color.r : v.color.a, saturate(bladeScalar(396)*3)));
    v.world = float4(bfSkinRelative(skin,base,moved,0),float(v.color.g > 0.5));
    v.clip = bfRotorClip(bfSkinPoint(skin,base,moved));
    v.uv = float4(bfHalf2(streams.Load(bfStreamOffset(at,4)+narrow)),bfHalf2(streams.Load(bfStreamOffset(at,5)+narrow)));
    v.selector = streams.Load(bfStreamOffset(at,15)+narrow) & 255;
    return v;
}

BfMotionOutput bladeMotion(BfVertex input) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint at = bfInstanceAddress(index);
    uint base = bfTransformBase(at,false,0);
    uint prior = bfTransformBase(at,true,frameTag);
    float3 local = bfSkinPosition(at,input.vertex);
    float2 channels = float2((streams.Load(bfStreamOffset(at,9)+input.vertex*4) >> uint2(0,8)) & 255) / 255;
    BfSkin skin = bfSkinInputs(at,input.vertex,10,12);
    float3x3 twist;
    float3 current = bladePosition(local,channels,bladeScalar(116),bladeScalar(396),twist);
    float3 previous = bladePosition(local,channels,asfloat(motion_words.x),asfloat(motion_words.y),twist);
    float3 a = bfSkinRelative(skin,base,current,eye);
    float3 b = bfSkinRelative(skin,prior,previous,previousEye);
    BfMotionOutput v;
    v.current = float3(bfProjectRow(clipX,a),bfProjectRow(clipY,a),bfProjectRow(clipW,a));
    v.previous = float3(bfProjectRow(previousX,b),bfProjectRow(previousY,b),bfProjectRow(previousW,b));
    v.clip = bfRotorClip(bfSkinPoint(skin,base,current));
    return v;
}


// 61cf170e %62..412。分区门限与车身相同，实例表和有效贴图集合不同。
BfGBuffer bladeGBuffer(BfBladeVertex v) {
    uint region = v.color.x < 0.625 ? 0 : v.color.x < 0.75 ? 1 : v.color.x < 0.875 ? 2 : 3;
    bool first = v.color.a > 0.5;
    float secondary = first ? 0 : 1;
    uint4 location = region == 0 ? uint4(428,128,200,120) : region == 1 ? uint4(292,172,404,88)
        : region == 2 ? uint4(296,424,112,448) : uint4(272,444,108,252);
    uint4 colors = region == 0 ? uint4(180,492,236,532) : region == 1 ? uint4(92,468,520,68)
        : region == 2 ? uint4(280,480,140,8) : uint4(224,456,256,408);
    uint4 levels = region == 0 ? uint4(392,316,220,504) : region == 1 ? uint4(164,84,204,32)
        : region == 2 ? uint4(420,52,216,208) : uint4(176,80,136,132);
    float gate = bladeScalar(uint4(300,400,308,196)[region]);
    float2 uv = v.uv.xy;
    float2 base = surface_words[19].w ? v.uv.zw : uv;
    float2 detail = v.uv.zw * asfloat(surface_words[16].yz);
    float4 albedo = albedoGlossMap.SampleBias(bladeSampler,base,mipBias);
    float4 nmt = normalMetalMap.SampleBias(bladeSampler,base,mipBias);
    float4 pattern = patternMap.SampleBias(bladeSampler,detail*bladeScalar(124),mipBias);
    bool activeRegion = bladeWord(location.x)!=0;
    float enabled = float(activeRegion && all(bladeColor(152)==0));
    float gain = bladeScalar(location.w);
    float amount = bladeScalar(location.z);
    bool metalPattern = bladeWord(276)!=0;
    bool glossPattern = bladeWord(60)!=0;
    float alpha = metalPattern || glossPattern ? 1 : pattern.a;
    float threshold = bladeScalar(location.y)*1.96;
    float lo = saturate(threshold - 0.981);
    float w = saturate((nmt.a-lo)/(saturate(threshold+0.0199999809)-lo));
    float coverage = saturate(enabled*w*float(amount<=0.99));
    float mask = saturate(float(nmt.a>0)*amount*enabled*w);
    uint index = min(v.selector,7u);
    bool grain = v.selector<2 && surface_words[index].x;
    float2 tiled = detail*asfloat(surface_words[index+8].x);
    float4 a = grainA.SampleBias(bladeSampler,tiled,mipBias);
    float4 b = grainB.SampleBias(bladeSampler,tiled,mipBias);
    float4 layer = v.selector==0 ? a:b;
    float4 control = controlsMap.SampleBias(bladeSampler,uv,mipBias);
    if(surface_words[20].y) {
        float4 edges = float4(asfloat(surface_words[18].w),asfloat(surface_words[19].xyz));
        control.rgb = 1-float3(float(v.source.y>0),smoothstep(edges.x,edges.z,v.source.y),smoothstep(edges.y,edges.w,v.source.y));
    }
    float width = bladeScalar(104);
    float green = abs(width)>1.52587891e-5 ? saturate((control.g-1+width)/width):0;
    bool gated = bladeWord(248)!=0;
    float red = vehicleRamp(control.r,bladeScalar(24))*(first ? (activeRegion ? gate:bladeScalar(28)):1);
    if(gated) {
        red *= w * float(activeRegion);
    }

    // %413..569，积尘与降雨分开计算，底色和光泽使用不同混合顺序。
    float dust = bladeScalar(168);
    float hit = max(max(bladeScalar(452),bladeScalar(268)),max(bladeScalar(20),bladeScalar(304)));
    float extra = surface_words[20].z ? (control.a*0.25-0.125)*(dust+hit)*saturate(v.source.x):0;
    float dirt = max(extra,saturate(control.b+(1-control.a)*0.5)*dust)*dustMap.SampleBias(bladeSampler,detail*2,mipBias).r;
    float wetMask = wetMap.SampleBias(bladeSampler,detail*4.8,mipBias).r;
    bool rain = collection_words[0].y!=0;
    float wet = 1-smoothstep(0,1,(max(v.source.y,0)+0.1+asfloat(surface_words[21].x)-bladeScalar(4))*10);
    float strength = rain ? 1:wet;
    float puddle = vehicleRamp(wetMask,strength);
    float4 drops = rainMap.SampleBias(bladeSampler,detail*32,mipBias);
    float pulse = rain ? 1-saturate(frac(drops.b+phase*0.1)*6-1):float(drops.b>=1.01-wet*0.25);
    float3x3 frame = float3x3(v.rowX,v.rowY,v.rowZ);
    float up = normalize(float3(v.rowX.z,v.rowY.z,v.rowZ.z)).y;
    float facing = saturate(1+up);
    float speckle = saturate(drops.a*1.2-0.1)*float(control.a>=0.572)*pulse*facing;
    float4 flowMap = streakMap.SampleBias(bladeSampler,detail*8,mipBias);
    float flow=0;
    if(surface_words[20].w) {
        float q = 1-frac(flowMap.b*0.955739975-phase*0.15);
        flow = flowMap.a*(1-saturate(q*4-1))*saturate((0.100000024-up)*9.99999809)*facing*strength;
    }
    float water = saturate(max(puddle,max(speckle,flow)));
    bool tint = surface_words[20].x==0;
    float gloss = lerp(albedo.a,vehicleOverlay(albedo.a,bladeScalar(48)*(glossPattern?pattern.a:1)),coverage*alpha);
    float g = bladeScalar(first ? levels.y : levels.x);
    g += (g*albedo.a-g)*0.1*saturate(g*2-1);
    gloss = lerp(gloss,vehicleOverlay(gloss,g),mask);
    if(grain) {
        gloss *= 2*layer.a;
    }
    if(tint) {
        gloss = lerp(lerp(gloss,bladeScalar(0),green),bladeScalar(first?64:212),red);
    }
    gloss = lerp(gloss*(1-dirt),saturate(wetMask*0.1+0.9),puddle);
    gloss = saturate(saturate(max(gloss,max(speckle,flow)))*v.source.z);
    float2 normalUV = grain ? saturate(layer.xy)*0.15625+0.421875:0.5;
    normalUV = lerp(lerp(normalUV,drops.xy,speckle),flowMap.xy,flow);
    float3 n = mul(frame,bfProjectedNormal(nmt.xy));
    n = normalize(bfDerivativeNormal(ddx_coarse(v.world.xyz),ddy_coarse(v.world.xyz),
        ddx_coarse(v.uv.zw),ddy_coarse(v.uv.zw),n,bfProjectedNormal(normalUV)));

    // %821..1045
    float3 color = lerp(albedo.rgb,(gain*albedo.b).xxx,saturate(nmt.a*50)*float(gain>=0.001)*enabled);
    color = lerp(color,pattern.rgb,coverage*saturate(alpha));
    color = lerp(color,bladeColor(first?colors.x:colors.y),mask);
    if(grain) {
        color *= 2*layer.b;
    }
    if(tint) {
        color = lerp(color,bladeColor(432),green);
        color = lerp(color,bladeColor(activeRegion?(first?colors.z:colors.w):(first?36:508)),red);
    }
    color = lerp(color,lerp(bfGlobalTint(collection_words[3].xyz),asfloat(collection_words[6].yzw),max(bladeScalar(320),0)),dirt);
    color = lerp(color,color*(asfloat(collection_words[0].w)+0.2),water);
    if(surface_words[21].y || bladeWord(192)) {
        color = surface_words[21].y ? v.world.www : nmt.aaa;
    }
    float metal = lerp(nmt.b,bladeScalar(56)*(metalPattern?pattern.a:1),coverage*saturate(alpha));
    float m = bladeScalar(first?levels.w:levels.z);
    metal = lerp(metal,first?m:saturate(2*m-1+nmt.b),mask);
    if(tint) {
        metal += red*(activeRegion && gated ? float(m>=0.01):secondary);
    }
    return bfProjectedOutput(n,normalize(eye-v.world.xyz),float4(color,gloss),saturate(0.5-0.144*water),
        saturate(metal),saturate(control.a),1);
}

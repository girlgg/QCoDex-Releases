// 27309814 ee6f1faf，直接流、模式零。实例表只收录当前仍存活的槽。
[[vk::binding(0,0)]] ByteAddressBuffer sectionData;
[[vk::binding(1,0)]] ByteAddressBuffer properties;
[[vk::binding(2,0)]] ByteAddressBuffer particles;
[[vk::binding(3,0)]] ByteAddressBuffer instances;
cbuffer VolumeView : register(b4) {
    float4 camera[102];
};
[[vk::binding(5,0)]] Texture2D<float> sceneDepth;
[[vk::binding(6,0)]] Texture2D<float> normalBasis;
[[vk::binding(7,0)]] Texture2D<float4> linearNormal;
[[vk::binding(8,0)]] Texture2D<float4> maskMap;
[[vk::binding(9,0)]] SamplerState linearWrap;

struct VolumeVertex {
    float4 position : SV_Position;
    float3 local : TEXCOORD0;
    float3 eye : TEXCOORD1;
    float3 axis : TEXCOORD2;
    float fade : TEXCOORD3;
};

struct VolumeRadiance {
    float4 position : SV_Position;
    float3 local : TEXCOORD0;
    float3 eye : TEXCOORD1;
    float3 factors : TEXCOORD2;
    float3 motion : TEXCOORD3;
    float2 extent : TEXCOORD4;
};

VolumeVertex volumeBox(uint id, uint instance, bool additive, out VolumeRadiance light) {
    light = (VolumeRadiance)0;
    uint key = instances.Load(instance * 4);
    uint record = (key >> 20) * 1632;
    uint slot = properties.Load(record + 368) + (key & 0xfffff);
    uint capacity = properties.Load(record + 376);
    if (slot >= capacity) {
        slot -= capacity;
    }
    uint at = properties.Load(record + 400) + slot * 72;
    float3 x = asfloat(particles.Load3(at));
    float3 y = asfloat(particles.Load3(at + 16));
    float3 z = asfloat(particles.Load3(at + 32));
    float4 center = asfloat(particles.Load4(at + 48));
    float3 size = float3(length(x), length(y), length(z));
    VolumeVertex o = (VolumeVertex)0;
    if (center.w <= 0 || any(size < 0.00002)) {
        o.position = float4(0,0,-1,1);
        light.position = o.position;
        return o;
    }
    uint vertex = sectionData.Load(232 + sectionData.Load(8)*12 + id*4);
    float3 local = asfloat(sectionData.Load3(232 + vertex*12));
    float3x3 axes = float3x3(x/size.x,y/size.y,z/size.z);
    float3 offset = center.xyz - camera[99].xyz;
    o.eye = mul(axes, -offset) / size;
    o.axis = axes[1];
    o.fade = f16tof32(particles.Load(at + 68) >> 16);
    float4 projection = camera[94];
    float nearPlane = projection.x/(1-projection.y) + 0.001;
    float2 halfView = float2(rcp(length(camera[88].xyz)*projection.w),projection.z);
    float3 relative;
    if (any(abs(o.eye) > 1 + nearPlane*length(float3(halfView,1))/size)) {
        if (local.y < 0) {
            local.xz *= asfloat(sectionData.Load2(additive ? 104 : 56));
        }
        relative = offset + x*local.x + y*local.y + z*local.z;
        o.local = local;
    } else {
        relative = nearPlane*(1.01*(camera[14].xyz*halfView.x*local.x +
            camera[15].xyz*halfView.y*local.y) + normalize(camera[91].xyz)*local.z);
        o.local = o.eye + mul(axes, relative)/size;
    }
    float4 p = float4(relative,1);
    o.position = float4(dot(camera[88],p), dot(camera[89],p), dot(camera[90],p), dot(camera[91],p));
    light.position = o.position;
    light.local = o.local;
    light.eye = o.eye;
    uint2 tail = particles.Load2(at + 64);
    light.factors = f16tof32(uint3(tail.x & 65535, tail.x >> 16, tail.y & 65535));
    light.motion = asfloat(uint3(particles.Load(at + 12),particles.Load(at + 28),particles.Load(at + 44)));
    light.extent = size.zx;
    return o;
}

VolumeVertex volumeVertex(uint id : SV_VertexID, uint instance : SV_InstanceID) {
    VolumeRadiance unused;
    return volumeBox(id,instance,false,unused);
}

VolumeRadiance volumeLightVertex(uint id : SV_VertexID, uint instance : SV_InstanceID) {
    VolumeRadiance light;
    volumeBox(id,instance,true,light);
    return light;
}

struct VolumeOutput {
    float4 primary : SV_Target0;
    float4 color : SV_Target1;
    float4 attributes : SV_Target2;
};

// 9d235168，贴花前冻结的法线和主轴编号分别来自 t88 和 t64。
float3 volumePoint(float4 position, float3 eye, float3 local) {
    int3 pixel = int3(position.xy,0);
    float4 projection = camera[94];
    float inverseDepth = (sceneDepth.Load(pixel)-projection.y)/projection.x;
    // Vulkan 的片元 w 为 1/clip.w。先换算盒面的原生距离，再用场景距离与盒面距离之比沿射线投影。
    float boxDepth = projection.w / position.w;
    float3 p = eye + (local-eye)/(inverseDepth*boxDepth);
    clip(1-abs(p));
    return p;
}

VolumeOutput volumeSurface(VolumeVertex input) {
    int3 pixel = int3(input.position.xy,0);
    float3 p = volumePoint(input.position,input.eye,input.local);
    float mask = maskMap.Sample(linearWrap,0.5+0.5*float2(-p.z,p.x)).r;
    float3 normal = 2*linearNormal.Load(pixel).xyz-1;
    float4 a = asfloat(sectionData.Load4(40));
    float4 b = asfloat(sectionData.Load4(56));
    float4 c = asfloat(sectionData.Load4(72));
    float4 d = asfloat(sectionData.Load4(88));
    float3 rgb = saturate(a.rgb*lerp(b.z,b.w,mask));
    float opacity = saturate(saturate((mask-c.z)/(c.w-c.z))*input.fade*
        (1-smoothstep(0.5,1,abs(p.y)))*(c.x*abs(dot(normal,input.axis))-c.y));
    uint face = uint(normalBasis.Load(pixel)*6+0.5);
    float side = (face&1) ? -1 : 1;
    float scalar = 0.5-side*(saturate(d.x)*0.498046875+0.0014662756584584713);
    VolumeOutput o;
    o.primary = float4(0,0,scalar*opacity,opacity);
    o.color = float4(rgb*opacity,opacity);
    o.attributes = float4(0,0,0,opacity);
    return o;
}

[[vk::binding(10,0)]] Texture2D<float4> spectrum;
[[vk::binding(11,0)]] Texture2D<float4> detail;
[[vk::binding(12,0)]] Texture2D<float4> distortion;
[[vk::binding(13,0)]] Texture2D<float4> pattern;
[[vk::binding(14,0)]] SamplerState clampU;

// c7bebcd0、768b0a53。加法阶段使用遮罩绿通道和局部导数，不读取冻结法线。
float4 volumeLight(VolumeRadiance input) : SV_Target0 {
    float3 p = volumePoint(input.position,input.eye,input.local);
    float4 a = asfloat(sectionData.Load4(104));
    float4 b = asfloat(sectionData.Load4(120));
    float4 c = asfloat(sectionData.Load4(136));
    float4 d = asfloat(sectionData.Load4(152));
    float4 effects = asfloat(sectionData.Load4(184));
    float mask = maskMap.Sample(linearWrap,0.5+0.5*float2(-p.z,p.x)).g;
    float coverage = saturate(mask-dot(p.zx,p.zx)*input.factors.z*d.y);
    float slope = abs(normalize(cross(ddy_coarse(p),ddx_coarse(p))).y);
    float angle = saturate(a.z*slope-a.w);
    float2 uv = 0.25*input.extent*input.factors.y*p.zx*b.zw;
    float sine, cosine;
    sincos(input.motion.x+3.665191411972046,sine,cosine);
    uv = float2(uv.x*cosine-uv.y*sine,uv.y*cosine+uv.x*sine);
    float2 time = camera[96].y*input.motion.yz;
    float2 q = uv + d.w*distortion.Sample(linearWrap,uv*c.xy+time.x*c.zw).rg;
    float noise = b.x*pattern.Sample(linearWrap,q).r +
        b.y*detail.Sample(linearWrap,8*q-time.y*float2(0.125,0.25)).r +
        detail.Sample(linearWrap,5*q+time.y*float2(0.5,0.125)).r;
    float signal = (1-smoothstep(0.5,1,abs(p.y)))*input.factors.x*coverage*angle*noise*effects.w;
    float squared = (signal*10000)*(signal*10000);
    float energy = d.z < 0.5 ? squared*squared*5.670372971e-8 : signal;
    float3 rgb = spectrum.Sample(clampU,float2(signal,d.z)).rgb;
    return float4(energy*camera[101].w*effects.rgb*rgb,0);
}

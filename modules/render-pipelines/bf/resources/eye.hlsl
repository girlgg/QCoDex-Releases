// 5ce62fc7、891adcc7。索引按图元传递，权重与方向按片元插值。
[[vk::binding(0, 1)]] cbuffer BfEye {
    uint4 surface_words[3];
    uint4 instance_words[10];
    uint draw_flags;
};
[[vk::binding(2, 1)]] SamplerState eyeSampler;
[[vk::binding(1, 1)]] Texture2D<float4> tex32;
[[vk::binding(3, 1)]] TextureCube<float4> tex33;
[[vk::binding(5, 1)]] Texture2D<float4> tex34;
[[vk::binding(7, 1)]] Texture2D<float4> tex35;
[[vk::binding(9, 1)]] Texture2D<float4> tex36;
[[vk::binding(11, 1)]] Texture2D<float4> tex37;
[[vk::binding(13, 1)]] Texture2D<float4> tex38;
[[vk::binding(15, 1)]] Texture2D<float4> tex39;
[[vk::binding(17, 1)]] Texture2D<float4> tex40;

#ifdef BF_PRE_SKIN
BfEyeVertex rigidEyeVertex(BfVertex input) {
    return preSkinEyeInput(preSkinVertex(input,160,68,true));
}
BfFaceTargets rigidEyeGBuffer(BfEyeVertex v) {
#else
BfEyeVertex eyeVertex(BfVertex input) {
    return bfEyeVertex(input, 160, 68);
}

BfFaceTargets eyeGBuffer(BfEyeVertex v) {
#endif
    uint p = v.address;
    float4 c0 = asfloat(surface_words[0]);
    float4 c1 = asfloat(surface_words[1]);
    float4 c2 = asfloat(surface_words[2]);
    float4 spotParams = asfloat(instanceRecords.Load4(p));
    bool detailed = asint(instanceRecords.Load(p + 16)) < 1;
    uint base = bfTransformBase(p + 68, false, 0);
#ifdef BF_PRE_SKIN
    float3x3 rotation = (float3x3)bfObject(base);
    float scale = length(float3(rotation[0].x, rotation[1].x, rotation[2].x));
    float3 axis = normalize(mul(rotation,v.normal));
#else
    float scale = length(float3(transforms[base + 2].x, transforms[base + 3].x, transforms[base + 4].x));
    BfSkin skin;
    skin.joints = v.joints;
    skin.weights = v.weights;
    float3 axis = bfSkinDirection(skin, base, v.normal);
#endif
    float3x3 basis = float3x3(v.rowX, v.rowY, v.rowZ);
    float3 front = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
    float3 view = normalize(eye - v.world);
    float2 uv = v.uv.xy;
    float3 n = bfEyeNormal(basis, tex36.SampleBias(eyeSampler, uv, mipBias).rg);
    float3 a = mul(basis, 2 * tex35.SampleBias(eyeSampler, uv, mipBias).rgb - 1);
    float3 b = cross(a, n);
    float3 offset = axis * (0.003135 * (1 - tex34.SampleBias(eyeSampler, uv, mipBias).r) * scale);
    float d = dot(-view, axis);
    const float eta = 0.7407407165;
    float3 ray = (-eta * d - sqrt(1 - 0.548696816 * (1 - d * d))) * axis - eta * view;
    float3 hit = offset + ray * (dot(-0.0005 * n - offset, n) / dot(ray, n));
    float2 pupil = saturate(v.uv.zw + (66 / scale) * float2(dot(a, hit), dot(b, hit))) - 0.5;
    float size = saturate(asfloat(instanceRecords.Load(p + 52))) - 0.5;
    float2 irisUV = bfPupilUV(pupil, size);
    float4 iris = tex32.SampleBias(eyeSampler, irisUV, mipBias);
    float3 mask = tex37.SampleBias(eyeSampler, uv, mipBias).rgb;
    float gloss;
    float3 normal = bfCorneaNormal(basis, front, mask, iris, detailed, c0.w, gloss);
    float3 irisColor = instanceRecords.Load(p + 20) != 0
        ? tex38.SampleBias(eyeSampler, detailed ? irisUV : v.uv.zw, mipBias).rgb
        : asfloat(instanceRecords.Load3(p + 24)) * iris.b * lerp(1, iris.a, c1.w);
    float4 sclera = tex40.SampleBias(eyeSampler, uv, mipBias);
    float2 factors = asfloat(instanceRecords.Load2(p + 152));
    float3 color = bfSclera(sclera, factors, c1.z, c0.rgb, irisColor, mask);
    float4 response = asfloat(instanceRecords.Load4(p + 36));
    float env = response.x * saturate(pow(tex33.SampleBias(eyeSampler, reflect(-view, front), mipBias).r, 2 * response.y));
    float3 u = view + float3(spotParams.zy, 0);
    u = any(u != 0) ? normalize(u) : 0;
    float s = 0.1 * (1 - response.w);
    float spot = saturate(spotParams.w * pow(saturate((dot(front, u) - 0.9 - s) / (0.1 - s)), 2 * spotParams.x));
    color += asfloat(instanceRecords.Load3(p + 56)) * saturate(spot + env);
    float3 secondary = detailed ? bfEyeNormal(basis, tex39.SampleBias(eyeSampler, uv, mipBias).rg) : front;
    float3 light = surface_words[2].x != 0 ? characterLight.xyz : asfloat(instanceRecords.Load3(p + 136));
    float2 projection = mul(light, basis).xy;
    projection = any(projection != 0) ? normalize(projection) : 0;
    float2 delta = uv - 0.5 + c2.y * float2(projection.x, -projection.y);
    float t = saturate((dot(delta, delta) - c1.y) / -c1.y);
    float profile = lerp(0.1, c1.x, t * t * (3 - 2 * t));
    float transmission = saturate(1 - asfloat(instanceRecords.Load(p + 148)) * lerp(profile, 0.2, mask.b));
    float packed = (32 + 31 * saturate(response.z * lerp(c2.z, c2.w, mask.b))) / 255;
    return bfFaceSurface(normal, gloss, color, 1, view, float3(packed, transmission, 0.5), secondary, 230, 59008, 255);
}

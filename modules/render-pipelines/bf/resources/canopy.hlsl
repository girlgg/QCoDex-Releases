// 27309814，f3d5ae47 / 816631eb。屏幕径向权重与局部法线决定扰动和透射。
struct BfCanopyParameters {
    uint4 surface_words[4];
    uint4 collection_words[33];
    float grime_uv_scale;
    uint draw_flags;
};
[[vk::binding(0,1)]] ConstantBuffer<BfCanopyParameters> params;
[[vk::binding(1,1)]] Texture2D<float4> filmMap;
[[vk::binding(2,1)]] SamplerState canopySampler;
[[vk::binding(3,1)]] Texture2D<float4> dropsMap;
[[vk::binding(5,1)]] Texture2D<float4> grimeMap;
[[vk::binding(7,1)]] Texture2D<float4> maskMap;

struct BfCanopyVertex {
    float4 uv : TEXCOORD0;
    float3 world : TEXCOORD1;
    float2 localNormal : TEXCOORD2;
    float3 tangent : TEXCOORD3;
    float3 bitangent : TEXCOORD4;
    float3 axis : TEXCOORD5;
    float4 clip : SV_Position;
};

BfCanopyVertex skinCanopy(BfVertex input) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint at = bfInstanceAddress(index);
    uint base = bfTransformBase(at, false, 0);
    uint narrow = input.vertex * 4;
    BfSkin skin = bfSkinInputs(at, input.vertex, 10, 12);
    float3 local = bfSkinPosition(at, input.vertex);
    float3 n = bfHalf4(bfStreamOffset(at, 2) + narrow * 2).xyz;
    float4 t = bfHalf4(bfStreamOffset(at, 3) + narrow * 2);
    BfCanopyVertex v;
    v.localNormal = n.yz;
    v.world = bfSkinRelative(skin, base, local, 0);
    v.tangent = bfSkinDirection(skin, base, -t.xyz);
    v.bitangent = bfSkinDirection(skin, base, t.w * cross(n, -t.xyz));
    v.axis = bfSkinDirection(skin, base, n);
    v.uv = float4(bfHalf2(streams.Load(bfStreamOffset(at, 4) + narrow)),
        bfHalf2(streams.Load(bfStreamOffset(at, 5) + narrow)));
    precise float3 relative = bfSkinPoint(skin, base, local) - eye;
    v.clip = float4(bfProjectRow(clipX, relative), bfProjectRow(clipY, relative),
        bfProjectRow(clipZ, relative), bfProjectRow(clipW, relative));
    return v;
}

BfGlassSources canopyForward(BfCanopyVertex v) {
    float4 transform = asfloat(params.surface_words[0]);
    float4 film = asfloat(params.surface_words[1]);
    float4 controls = asfloat(params.surface_words[2]);
    // %131..204，屏幕中心的覆盖只受污垢贴图影响。
    float3 drops = dropsMap.SampleBias(canopySampler, v.uv.zw * controls.w, mipBias).rgb;
    float pulse = saturate((frac(-0.5 * drops.b * phase) - 0.4) * 1.66666663);
    float2 delta = v.clip.xy * inverseScreen - 0.5;
    float radial = saturate(dot(delta, delta) * 7);
    float2 xy = (drops.xy * 2 - 1) * (radial * pulse * float(params.collection_words[0].y != 0));
    float3 normal = normalize(xy.x * v.tangent + xy.y * v.bitangent +
        sqrt(saturate(1 - dot(xy, xy))) * v.axis);
    float2 edge = smoothstep(0, 1, (v.localNormal + 0.7) * 50.0000496);
    float gate = saturate(radial * edge.x * edge.y);
    float2 dirt = grimeMap.SampleBias(canopySampler, v.uv.xy * controls.w, mipBias).rg;
    float mask = maskMap.SampleBias(canopySampler, v.uv.xy, mipBias).r;
    float grime = max(dirt.g * 0.1, mask * 0.08);
    float opacity = max(grime, dirt.r * 0.5);
    float scalar = saturate(gate * asfloat(params.surface_words[3].x) * (1 - opacity));
    float3 view = normalize(eye - v.world);
    // %239..335。色相使用归一化插值法线，角度幂使用原始插值列。
    float3 tint = 1;
    if (params.surface_words[2].x) {
        float noise = filmMap.SampleBias(canopySampler, v.uv.xy * 3 * transform.zw + transform.xy, mipBias).r;
        float offset = (1 + 0.5 * abs(view.x)) * controls.y * noise + controls.z;
        float cycle = frac((3 - 2 * dot(normalize(v.axis), view)) * offset + film.w);
        float3 shift = film.z * 0.5 * cos((cycle + float3(2.0/3, 1.0/3, 0)) * 6.28318548);
        float power = pow(1 - saturate(dot(v.axis, view)), film.y < 0 ? film.y + 5 : film.y);
        tint += (film.y < 0 ? 1 - power : power) * (shift - 0.5);
    }
    tint = saturate(max(tint, max(1 - film.x, 1 - radial)));
    // %231..238、%2815..2853。光源方向朝向光源，对应负 OutdoorLight.Direction。
    float3 color = float3(0.447988391, 0.496428818, 0.524080694);
    float facing = saturate(dot(view, lightDirection));
    facing *= facing;
    // %337..338、%2848..2863。灯光项已曝光，座舱附加项在合成时只乘一次。
    float3 extra = outdoorLight.xyz * characterLight.w * color * (facing * facing * max(grime, dirt.r));
    return bfGlassOutput(v.world, normal, view, color, 0.5 * gate, 0, scalar, opacity, tint, extra);
}

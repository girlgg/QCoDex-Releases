// 27309814，83e2c9e3 / fc183042。PS 分别使用插值权重和不插值的关节编号。
struct BfOpticalVertex {
    float4 weights : TEXCOORD0;
    float3 world : TEXCOORD1;
    float3 normal : TEXCOORD2;
    nointerpolation uint4 joints : TEXCOORD5;
    nointerpolation uint base : TEXCOORD6;
    float4 clip : SV_Position;
};

[[vk::binding(0, 1)]] cbuffer BfOptical {
    uint4 surface_words[7];
    float3 tint_a;
    float diameter_a;
    float3 tint_b;
    float diameter_b;
    float3 limit_a;
    float3 limit_b;
    float3 aperture_origin;
    float3 offset_a;
    float3 offset_b;
    uint draw_flags;
};

BfOpticalVertex skinLens(BfVertex input) {
    uint address = bfInstanceAddress(useInstanceAttribute != 0 ? input.attribute : input.instance);
    uint base = bfTransformBase(address, false, 0);
    BfSkin skin = bfSkinInputs(address, input.vertex, 10, 12);
    float3 local = bfSkinPosition(address, input.vertex);
    float3 normal = bfHalf4(bfStreamOffset(address, 2) + input.vertex * 8).xyz;
    BfOpticalVertex result;
    result.weights = skin.weights;
    result.joints = skin.joints;
    result.base = base;
    result.world = bfSkinRelative(skin, base, local, 0);
    result.normal = bfSkinDirection(skin, base, normal);
    precise float3 v = bfSkinPoint(skin, base, local) - eye;
    result.clip = float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v), bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
    return result;
}

float3 bfOpticalAxis(float3 axis) {
    return any(axis != 0) ? normalize(axis) : 0;
}

// 65f268e6 %352..491、%724..781。刚性视图变换保持点积，直接在相机相对空间求交。
float bfAperture(float3 center, float3 view, float3 axis, float3 x, float3 y, float diameter) {
    float3 offset = center - view * (dot(center, axis) / max(dot(axis, view), 0.001));
    float2 uv = float2(dot(x, offset), dot(y, offset)) / max(diameter, 0.01);
    return round(length(saturate(uv + 0.5) - 0.5));
}

BfGBuffer opticalGBuffer(BfOpticalVertex input) {
    float4 a = asfloat(surface_words[0]);
    float4 b = asfloat(surface_words[1]);
    float3 origin = asfloat(surface_words[4].xyz);
    float3 nearPoint = origin + asfloat(surface_words[5].xyz);
    float3 farPoint = origin + asfloat(surface_words[6].xyz);
    float3 centerA = transforms[input.base + 1].xyz - eye;
    float3 centerB = centerA;
    float3x3 basis = 0;
    [unroll]
    for (uint i = 0; i < 4; ++i) {
        uint row = input.base + 5 + 3 * input.joints[i];
        float3x4 pose = float3x4(transforms[row], transforms[row + 1], transforms[row + 2]);
        basis += (float3x3)pose * input.weights[i];
        centerA += bfTransform(pose, nearPoint) * input.weights[i];
        centerB += bfTransform(pose, farPoint) * input.weights[i];
    }
    float3 view = normalize(eye - input.world);
    float3 x = bfOpticalAxis(transpose(basis)[0]);
    float3 y = bfOpticalAxis(transpose(basis)[1]);
    float3 axis = bfOpticalAxis(-transpose(basis)[2]);
    float maskA = bfAperture(centerA, view, axis, x, y, a.w);
    float maskB = bfAperture(centerB, view, axis, x, y, b.w);
    float3 normal = normalize(input.normal);
    float factor = pow(1 - dot(view, normal), 0.6);
    float3 tint = lerp(a.xyz, b.xyz, factor);
    float3 edge = lerp(asfloat(surface_words[2].xyz), asfloat(surface_words[3].xyz), factor);
    float3 color = lerp(min(edge, tint), tint, maskA);
    color += float3(-0.704300225, -0.98526448, -1) * color * maskB;
    float3 n = normalize(normal);
    float3 dx = ddx_fine(n);
    float3 dy = ddy_fine(n);
    float variance = min((dot(dx, dx) + dot(dy, dy)) * 0.159154937, 0.18);
    float scalar = saturate(1 - sqrt(sqrt(saturate(variance))));
    n = normalize(n);
    float power = exp2(-1 - 16 * (1 - scalar) * (1 - scalar));
    BfGBuffer result;
    result.primary = bfPackPrimary(n, scalar);
    result.color = float4(saturate(color), saturate(pow(1 + saturate(dot(n, view)), power)));
    result.attributes = float4(1 - maskA, 1, 1 - maskA, 131.0 / 255.0);
    result.radiance = float4(0, 0, 0, 1);
    result.auxiliary = uint4(bfPackOct24(n) | uint2(0, 65280), 255, 0);
    return result;
}

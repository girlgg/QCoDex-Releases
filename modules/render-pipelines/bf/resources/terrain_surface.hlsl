struct TerrainParams {
    float4 page_grid;
    float surface_coefficient;
    uint draw_flags;
    float4 mask_xz;
#ifdef BF_TERRAIN_EXTENDED
    float4 height_transform;
    float height_range;
    float4 emission_motion;
    float emission_palette_v;
    float emission_intensity;
    float pooled_occlusion;
#ifdef BF_TERRAIN_RIPPLES
    float4 ripple_directions;
    float4 ripple_distance_scale_speed;
    float2 ripple_strength;
#endif
#endif
};
[[vk::binding(0, 1)]] ConstantBuffer<TerrainParams> terrain;
[[vk::binding(1, 1)]] Texture2DArray<float4> atlasColor;
[[vk::binding(2, 1)]] SamplerState atlasSampler;
[[vk::binding(3, 1)]] Texture2DArray<float4> atlasSurface;
[[vk::binding(5, 1)]] Texture2DArray<float4> atlasNormalXZ;
[[vk::binding(7, 1)]] Texture2DArray<float4> atlasCoverageMap;
[[vk::binding(9, 1)]] Texture2D<float4> terrainIndirection;
#ifdef BF_TERRAIN_EXTENDED
[[vk::binding(11, 1)]] Texture2D<float> terrainHeight;
[[vk::binding(13, 1)]] Texture3D<float4> emissionVolume;
[[vk::binding(14, 1)]] SamplerState volumeSampler;
[[vk::binding(15, 1)]] Texture2D<float4> emissionPalette;
[[vk::binding(16, 1)]] SamplerState paletteSampler;
#ifdef BF_TERRAIN_RIPPLES
[[vk::binding(17, 1)]] Texture2D<float4> rippleNormal;
[[vk::binding(19, 1)]] Texture2D<float4> terrainHole;
[[vk::binding(20, 1)]] SamplerState holeSampler;
#else
[[vk::binding(17, 1)]] Texture2D<float4> terrainHole;
#endif
#else
[[vk::binding(11, 1)]] Texture2D<float4> terrainHole;
#endif

void terrainPageCoverage(TerrainDepthOutput input) {
    float2 uv = input.xz * terrain.mask_xz.xy + terrain.mask_xz.zw;
#ifdef BF_TERRAIN_RIPPLES
    if (terrainHole.SampleLevel(holeSampler, uv, 0).x != 0) {
#else
    if (terrainHole.SampleLevel(atlasSampler, uv, 0).x != 0) {
#endif
        discard;
    }
}

struct TerrainVertex {
    float4 clip : SV_Position;
    float3 world : TEXCOORD0;
    float2 xz : TEXCOORD1;
#ifdef BF_TERRAIN_RIPPLES
    nointerpolation float2 localEye : TEXCOORD2;
#endif
};

// c0fec275、f29e6c84。未启用位移时，生成的平面坐标等于高度顶点原始 XZ。
TerrainVertex terrainSurface(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 0);
    TerrainVertex v;
    v.clip = p.clip;
    v.world = p.world;
    v.xz = p.local.xz;
#ifdef BF_TERRAIN_RIPPLES
    // 组合场景可移动或旋转地形，覆盖窗口与原始页在同一局部空间。
    float3 a = p.rows[0].xyz, b = p.rows[1].xyz, c = p.rows[2].xyz;
    float3 delta = eye - float3(p.rows[0].w, p.rows[1].w, p.rows[2].w);
    float3 bc = cross(b, c);
    float determinant = dot(a, bc);
    v.localEye = (delta.x * bc.xz + delta.y * cross(c, a).xz + delta.z * cross(a, b).xz) / determinant;
#endif
    return v;
}

#ifdef BF_TERRAIN_RIPPLES
// 05A829E2..05A82AB1。每层以四分之一跨度为步长，窗口不越过地形边界。
float2 terrainWindowOrigin(float2 localEye, float2 lower, float span) {
    float stepSize = span * 0.25;
    float2 snapped = floor((localEye + stepSize * 0.5 - lower) / stepSize) * stepSize;
    return lower + clamp(snapped - span * 0.5, 0.0, 4096.0 - span);
}

// fe681f7f %47..134，6238 首层跨度 16 米，各向异性上限 8。
float terrainResidentLevel(float2 xz, float2 localEye) {
    float2 lower = -terrain.page_grid.zw / terrain.page_grid.xy;
    float2 relative = (xz - terrainWindowOrigin(localEye, lower, 16.0)) / 16.0;
    float2 dx = ddx_coarse(relative);
    float2 dy = ddy_coarse(relative);
    float a = dot(dx, dx);
    float b = dot(dy, dy);
    float det = dx.x * dy.y - dx.y * dy.x;
    float major = log2(max(a, b) * 268435456.0);
    float minor = log2(min(a, b) * 268435456.0);
    float anisotropy = 3.0;
    if (det != 0.0) {
        anisotropy = min(0.5 * (major - minor + log2(a * b / (det * det))), 3.0);
    }
    float lod = max(0.0, 0.5 * major - anisotropy) + mipBias;
    float level = floor(lod) + saturate(2 * frac(lod) - 0.5);
    int window = int(clamp(floor(level), 0.0, 8.0));
    [loop]
    while (window < 8) {
        float span = exp2(float(window) + 4.0);
        float2 origin = terrainWindowOrigin(localEye, lower, span);
        if (all(xz >= origin) && all(xz <= origin + span)) {
            break;
        }
        ++window;
    }
    return float(window) + clamp(level - float(window), 0.0, 3.0);
}

// 部分页仍使用原生物理层。四邻点和同梯度的覆盖都有效时才让该采样替换粗页。
float4 terrainCoveredTile(float2 p, int2 cell, int requested, float4 tile, float2 worldDx, float2 worldDy) {
    [loop]
    for (int i = requested; i <= 11 && 14 - i > int(tile.z); ++i) {
        float4 candidate = round(terrainIndirection.Load(int3(cell + int2(0, (i + 1) * 256), 0)) * 255);
        if (candidate.a == 0) {
            continue;
        }
        float3 uv;
        if (bfGroundTileAddress(p, candidate, atlasCoverageMap, uv)) {
            float scale = (2.0 * 248.0 / 256.0) * exp2(candidate.z) * terrain.page_grid.x;
            if (atlasCoverageMap.SampleGrad(atlasSampler, uv, worldDx * scale, worldDy * scale).a == 1.0) {
                return candidate;
            }
        }
    }
    return tile;
}
#endif

// 578232af。每个细导数辅助像素独立查找物理页，避免以中心像素的页裁掉接缝。
BfGBuffer terrainGBuffer(TerrainVertex input) {
    float2 p = input.xz * terrain.page_grid.xy + terrain.page_grid.zw;
    int2 cell = int2(floor(p * 256)) & 255;
    float4 tile = round(terrainIndirection.Load(int3(cell, 0)) * 255);
#ifdef BF_TERRAIN_RIPPLES
    // 6238 t91 第 6..8 个窗口和最外层 mip。按请求层级分别查找实际驻留的物理页。
    float level = terrainResidentLevel(input.xz, input.localEye);
    int requested = int(clamp(floor(level), 6.0, 11.0));
    float2 worldDx = ddx_coarse(input.xz);
    float2 worldDy = ddy_coarse(input.xz);
    bool useLevels = terrain.page_grid.x == 1.0 / 4096.0;
    if (useLevels) {
        // 若请求超出已合成的最粗层，留在最近的有效层，避免远处重新跳回最细页。
        [loop]
        for (int i = requested; i >= 6; --i) {
            float4 resident = round(terrainIndirection.Load(int3(cell + int2(0, (i - 5) * 256), 0)) * 255);
            if (resident.a != 0) {
                tile = resident;
                break;
            }
        }
        tile = terrainCoveredTile(p, cell, requested, tile, worldDx, worldDy);
    }
#endif
    float3 uv;
    bool valid = bfGroundTileAddress(p, tile, atlasCoverageMap, uv) &&
        all(p >= 0.0) && all(p < 1.0);
#ifdef BF_TERRAIN_RIPPLES
    // fe681f7f %233..250、%267。原始 XZ 粗导数乘两倍核心比例及对应物理页频率。
    float gradScale = (2.0 * 248.0 / 256.0) * exp2(tile.z) * terrain.page_grid.x;
    float2 gradX = worldDx * gradScale;
    float2 gradY = worldDy * gradScale;
    float4 c = atlasColor.SampleGrad(atlasSampler, uv, gradX, gradY);
    float4 s = atlasSurface.SampleGrad(atlasSampler, uv, gradX, gradY);
    float2 xz = atlasNormalXZ.SampleGrad(atlasSampler, uv, gradX, gradY).xy;
    float mask = atlasCoverageMap.SampleGrad(atlasSampler, uv, gradX, gradY).b;
    // 6238 每个窗口横纵各有 64 个虚拟页。只有连续的两级常驻表面才允许混合。
    float weight = 1.0 - saturate(level - float(requested));
    if (useLevels && requested < 11 && tile.z == 14 - requested && weight < 0.99) {
        float4 parent = round(terrainIndirection.Load(int3(cell + int2(0, (requested - 4) * 256), 0)) * 255);
        parent = terrainCoveredTile(p, cell, requested + 1, parent, worldDx, worldDy);
        float3 parentUV;
        if (parent.z + 1 == tile.z && bfGroundTileAddress(p, parent, atlasCoverageMap, parentUV)) {
            float2 parentDx = gradX * 0.5;
            float2 parentDy = gradY * 0.5;
            c = lerp(atlasColor.SampleGrad(atlasSampler, parentUV, parentDx, parentDy), c, weight);
            s = lerp(atlasSurface.SampleGrad(atlasSampler, parentUV, parentDx, parentDy), s, weight);
            xz = lerp(atlasNormalXZ.SampleGrad(atlasSampler, parentUV, parentDx, parentDy).xy, xz, weight);
            mask = lerp(atlasCoverageMap.SampleGrad(atlasSampler, parentUV, parentDx, parentDy).b, mask, weight);
        }
    }
#else
    float4 c = atlasColor.SampleLevel(atlasSampler, uv, 0);
    float4 s = atlasSurface.SampleLevel(atlasSampler, uv, 0);
    float2 xz = atlasNormalXZ.SampleLevel(atlasSampler, uv, 0).xy;
#ifdef BF_TERRAIN_EXTENDED
    float mask = atlasCoverageMap.SampleLevel(atlasSampler, uv, 0).b;
#endif
#endif
    float3 n = float3(xz.x, s.y, xz.y) * 2 - 1;
#ifdef BF_TERRAIN_EXTENDED
    // 9d0dafe2 %457..509。选择器 2 取 t82.B。体积与色带在丢弃前使用完整四元导数。
    float4 scroll = terrain.emission_motion;
    float3 slow = input.world * scroll.w;
    slow.y -= renderTimeX * scroll.z;
    float3 fast = input.world * scroll.x;
    fast.y -= renderTimeX * scroll.y;
    float base = saturate(emissionVolume.SampleBias(volumeSampler, slow, mipBias).r) * 0.7 + 0.3;
    float noise = emissionVolume.SampleBias(volumeSampler, fast, mipBias).r;
    float u = lerp(base, (base * 2) * noise, 0.515);
    float3 glow = emissionPalette.SampleBias(paletteSampler,
        float2(u * u * mask, terrain.emission_palette_v), mipBias).rgb * saturate(mask * 50);
    // 9d0dafe2 %510..633。四次双线性取样跨越两个高度格，页边框提供相邻样本。
    float2 texel = input.xz * terrain.height_transform.xy + terrain.height_transform.zw;
#ifdef BF_TERRAIN_RIPPLES
    // fe681f7f %526..529、%645..747。两个方向分别使用 XZ、ZX，使用原始水覆盖控制法线强度。
    float coverage = saturate((s.r - 0.01) * 11.111110687);
    float4 flow = terrain.ripple_distance_scale_speed;
    float4 offset = terrain.ripple_directions * phase * flow.w;
    float2 a = rippleNormal.SampleBias(volumeSampler, input.xz * flow.z + offset.zw, mipBias).rg * 2 - 1;
    float2 b = rippleNormal.SampleBias(volumeSampler, input.xz.yx * 0.9 * flow.z + offset.xy, mipBias).rg * 2 - 1;
    float elevation = sqrt(saturate(1 - dot(a, a))) - 1 + sqrt(saturate(1 - dot(b, b)));
    float fade = saturate((distance(eye, input.world) - flow.x) / (flow.y - flow.x));
    float gain = terrain.ripple_strength.y * s.r * lerp(terrain.ripple_strength.x, 1, fade);
    float3 wave = float3(a.x + b.x, elevation, -a.y - b.y) * gain + float3(0, 1, 0);
    wave = any(wave != 0) ? normalize(wave) : 0;
    if (s.r > 0) {
#else
    float coverage = saturate(s.r);
    if (coverage > 0) {
#endif
        float2 gradient = float2(
            bfHeightBilinear(terrainHeight, texel - float2(1, 0)) -
            bfHeightBilinear(terrainHeight, texel + float2(1, 0)),
            bfHeightBilinear(terrainHeight, texel - float2(0, 1)) -
            bfHeightBilinear(terrainHeight, texel + float2(0, 1)));
        gradient *= terrain.height_range * terrain.height_transform.xy;
#ifdef BF_TERRAIN_RIPPLES
        n = normalize(float3(gradient.x, 2, gradient.y)) + wave * float3(1, 0.01, 1);
#else
        n = lerp(n, normalize(float3(gradient.x, 2, gradient.y)), coverage);
#endif
    }
#endif
    float3 view = normalize(eye - input.world);
    n = normalize(bfAdjustViewNormal(n, view));
    float3 dx = ddx_fine(n);
    float3 dy = ddy_fine(n);
    float covered = valid ? 1 : 0;
    float paired = abs(ddx_fine(covered)) + abs(ddy_fine(covered));
    if (!valid || paired != 0) {
        discard;
    }
    float variance = min((dot(dx, dx) + dot(dy, dy)) * 0.159154937, 0.180000007);
    float rough = 1 - saturate(s.w);
    float r2 = rough * rough;
    float smoothness = 1 - sqrt(sqrt(saturate(variance + r2 * r2)));
    float ao = saturate(s.z);
    float occ = saturate(ao - 1 + exp2(log2(saturate(dot(n, view)) + ao) * exp2(-1 - 16 * r2)));
#ifdef BF_TERRAIN_EXTENDED
    // %729..777。按原始 265 宽的高度页读取 t0 四点，+240 的范围与世界高度阈值同单位。
    // %693..711。cb1[0].y 仅缩放 RT1 的遮蔽，辅助通道仍使用原始 AO。
    occ = saturate(occ * lerp(1, terrain.pooled_occlusion, coverage));
#ifdef BF_TERRAIN_RIPPLES
    // %804..817、%1082..1086 使用世界上轴与视线的点积计算遮蔽。
    float visibility = exp2(log2(saturate(view.y) + ao) * exp2(-1 - 16 * r2));
    occ = saturate(saturate(ao - 1 + visibility) * lerp(1, terrain.pooled_occlusion, coverage));
    float attribute = saturate(lerp(0.5, terrain.surface_coefficient, coverage));
#else
    float height = bfHeightBilinear(terrainHeight, texel) * terrain.height_range;
    float scale = (terrain.surface_coefficient - 0.2) * s.z + 0.2;
    float attribute = saturate(scale - saturate((height - 98) * -5.000076294) * scale);
#endif
#else
    float attribute = lerp(0.2, terrain.surface_coefficient, saturate((s.z - 0.35) * 1.81818199));
#endif
    uint2 oct = bfPackOct24(n);
    BfGBuffer result;
    result.primary = bfPackPrimary(n, smoothness);
#ifdef BF_TERRAIN_EXTENDED
    // %712..728、%889..898。预曝光只作用于辐亮度。
    float tint = saturate((mask - 0.3) * 1.428571463) * 0.6;
    result.color = float4(saturate(lerp(c.rgb, glow, tint)), occ);
    result.radiance = float4(glow * characterLight.w * terrain.emission_intensity, 1);
#else
    result.color = float4(saturate(c.rgb), occ);
    result.radiance = float4(0, 0, 0, 1);
#endif
    result.attributes = float4(0, 0, saturate(attribute), 240.0 / 255);
    result.auxiliary = uint4(oct.x, oct.y | (uint(ao * 255 + 0.5) << 8), uint(saturate(c.a) * 255 + 0.5), 0);
    return result;
}
